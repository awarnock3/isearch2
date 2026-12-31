//! Term search over the sorted `.inx` pointer files and query evaluation,
//! ported from INDEX::MultiTermSearch, INDEX::Match, INDEX::GetIndirectBuffer
//! and INDEX::Search (src/multiterm.cxx, src/index.cxx).
//!
//! An `.inx` file is a list of 8-byte global pointers, one per indexed
//! word, sorted by the text found at each pointer. A term search is a
//! binary search that reads the source text at each probe. The probe
//! sequence is the same as the C++ so both programs return the same hits
//! even where the index order and the comparison disagree.

use crate::db::{damaged, map_file, prefetch, Database};
use crate::irset::{IResult, IrSet};
use crate::query::{self, Op, Operator, Term};
use crate::text::{blank_marks, comparable};
use crate::values::{self, Kind};
use crate::Error;

/// How many characters are compared (StringCompLength in src/defs.hxx).
pub const STRING_COMP_LENGTH: usize = 32;

/// IsAlnum (src/common.cxx) under the C or a UTF-8 locale: anything that
/// is not a space, control or punctuation character, plus `_`. Bytes of
/// 0x80 and above count as letters.
#[inline]
pub fn is_alnum(c: u8) -> bool {
    c >= 0x80 || c.is_ascii_alphanumeric() || c == b'_'
}

/// strncasecmp over NUL-terminated strings; `a` and `b` are treated as if
/// followed by NULs.
fn strncasecmp(a: &[u8], b: &[u8], n: usize) -> i32 {
    for i in 0..n {
        let c1 = a.get(i).copied().unwrap_or(0).to_ascii_lowercase();
        let c2 = b.get(i).copied().unwrap_or(0).to_ascii_lowercase();
        if c1 != c2 {
            return c1 as i32 - c2 as i32;
        }
        if c1 == 0 {
            return 0;
        }
    }
    0
}

/// TrimPunctuation in src/index.cxx: takes what is not a letter or a digit off
/// both ends, unless there is nothing else. The `*` of `paten*` stays.
fn trim_punctuation(term: &[u8]) -> &[u8] {
    let Some(first) = term.iter().position(|&c| is_alnum(c)) else { return term };
    let last = term.iter().rposition(|&c| c == b'*' || is_alnum(c)).unwrap();
    &term[first..=last]
}

/// INDEX::SEARCHTERM: a word or phrase as term_search looks for it.
struct SearchTerm {
    /// At most 32 bytes after `begin`.
    text: Vec<u8>,
    /// Where its first indexed word is.
    begin: usize,
    /// Its length before it was cut, without `*`.
    full: usize,
    /// More than one word.
    is_phrase: bool,
    /// All of it, cleaned, if `text` may not be enough to compare.
    whole: Option<Vec<u8>>,
    /// There was a `*` at the end.
    star: bool,
}

/// Small letters, and a space for what is not a letter or a digit.
fn cleaned(text: &[u8]) -> Vec<u8> {
    text.iter().map(|&c| if is_alnum(c) { c.to_ascii_lowercase() } else { b' ' }).collect()
}

/// BeginsWith in src/index.cxx: whether `text` begins with the words of `term`;
/// both are cleaned. There can be more than one space between two words. With
/// `whole_word`, no letter or digit may follow.
fn begins_with(text: &[u8], term: &[u8], whole_word: bool) -> bool {
    let (mut x, mut n) = (0, 0);
    while n < term.len() {
        if text.get(x) != Some(&term[n]) {
            return false;
        }
        if term[n] != b' ' {
            n += 1;
            x += 1;
            continue;
        }
        n += term[n..].iter().take_while(|&&c| c == b' ').count();
        x += text[x..].iter().take_while(|&&c| c == b' ').count();
    }
    !whole_word || text.get(x).is_none_or(|&c| c == b' ')
}

pub struct Searcher<'a> {
    pub db: &'a Database,
    /// Number of reads of source text (one per comparison), for stats.
    pub probes: std::cell::Cell<u64>,
}

impl<'a> Searcher<'a> {
    pub fn new(db: &'a Database) -> Searcher<'a> {
        Searcher { db, probes: std::cell::Cell::new(0) }
    }

    /// INDEX::GetIndirectBuffer + BufferClean: the 32 bytes of text at
    /// `gp + offset`, non-alphanumerics turned into spaces. None when `gp`
    /// is in no record, the file can't be read, nothing is there, or (for a
    /// nonzero offset) the position is outside of the record.
    fn buffer(&self, gp: u64, offset: i64) -> Option<[u8; STRING_COMP_LENGTH + 1]> {
        self.probes.set(self.probes.get() + 1);
        let rec = self.db.lookup_gp(gp)?;
        let file_off = gp as i64 - rec.gfs as i64 + offset;
        if offset != 0 && (file_off < rec.lrs as i64 || file_off > rec.lre as i64) {
            return None;
        }
        let mut buf = [0u8; STRING_COMP_LENGTH + 1];
        let at = u64::try_from(file_off).ok()?;
        let n = self.db.with_source(rec.file_id, at, STRING_COMP_LENGTH, |data| {
            buf[..data.len()].copy_from_slice(data);
            data.len()
        })?;
        if n == 0 {
            return None;
        }
        if self.db.blank_marks {
            blank_marks(&mut buf[..STRING_COMP_LENGTH], false);
        }
        for c in buf.iter_mut().take(STRING_COMP_LENGTH) {
            if !is_alnum(*c) {
                *c = b' ';
            }
        }
        Some(buf)
    }

    /// The bytes of the file from `from` to `to`, counted from `gp`, up to the
    /// end of the file. None if `gp` is in no record.
    fn bytes(&self, gp: u64, from: i64, to: i64) -> Option<Vec<u8>> {
        let rec = self.db.lookup_gp(gp)?;
        let at = |offset: i64| (gp as i64 - rec.gfs as i64 + offset).max(0) as u64;
        self.db.with_source(rec.file_id, at(from), (at(to) - at(from)) as usize, <[u8]>::to_vec)
    }

    /// FoldedKey in src/common.hxx: the text at `gp` as it is compared, at most
    /// 32 bytes of it.
    fn folded_key(&self, gp: u64) -> Vec<u8> {
        let mut bytes = 4 * STRING_COMP_LENGTH as i64;
        loop {
            // An accent can take bytes of its own, so this may need any number.
            let raw = self.bytes(gp, 0, bytes).unwrap_or_default();
            let mut key = comparable(&raw, self.db.strokes);
            if (raw.len() as i64) < bytes || key.len() >= STRING_COMP_LENGTH + 4 || bytes > 1_000_000 {
                key.truncate(STRING_COMP_LENGTH);
                return key;
            }
            bytes *= 2;
        }
    }

    /// INDEX::GetKey for a database without accents: the text at `gp`, or
    /// `-offset` bytes of comparable text before it. Also the place in the file
    /// where it begins, and whether a word goes on from before that.
    fn key(&self, gp: u64, offset: i64) -> Option<([u8; STRING_COMP_LENGTH + 1], u64, bool)> {
        if offset == 0 {
            // Most text has no accents.
            let buf = self.buffer(gp, 0)?;
            if buf.is_ascii() {
                return Some((buf, gp, false));
            }
        }
        let (mut text, mut place, mut in_word) = (Vec::new(), gp, false);
        if offset < 0 {
            let rec = self.db.lookup_gp(gp)?;
            let there = gp as i64 - rec.gfs as i64 - rec.lrs as i64;
            let wanted = -offset as usize;
            let mut count = (2 * wanted as i64 + 16).min(there);
            let mut raw;
            loop {
                if count <= 0 {
                    return None;
                }
                raw = self.bytes(gp, -count, 0)?;
                text = comparable(&raw, self.db.strokes);
                if text.len() >= wanted + 6 || count == there || count > 1_000_000 {
                    break;
                }
                count = (2 * count).min(there);
            }
            let start = text.len().checked_sub(wanted)?;
            in_word = start > 0 && is_alnum(text[start - 1]) && !(start > 1 && text[start - 2] == b'\x1f');
            text.drain(..start);
            place = (gp as i64 + offset) as u64;
            if !raw.is_ascii() {
                // The last character with `start` bytes of text before it.
                let (mut byte, mut before) = (0, 0);
                while byte < raw.len() && before <= start {
                    if before == start {
                        place = gp - (raw.len() - byte) as u64;
                    }
                    let rest = &raw[byte..];
                    let one = rest.utf8_chunks().next().and_then(|c| c.valid().chars().next());
                    let bytes = one.map_or(1, char::len_utf8);
                    before += comparable(&rest[..bytes], self.db.strokes).len();
                    byte += bytes;
                }
            }
        }
        if text.len() < STRING_COMP_LENGTH {
            text.extend(self.folded_key(gp));
        }
        let mut buf = [0u8; STRING_COMP_LENGTH + 1];
        for (to, &from) in buf.iter_mut().zip(text.iter().take(STRING_COMP_LENGTH)) {
            *to = if is_alnum(from) { from } else { b' ' };
        }
        for to in buf.iter_mut().take(STRING_COMP_LENGTH).skip(text.len()) {
            *to = b' ';
        }
        Some((buf, place, in_word))
    }

    /// INDEX::EndsBefore: whether at least `len` bytes of comparable text begin
    /// at `gp` before the record ends.
    fn ends_before(&self, gp: u64, rec_end: u64, len: usize) -> bool {
        if rec_end < gp {
            return false;
        }
        let bytes = rec_end - gp + 1;
        if !self.db.fold_accents || bytes >= 5 * len as u64 {
            return bytes >= len as u64;
        }
        self.bytes(gp, 0, bytes as i64).is_some_and(|raw| comparable(&raw, self.db.strokes).len() >= len)
    }

    /// INDEX::Match: compares the term with the text at `gp`. A trailing
    /// `*` makes it a prefix match; otherwise the text must not continue
    /// with a letter or digit. -1 when there is no text. Also where the text is.
    fn compare_at(&self, term: &[u8], gp: u64, offset: i64) -> (i32, u64) {
        let place = (gp as i64 + offset) as u64;
        let found = if self.db.fold_accents {
            self.key(gp, offset)
        } else {
            self.buffer(gp, offset).map(|b| (b, place, false))
        };
        let Some((buf, place, mut in_word)) = found else { return (-1, place) };
        let len = term.len();
        let mut z;
        if len > STRING_COMP_LENGTH {
            z = strncasecmp(term, &buf, STRING_COMP_LENGTH); // then see has_term()
        } else if len > 0 && term[len - 1] == b'*' {
            z = strncasecmp(term, &buf, len - 1);
        } else {
            z = strncasecmp(term, &buf, len);
            if z == 0 && is_alnum(buf[len.min(STRING_COMP_LENGTH)]) {
                z = -1;
            }
        }
        // The words before the first indexed one of a phrase may be the end of
        // another word: "on service" in "information service".
        if z == 0 && offset < 0 && !self.db.fold_accents {
            in_word = self.buffer(gp, offset - 1).is_some_and(|b| is_alnum(b[0]))
                && !(self.db.blank_marks && self.mark_before(gp, offset));
        }
        if z == 0 && in_word {
            z = -1;
        }
        (z, place)
    }

    /// Match() at `gp` itself.
    fn compare(&self, term: &[u8], gp: u64) -> i32 {
        self.compare_at(term, gp, 0).0
    }

    /// INDEX::HasTerm: whether all of a term that was found at `gp` by its first
    /// bytes is there, and ends at `end` or before.
    fn has_term(&self, term: &SearchTerm, gp: u64, end: u64) -> bool {
        let Some(whole) = &term.whole else { return self.ends_before(gp, end, term.full) };
        if end < gp {
            return false;
        }
        let compared = |raw: &[u8]| {
            cleaned(&if self.db.fold_accents { comparable(raw, self.db.strokes) } else { raw.to_vec() })
        };
        let mut bytes = 2 * whole.len() + 64;
        loop {
            let Some(raw) = self.bytes(gp, 0, bytes as i64) else { return false };
            // What is cut off at the end may be the rest of a letter.
            let mut marked = raw.clone();
            if self.db.blank_marks {
                blank_marks(&mut marked, false);
            }
            let text = compared(&marked);
            let spaces = text.windows(2).filter(|w| w == b"  ").count();
            if text.len() < spaces + whole.len() + 8 && raw.len() == bytes && bytes < 1_000_000 {
                bytes *= 2;
                continue;
            }
            if !begins_with(&text, whole, !term.star) {
                return false;
            }
            let there = (end - gp + 1) as usize;
            return there >= raw.len() || begins_with(&compared(&marked[..there]), whole, false);
        }
    }

    /// INDEX::PrepareTerm. With `every_word`, a term of common words only is
    /// looked for as well.
    fn prepare_term(&self, query: &[u8], every_word: bool) -> SearchTerm {
        let db = self.db;
        let compared = |text: &[u8]| if db.fold_accents { comparable(text, db.strokes) } else { text.to_vec() };
        let common = |word: &[u8]| word.is_empty() || db.stop_words.contains(word, word.len());
        let mut raw = query.to_vec();
        let star = raw.last() == Some(&b'*');
        let end = raw.len() - star as usize;
        let (mut begin, mut first) = (None, None);
        let mut n = 0;
        while n < end && begin.is_none() {
            let next = n + raw[n..end].iter().take_while(|&&c| is_alnum(c)).count();
            let word = &raw[n..next];
            let part = star && next == end;
            if part || !common(word) {
                first = first.or(Some(n));
                if part || !common(&compared(word)) {
                    begin = Some(n);
                }
            }
            n = next + 1;
        }
        let mut begin = begin.or(first);
        if begin.is_none() && every_word {
            begin = raw[..end].iter().position(|&c| is_alnum(c));
        }
        let begin = begin.unwrap_or(raw.len());
        for c in &mut raw[..end] {
            if !is_alnum(*c) {
                *c = b' ';
            }
        }
        let mut text = compared(&raw[..begin]);
        let begin_in_text = text.len();
        text.extend(compared(&raw[begin..]));
        let full = text.len() - star as usize;
        let is_phrase = begin_in_text > 0 || text.contains(&b' ');
        let whole = (text.len() >= STRING_COMP_LENGTH).then(|| cleaned(&text[..full]));
        text.truncate(begin_in_text + STRING_COMP_LENGTH);
        SearchTerm { text, begin: begin_in_text, full, is_phrase, whole, star }
    }

    /// INDEX::MarkBefore: whether a dash, a curly quote or another such mark
    /// ends there.
    fn mark_before(&self, gp: u64, offset: i64) -> bool {
        (2..=4).any(|n| self.buffer(gp, offset - n).is_some_and(|b| b[..n as usize].iter().all(|&c| c == b' ')))
    }

    /// INDEX::MultiTermSearch for a text term (`*` already appended for
    /// right truncation).
    pub fn term_search(&self, query_term: &[u8], field: Option<&[u8]>) -> IrSet {
        let mut pirset = IrSet::new();
        let db = self.db;
        let mut query_term = query_term.to_vec();
        if db.blank_marks {
            blank_marks(&mut query_term, true);
        }
        if let Some(p) = query_term.iter().position(|&c| c == 0) {
            query_term.truncate(p);
        }
        let query_term = trim_punctuation(&query_term);
        let field_data = match field.filter(|f| !f.is_empty()) {
            None => None,
            // INDEX::HasPlaces
            Some(f) => match db.field(f).map(|(_, p)| map_file(&p)) {
                Some(Ok(m)) if m.len() % 16 == 0 => Some(m),
                Some(_) => {
                    db.set_problem(damaged(&format!("the places of {}", String::from_utf8_lossy(f))));
                    return pirset;
                }
                None => {
                    db.remark_no_field(f);
                    return pirset;
                }
            },
        };
        let prepared = self.prepare_term(query_term, self.counts_every_word(field));
        let (orig, phrase_beg) = (&prepared.text, prepared.begin);
        if phrase_beg >= orig.len() {
            return pirset; // only common words
        }
        let term = &orig[phrase_beg..];
        let nchunks = db.chunks.len();
        for (kk, chunk) in db.chunks.iter().enumerate() {
            let last_chunk = kk + 1 == nchunks;
            let entries = (chunk.len() / 8) as i64;
            let maxip = entries - 1;
            let read = |ip: i64| -> Option<u64> {
                (ip >= 0 && ip < entries).then(|| db.read_gp(chunk, ip as usize))
            };

            // Binary search for any match.
            let (mut low, mut high) = (0i64, maxip);
            let mut ip = high / 2;
            let mut hit;
            let mut z;
            loop {
                hit = false;
                let mut done = false;
                match read(ip) {
                    Some(gp) => {
                        z = self.compare(term, gp);
                        if z == 0 {
                            done = true;
                            hit = true;
                        } else if z < 0 {
                            high = ip - 1;
                        } else {
                            low = ip + 1;
                        }
                        ip = ((low + high) / 2).clamp(0, maxip.max(0));
                    }
                    None => {
                        ip = 0;
                        done = true;
                    }
                }
                if done || high < low {
                    break;
                }
            }
            if !hit && last_chunk {
                return pirset;
            }
            if !hit {
                continue;
            }

            // Find the first match.
            let (mut low, mut high) = (0i64, ip);
            let mut first = high / 2;
            let (mut matched, mut nomatch) = (ip, 0i64);
            z = 0;
            loop {
                if let Some(gp) = read(first) {
                    z = self.compare(term, gp);
                }
                if z == 0 {
                    matched = first;
                    high = first;
                } else {
                    nomatch = first;
                    low = first + 1;
                }
                first = (low + high) / 2;
                if first < 0 {
                    first = 0;
                } else if first > ip {
                    first = ip;
                }
                if matched - nomatch <= 5 {
                    break;
                }
            }
            first = matched;
            loop {
                if first > 0 {
                    first -= 1;
                }
                if let Some(gp) = read(first) {
                    z = self.compare(term, gp);
                }
                if !(z == 0 && first > 0) {
                    break;
                }
            }
            if z != 0 || first > 0 {
                first += 1;
            }

            // Find the last match.
            let (mut low, mut high) = (ip, maxip);
            let mut last = (high + low) / 2;
            let (mut matched, mut nomatch) = (ip, maxip);
            loop {
                if let Some(gp) = read(last) {
                    z = self.compare(term, gp);
                }
                if z == 0 {
                    matched = last;
                    low = last + 1;
                } else {
                    nomatch = last;
                    high = last;
                }
                last = (low + high) / 2;
                if last < ip {
                    last = ip;
                } else if last > maxip {
                    last = maxip;
                }
                if nomatch - matched <= 5 {
                    break;
                }
            }
            last = matched;
            loop {
                if last < maxip {
                    last += 1;
                }
                if let Some(gp) = read(last) {
                    z = self.compare(term, gp);
                }
                if !(z == 0 && last < maxip) {
                    break;
                }
            }
            if z != 0 || last < maxip {
                last -= 1;
            }

            // Build the result set.
            if first >= 0 && last >= first {
                prefetch(chunk, first as usize * 8, (last as usize + 1) * 8);
            }
            let mut gplist: Vec<u64> = (first..=last).filter_map(read).collect();
            gplist.sort_unstable();
            db.expect_lookups(gplist.len());
            for mut gp in gplist {
                if phrase_beg > 0 {
                    let (z, place) = self.compare_at(orig, gp, -(phrase_beg as i64));
                    if z != 0 {
                        continue;
                    }
                    gp = place;
                }
                let mut field_end = u64::MAX;
                if let Some(m) = &field_data {
                    match self.in_field(gp, m) {
                        Some(end) if prepared.is_phrase => field_end = end,
                        Some(_) => {}
                        None => continue,
                    }
                }
                let (w, global_rec_end, deleted) = match db.lookup_gp(gp) {
                    Some(d) => (d.id, d.gfs + d.lre, d.deleted),
                    None => (0, 0, false),
                };
                // Phrases must not run past the end of the record or the field.
                if !self.has_term(&prepared, gp, global_rec_end.min(field_end)) {
                    continue;
                }
                if deleted {
                    continue;
                }
                pirset.push(IResult { mdt: w, hits: 1, score: 0.0 });
            }
            pirset.sort_by_index();
            pirset.merge_entries(true);
        }
        pirset
    }

    /// INDEX::DiskValidateInField: the end of the one of the field's
    /// (start, end) pairs that `gp` is in. The C++ reads the first 50,000 pairs into a
    /// cache (ValidateInField); this reads them all from the map.
    fn in_field(&self, gp: u64, m: &[u8]) -> Option<u64> {
        let total = (m.len() / 16) as i64;
        if total == 0 {
            return None;
        }
        let pair = |x: i64| (self.db.read_gp(m, 2 * x as usize), self.db.read_gp(m, 2 * x as usize + 1));
        let (mut low, mut high) = (0i64, total - 1);
        let mut x = high / 2;
        loop {
            let ox = x;
            let (s, e) = pair(x);
            if gp >= s && gp <= e {
                return Some(e);
            }
            if gp < s {
                high = x;
            } else {
                low = x + 1;
            }
            x = ((low + high) / 2).clamp(0, total - 1);
            if x == ox {
                return None;
            }
        }
    }

    /// The field of a term, and its type; both are empty if there is none.
    fn field_of<'t>(&self, t: &'t Term) -> (&'t [u8], &str) {
        let name = t.field.as_deref().unwrap_or(b"");
        let field_type = self.db.field(name).map_or("", |(f, _)| f.field_type.as_str());
        (name, field_type)
    }

    /// INDEX::CountsEveryWord: whether common words are found in this field. They
    /// are in the attributes of XML and SGML, whose fields have a `@` in their
    /// names, and in fields of the type `CODE`, such as those of `USPTO` for
    /// countries, where "US" is one.
    fn counts_every_word(&self, field: Option<&[u8]>) -> bool {
        field.is_some_and(|name| {
            name.contains(&b'@') || self.db.field(name).is_some_and(|(f, _)| f.field_type.eq_ignore_ascii_case("CODE"))
        })
    }

    /// INDEX::HasWords: whether `t` is to be searched for as words.
    fn has_words(&self, t: &Term) -> bool {
        let (name, field_type) = self.field_of(t);
        values::kind(field_type).0 == Kind::Words
            && name != b"BOUNDING"
            && !field_type.eq_ignore_ascii_case("bounding")
            && !values::is_area(&t.term)
    }

    /// The documents for a number, a date or an area, or None if `t` is to be
    /// searched for as words. INDEX::Search looks at these in the same order.
    fn values(&self, t: &Term) -> Option<IrSet> {
        if self.has_words(t) {
            return None;
        }
        let term = t.text(false);
        let (name, field_type) = self.field_of(t);
        let kind = values::kind(field_type).0;
        Some(if kind != Kind::Words {
            values::value_search(self.db, &term, name, kind)
        } else if name == b"BOUNDING" || field_type.eq_ignore_ascii_case("bounding") {
            // This stands for all fields with areas.
            values::area_search(self.db, &term, b"", name)
        } else {
            values::area_search(self.db, &term, name, name)
        })
    }

    /// One term of a query: INDEX::Search's operand branch.
    fn operand(&self, t: &Term) -> Result<IrSet, Error> {
        let term = t.text(self.db.fts.as_ref().is_some_and(|fts| fts.stemming));
        let field = t.field.as_deref().filter(|f| !f.is_empty());
        let weight = t.weight.unwrap_or(1);
        if let Some(mut set) = self.values(t) {
            set.compute_scores(weight, self.db.total_docs());
            return Ok(set);
        }
        if self.is_too_common(t) && !self.counts_every_word(field) {
            return Ok(IrSet { ignored: true, ..IrSet::new() });
        }
        Ok(match &self.db.fts {
            Some(fts) => {
                let found = match &t.near {
                    Some(near) => fts.search(self.db, &near.parts, Some(near.distance), field),
                    None => fts.search(self.db, &[term], None, field),
                };
                let mut set = found.map_err(|e| {
                    eprintln!("FTS5 index: {}.fts: {e}", self.db.stem.display());
                    damaged("the list of words")
                })?;
                set.multiply_scores(weight as f64);
                set
            }
            None => {
                let mut set = self.term_search(&term, field);
                set.compute_scores(weight, self.db.total_docs());
                set
            }
        })
    }

    /// INDEX::IsTooCommon: true for "the" and "to be", but not for "the*".
    fn is_too_common(&self, t: &Term) -> bool {
        let one = std::slice::from_ref(&t.term);
        let parts = t.near.as_ref().map_or(one, |n| &n.parts);
        let common = |text: &Vec<u8>| {
            let mut text = text.clone();
            if self.db.blank_marks {
                blank_marks(&mut text, false);
            }
            text.last() != Some(&b'*')
                && text
                    .split(|&c| !is_alnum(c))
                    .all(|word| word.is_empty() || self.db.stop_words.contains(word, word.len()))
        };
        !t.right_truncation && parts.iter().any(|p| !p.is_empty()) && parts.iter().all(common)
    }

    /// INDEX::PrepareQuery and FTSINDEX::PrepareQuery: refuses a NEAR that the
    /// database cannot answer, and makes one term of each `a near b`.
    pub fn prepare(&self, ops: Vec<Op>) -> Result<Vec<Op>, Error> {
        if let Some(fts) = &self.db.fts {
            return query::group_near(ops, fts.stemming, |t| self.has_words(t));
        }
        if ops.iter().any(|op| matches!(op, Op::Op(Operator::Near(_)))) {
            return Err(Error::new(
                "ERROR: This database has no NEAR. Use AND, or a phrase in quotes, or \
                 index the documents again with -engine fts5."
                    .into(),
            ));
        }
        Ok(ops)
    }

    /// INDEX::Search: evaluates the postfix query, which prepare() has seen.
    pub fn search(&self, ops: &[Op]) -> Result<IrSet, Error> {
        self.db.clear_remarks();
        let mut stack: Vec<IrSet> = Vec::new();
        for op in ops {
            match op {
                Op::Term(t) => stack.push(self.operand(t)?),
                Op::Op(o) => {
                    let (Some(mut op1), Some(mut op2)) = (stack.pop(), stack.pop()) else {
                        return Err(Error::new("ERROR: An operator needs two words before it.".into()));
                    };
                    // op1 is the right one. Common words are left out of AND.
                    match o {
                        Operator::Or => {
                            op1.or(&op2);
                            op1.ignored &= op2.ignored;
                        }
                        Operator::And if op1.ignored => std::mem::swap(&mut op1, &mut op2),
                        Operator::And if op2.ignored => {}
                        Operator::And => op1.and(&op2),
                        Operator::AndNot => {
                            op1.and_not(&op2);
                            op1.ignored = false;
                        }
                        Operator::Near(_) => {
                            return Err(Error::new("ERROR: NEAR needs a word or a phrase on each side.".into()))
                        }
                    }
                    stack.push(op1);
                }
            }
        }
        let set = stack.pop().unwrap_or_default();
        if set.ignored {
            self.db.remark(&[
                b"The query has only very common words, or single letters or digits. They are not searched for.",
            ]);
        }
        Ok(set)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn alnum() {
        assert!(is_alnum(b'a') && is_alnum(b'Z') && is_alnum(b'5') && is_alnum(b'_') && is_alnum(0xC3));
        assert!(!is_alnum(b' ') && !is_alnum(b'-') && !is_alnum(0) && !is_alnum(b'\n'));
    }

    #[test]
    fn punctuation() {
        for (term, trimmed) in
            [("patent,", "patent"), ("'a b'", "a b"), ("(paten*", "paten*"), ("&", "&"), ("a,*", "a,*"), ("", "")]
        {
            assert_eq!(trim_punctuation(term.as_bytes()), trimmed.as_bytes(), "{term}");
        }
    }

    #[test]
    fn long_terms() {
        let is = |text: &str, term: &str, whole| begins_with(&cleaned(text.as_bytes()), &cleaned(term.as_bytes()), whole);
        assert!(is("To be,  or\nnot", "to be or not", true));
        assert!(!is("to be or nothing", "to be or not", true) && is("to be or nothing", "to be or not", false));
        assert!(!is("to be or", "to be or not", false) && !is("tobe or not", "to be or not", true));
    }

    #[test]
    fn case_compare() {
        assert_eq!(strncasecmp(b"Fox", b"fox ", 3), 0);
        assert!(strncasecmp(b"a", b"b", 1) < 0);
    }
}
