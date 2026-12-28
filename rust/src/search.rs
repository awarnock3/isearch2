//! Term search over the sorted `.inx` pointer files and query evaluation,
//! ported from INDEX::MultiTermSearch, INDEX::Match, INDEX::GetIndirectBuffer
//! and INDEX::Search (src/multiterm.cxx, src/index.cxx).
//!
//! An `.inx` file is a list of 8-byte global pointers, one per indexed
//! word, sorted by the text found at each pointer. A term search is a
//! binary search that reads the source text at each probe. The probe
//! sequence is the same as the C++ so both programs return the same hits
//! even where the index order and the comparison disagree.

use crate::db::{map_file, prefetch, Database};
use crate::irset::{IResult, IrSet};
use crate::query::{self, Op, Operator, Term};
use crate::text::blank_marks;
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
        let n = self.db.with_file(rec.file_id, |data| {
            if file_off < 0 || file_off as usize >= data.len() {
                return 0;
            }
            let start = file_off as usize;
            let end = (start + STRING_COMP_LENGTH).min(data.len());
            buf[..end - start].copy_from_slice(&data[start..end]);
            end - start
        })?;
        if n == 0 {
            return None;
        }
        if self.db.blank_marks {
            blank_marks(&mut buf[..STRING_COMP_LENGTH]);
        }
        for c in buf.iter_mut().take(STRING_COMP_LENGTH) {
            if !is_alnum(*c) {
                *c = b' ';
            }
        }
        Some(buf)
    }

    /// INDEX::Match: compares the term with the text at `gp`. A trailing
    /// `*` makes it a prefix match; otherwise the text must not continue
    /// with a letter or digit. -1 when there is no text.
    fn compare(&self, term: &[u8], gp: u64, offset: i64) -> i32 {
        let Some(buf) = self.buffer(gp, offset) else { return -1 };
        let len = term.len();
        let mut z;
        if len > 0 && term[len - 1] == b'*' {
            z = strncasecmp(term, &buf, len - 1);
        } else {
            z = strncasecmp(term, &buf, len);
            if z == 0 && is_alnum(buf[len.min(STRING_COMP_LENGTH)]) {
                z = -1;
            }
        }
        // The words before the first indexed one of a phrase may be the end of
        // another word: "on service" in "information service".
        if z == 0
            && offset < 0
            && self.buffer(gp, offset - 1).is_some_and(|b| is_alnum(b[0]))
            && !(self.db.blank_marks && self.mark_before(gp, offset))
        {
            z = -1;
        }
        z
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
            blank_marks(&mut query_term);
        }
        let query_term = trim_punctuation(&query_term);
        let field_data = match field.filter(|f| !f.is_empty()) {
            None => None,
            Some(f) => match db.field(&String::from_utf8_lossy(f)).and_then(|(_, p)| map_file(&p).ok()) {
                Some(m) => Some(m),
                None => {
                    eprintln!("Field {} not present in this index.", String::from_utf8_lossy(f));
                    return pirset;
                }
            },
        };
        let nchunks = db.chunks.len();
        for (kk, chunk) in db.chunks.iter().enumerate() {
            let last_chunk = kk + 1 == nchunks;
            let entries = (chunk.len() / 8) as i64;
            let maxip = entries - 1;
            let read = |ip: i64| -> Option<u64> {
                (ip >= 0 && ip < entries).then(|| db.read_gp(chunk, ip as usize))
            };

            // QueryTerm.GetCString(OrigTerm, StringCompLength + 1).
            let mut orig: Vec<u8> = query_term.iter().copied().take(STRING_COMP_LENGTH).collect();
            if let Some(p) = orig.iter().position(|&c| c == 0) {
                orig.truncate(p);
            }
            let orig_len = orig.len();
            if orig_len == 0 {
                return pirset;
            }
            // Non-alphanumerics become spaces; leading stop words are
            // skipped and checked again against the text afterwards.
            let mut phrase_end = orig_len;
            if orig[orig_len - 1] == b'*' {
                phrase_end -= 1;
            }
            let (mut phrase_beg, mut found_beg) = (0usize, false);
            for n in 0..phrase_end {
                if !is_alnum(orig[n]) {
                    orig[n] = b' ';
                    if !found_beg && db.stop_words.contains(&orig[phrase_beg..], n - phrase_beg) {
                        phrase_beg = n + 1;
                    } else {
                        found_beg = true;
                    }
                }
            }
            if phrase_beg >= orig_len {
                return pirset;
            }
            let term = &orig[phrase_beg..];
            let term_len = term.len();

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
                        z = self.compare(term, gp, 0);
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
                    z = self.compare(term, gp, 0);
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
                    z = self.compare(term, gp, 0);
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
                    z = self.compare(term, gp, 0);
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
                    z = self.compare(term, gp, 0);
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
            let offset = term_len as i64 - orig_len as i64;
            // QueryTerm.GetChr(OrigTermLength) is 1-based: the last
            // character of the (untruncated) term.
            let term_len_no_star = if query_term.get(orig_len - 1) == Some(&b'*') { orig_len - 1 } else { orig_len };

            for mut gp in gplist {
                if term_len != orig_len {
                    if self.compare(&orig, gp, offset) == 0 {
                        gp = (gp as i64 + offset) as u64;
                    } else {
                        continue;
                    }
                }
                if let Some(m) = &field_data {
                    if !self.in_field(gp, m) {
                        continue;
                    }
                }
                let (w, global_rec_end, deleted) = match db.lookup_gp(gp) {
                    Some(d) => (d.id, d.gfs + d.lre, d.deleted),
                    None => (0, 0, false),
                };
                // Phrases must not run past the end of the record (the
                // C++ does this in unsigned arithmetic).
                if global_rec_end.wrapping_sub(gp) < (term_len_no_star as i64 - 1) as u64 {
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

    /// INDEX::DiskValidateInField: is `gp` inside one of the field's
    /// (start, end) pairs? The C++ reads the first 50,000 pairs into a
    /// cache (ValidateInField); this reads them all from the map.
    fn in_field(&self, gp: u64, m: &[u8]) -> bool {
        let total = (m.len() / 16) as i64;
        if total == 0 {
            return false;
        }
        let pair = |x: i64| (self.db.read_gp(m, 2 * x as usize), self.db.read_gp(m, 2 * x as usize + 1));
        let (mut low, mut high) = (0i64, total - 1);
        let mut x = high / 2;
        loop {
            let ox = x;
            let (s, e) = pair(x);
            if gp >= s && gp <= e {
                return true;
            }
            if gp < s {
                high = x;
            } else {
                low = x + 1;
            }
            x = ((low + high) / 2).clamp(0, total - 1);
            if x == ox {
                return false;
            }
        }
    }

    /// One term of a query: INDEX::Search's operand branch for text fields.
    fn operand(&self, t: &Term) -> Result<IrSet, Error> {
        let term = t.text(self.db.fts.as_ref().is_some_and(|fts| fts.stemming));
        let field = t.field.as_deref().filter(|f| !f.is_empty());
        if let Some(f) = field {
            let name = String::from_utf8_lossy(f);
            if let Some((fd, _)) = self.db.field(&name) {
                let ty = fd.field_type.to_ascii_lowercase();
                if !(ty.is_empty() || ty == "text") {
                    return Err(Error::new(format!("field {name} has type {ty}: only text fields are supported")));
                }
            }
            if name == "BOUNDING" {
                return Err(Error::new("bounding-box searches are not supported".into()));
            }
        }
        if t.term.to_ascii_uppercase().windows(5).any(|w| w == b"RECT{") {
            return Err(Error::new("RECT{...} searches are not supported".into()));
        }
        let weight = t.weight.unwrap_or(1);
        if self.is_too_common(t) {
            return Ok(IrSet { ignored: true, ..IrSet::new() });
        }
        Ok(match &self.db.fts {
            Some(fts) => {
                let mut set = match &t.near {
                    Some(near) => fts.search(self.db, &near.parts, Some(near.distance), field)?,
                    None => fts.search(self.db, &[term], None, field)?,
                };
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
                blank_marks(&mut text);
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
            return query::group_near(ops, fts.stemming);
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
        Ok(stack.pop().unwrap_or_default())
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
    fn case_compare() {
        assert_eq!(strncasecmp(b"Fox", b"fox ", 3), 0);
        assert!(strncasecmp(b"a", b"b", 1) < 0);
    }
}
