//! Searches in the index of words that `Iindex -engine fts5` makes, ported
//! from FTSINDEX::TermSearch (src/ftsindex.cxx). `<stem>.fts` is an SQLite
//! database with
//! - `words`, an FTS5 table without the text itself. The rowid of a record is
//!   the global position at which it starts.
//! - `field`, the names of the fields.
//! - `extent`, where each field is in a record: pairs of numbers, the first
//!   word (counted from the last pair's) and how many words.

use rusqlite::{ffi, Connection, OpenFlags, OptionalExtension};
use std::collections::VecDeque;
use std::ffi::{c_int, c_void};
use std::path::Path;

use crate::db::{damaged, Database};
use crate::irset::{IResult, IrSet};
use crate::query::FORMS_MARK;
use crate::search::not_present;
use crate::text::{make_utf8, split_letters};
use crate::Error;

/// FtsVersion in ftsindex.cxx.
const VERSION: i64 = 1;

/// What FTS5 tells about a row that matches. row_function() leaves it here.
#[derive(Default)]
struct Row {
    /// Rows in the table; known from the first row of a search on.
    rows: Option<i64>,
    average_length: f64,
    /// Words in each phrase of the query.
    phrase_length: Vec<c_int>,
    /// Words in this row.
    length: c_int,
    /// (phrase, first word) of each match in this row.
    matches: Vec<(c_int, c_int)>,
}

pub struct FtsIndex {
    // Before `row`, which it has a pointer to: fields are dropped in order.
    sqlite: Connection,
    /// From Box::into_raw. SQLite writes to it during a search.
    row: RowPointer,
    diacritics: bool,
    strokes: bool,
    /// Made with `Iindex -stem`.
    pub stemming: bool,
}

extern "C" {
    /// src/stemfts.cxx: the tokenizer of tables with stems.
    fn AddStemTokenizer(api: *mut ffi::fts5_api) -> c_int;
}

struct RowPointer(*mut Row);

impl Drop for RowPointer {
    fn drop(&mut self) {
        // SAFETY: made by Box::into_raw, and the connection is closed.
        unsafe { drop(Box::from_raw(self.0)) }
    }
}

/// Calls a function of FTS5's own interface, or gives up with an error code.
macro_rules! fts5 {
    ($api:expr, $name:ident, $($arg:expr),*) => {
        match (*$api).$name {
            Some(f) => f($($arg),*),
            None => return Err(ffi::SQLITE_ERROR),
        }
    };
}

fn ok(code: c_int) -> Result<(), c_int> {
    if code == ffi::SQLITE_OK { Ok(()) } else { Err(code) }
}

/// FTSINDEX::RowFunction.
///
/// SAFETY: to be called with what FTS5 gives to an auxiliary function whose
/// user data is a Row that nothing else uses at that time.
unsafe fn read_row(api: *const ffi::Fts5ExtensionApi, fts: *mut ffi::Fts5Context) -> Result<(), c_int> {
    let row = &mut *(fts5!(api, xUserData, fts) as *mut Row);
    if row.rows.is_none() {
        let (mut rows, mut words) = (0i64, 0i64);
        ok(fts5!(api, xRowCount, fts, &mut rows))?;
        ok(fts5!(api, xColumnTotalSize, fts, 0, &mut words))?;
        row.rows = Some(rows);
        row.average_length = if rows > 0 { words as f64 / rows as f64 } else { 0.0 };
        row.phrase_length.clear();
        for x in 0..fts5!(api, xPhraseCount, fts) {
            row.phrase_length.push(fts5!(api, xPhraseSize, fts, x));
        }
    }
    ok(fts5!(api, xColumnSize, fts, 0, &mut row.length))?;
    let mut count = 0;
    ok(fts5!(api, xInstCount, fts, &mut count))?;
    row.matches.clear();
    for x in 0..count {
        let (mut phrase, mut column, mut word) = (0, 0, 0);
        ok(fts5!(api, xInst, fts, x, &mut phrase, &mut column, &mut word))?;
        row.matches.push((phrase, word));
    }
    Ok(())
}

unsafe extern "C" fn row_function(
    api: *const ffi::Fts5ExtensionApi,
    fts: *mut ffi::Fts5Context,
    out: *mut ffi::sqlite3_context,
    _argc: c_int,
    _argv: *mut *mut ffi::sqlite3_value,
) {
    // SAFETY: called by FTS5, for the function that register() made. No
    // reference to the Row exists while a statement is stepped.
    if let Err(code) = unsafe { read_row(api, fts) } {
        unsafe { ffi::sqlite3_result_error_code(out, code) }
    }
}

/// Makes the SQL function isearch_row(), which fills `row`.
fn register(sqlite: &Connection, row: *mut Row) -> Result<(), Error> {
    let mut api: *mut ffi::fts5_api = std::ptr::null_mut();
    // SAFETY: this is how SQLite's documentation says to get the interface.
    // The statement is gone before `api` is. `row` lives longer than the
    // connection, see FtsIndex.
    let code = unsafe {
        let db = sqlite.handle();
        let mut stmt = std::ptr::null_mut();
        if ffi::sqlite3_prepare_v2(db, c"SELECT fts5(?1)".as_ptr(), -1, &mut stmt, std::ptr::null_mut())
            == ffi::SQLITE_OK
        {
            let place = &mut api as *mut *mut ffi::fts5_api as *mut c_void;
            ffi::sqlite3_bind_pointer(stmt, 1, place, c"fts5_api_ptr".as_ptr(), None);
            ffi::sqlite3_step(stmt);
        }
        ffi::sqlite3_finalize(stmt);
        match api.as_ref().and_then(|a| a.xCreateFunction) {
            Some(create) => match AddStemTokenizer(api) {
                ffi::SQLITE_OK => {
                    create(api, c"isearch_row".as_ptr(), row as *mut c_void, Some(row_function), None)
                }
                code => code,
            },
            None => ffi::SQLITE_ERROR,
        }
    };
    ok(code).map_err(|_| Error::new("FTS5 is missing in this SQLite".into()))
}

/// Quoted in ftsindex.cxx: a string in an FTS5 query, with a `*` outside.
fn quoted(text: &str) -> String {
    let (text, end) = match text.strip_suffix('*') {
        Some(t) => (t, "\" *"),
        None => (text, "\""),
    };
    // The tokenizer looks for a "=" at the start. One in the query is no sign.
    let (mark, text) = match (text.strip_prefix(FORMS_MARK as char), text.strip_prefix('=')) {
        (Some(word), _) => ("=", word),
        (_, Some(word)) => (" ", word),
        _ => ("", text),
    };
    format!("\"{mark}{}{end}", text.replace('"', " ").replace('\0', ""))
}

/// The pairs of numbers in the table `extent`, as (first word, count).
fn read_extents(blob: &[u8], out: &mut Vec<(i32, i32)>) {
    let mut bytes = blob.iter();
    let mut number = || -> Option<i32> {
        let mut value = 0u32;
        for bits in (0..32).step_by(7) {
            let Some(&c) = bytes.next() else { return (bits > 0).then_some(value as i32) };
            value |= ((c & 0x7F) as u32) << bits;
            if c < 0x80 {
                break;
            }
        }
        Some(value as i32)
    };
    out.clear();
    let mut last = 0;
    while let Some(step) = number() {
        last += step;
        out.push((last, number().unwrap_or(0)));
    }
}

/// Whether the last page of an SQLite file is not complete. SQLite reads such a page
/// as if the rest of it were zeros, and then finds less.
pub(crate) fn end_is_cut_off(sqlite: &Connection, file: &Path) -> rusqlite::Result<bool> {
    let page: i64 = sqlite.query_row("PRAGMA page_size", [], |r| r.get(0))?;
    Ok(file.metadata().is_ok_and(|m| m.len() % page.max(1) as u64 != 0))
}

impl FtsIndex {
    pub fn open(file: &Path, diacritics: bool, strokes: bool, stemming: bool) -> Result<FtsIndex, Error> {
        let flags = OpenFlags::SQLITE_OPEN_READ_ONLY | OpenFlags::SQLITE_OPEN_NO_MUTEX;
        let broken = |e: rusqlite::Error| {
            eprintln!("FTS5 index: {}: {e}", file.display());
            damaged("the list of words")
        };
        let sqlite = Connection::open_with_flags(file, flags).map_err(broken)?;
        let version: i64 = sqlite.query_row("PRAGMA user_version", [], |r| r.get(0)).map_err(broken)?;
        if end_is_cut_off(&sqlite, file).map_err(broken)? {
            return Err(damaged("the list of words"));
        }
        if version != VERSION {
            return Err(Error::new(format!(
                "FTS5 index: {} cannot be read by this version of Isearch. Index the documents again.",
                file.display()
            )));
        }
        let row = RowPointer(Box::into_raw(Box::default()));
        register(&sqlite, row.0)?;
        Ok(FtsIndex { sqlite, row, diacritics, strokes, stemming })
    }

    /// One word or phrase, or several that are at most `near` words apart.
    /// The scores are BM25.
    pub fn search(
        &self,
        db: &Database,
        terms: &[Vec<u8>],
        near: Option<i32>,
        field: Option<&[u8]>,
    ) -> Result<IrSet, Error> {
        let mut result = IrSet::new();
        let field = match field {
            None => None,
            Some(name) => {
                let upper = name.to_ascii_uppercase();
                // As bytes: a name need not be UTF-8.
                let id: Option<i64> = self
                    .sqlite
                    .prepare_cached("SELECT id FROM field WHERE name=CAST(?1 AS TEXT)")?
                    .query_row([&upper], |r| r.get(0))
                    .optional()?;
                if id.is_none() {
                    not_present(name);
                    return Ok(result);
                }
                id
            }
        };

        let words: Vec<String> = terms
            .iter()
            .map(|t| {
                let t = make_utf8(t);
                quoted(&if self.diacritics { t.into_owned() } else { split_letters(&t, self.strokes) })
            })
            .collect();
        let query = match near {
            Some(distance) => format!("NEAR({} , {distance})", words.join(" ")),
            None => words.concat(),
        };

        let row = self.row.0;
        // SAFETY (here and below): SQLite uses the Row only inside of next().
        unsafe { (*row).rows = None };
        let mut stmt =
            self.sqlite.prepare_cached("SELECT rowid, isearch_row(words) FROM words WHERE words MATCH ?1")?;
        let mut found = stmt.query([&query])?;

        let mut places = match field {
            Some(id) => Some(Places::new(&self.sqlite, id)?),
            None => None,
        };

        let mut hits: Vec<(u64, i64, f64)> = Vec::new();
        let mut counts: Vec<i32> = Vec::new();
        let mut extents: Vec<(i32, i32)> = Vec::new();
        while let Some(r) = found.next()? {
            let record: i64 = r.get(0)?;

            if let Some(places) = &mut places {
                match places.find(record)? {
                    Place::Here(blob) => read_extents(blob, &mut extents),
                    Place::NotHere => continue,
                    Place::NoMore => break,
                }
            }

            let row = unsafe { &*row };
            counts.clear();
            counts.resize(row.phrase_length.len(), 0);
            for &(phrase, word) in &row.matches {
                let length = row.phrase_length[phrase as usize].max(1);
                let inside = field.is_none()
                    || extents
                        .iter()
                        .take_while(|(first, _)| *first <= word)
                        .any(|(first, count)| word + length <= first + count);
                if inside {
                    counts[phrase as usize] += 1;
                }
            }
            // Each word of a NEAR has to be in the field.
            if counts.is_empty() || counts.contains(&0) {
                continue;
            }

            // BM25, with the constants of FTS5, in the same order as the C++.
            // The weight for rare words needs the number of matches, and
            // follows below.
            let (k, b) = (1.2f64, 0.75f64);
            let mut score = 0.0;
            for &count in &counts {
                let count = count as f64;
                score += count * (k + 1.0)
                    / (count + k * (1.0 - b + b * row.length as f64 / row.average_length.max(1.0)));
            }
            hits.push((record as u64, counts.iter().map(|&c| c as i64).sum(), score));
        }

        let matching = hits.len() as f64;
        let rows = unsafe { (*row).rows }.unwrap_or(-1) as f64;
        let rarity = (1.0 + (rows - matching + 0.5) / (matching + 0.5)).ln();
        db.expect_lookups(hits.len());
        for (start, count, score) in hits {
            if let Some(doc) = db.lookup_gp(start).filter(|d| !d.deleted) {
                result.push(IResult { mdt: doc.id, hits: count, score: score * rarity });
            }
        }
        result.sort_by_index();
        Ok(result)
    }
}

/// Where one field is, record by record. Rows are read in batches, which grow
/// while most of them are needed: records with the word may be close together
/// or far apart.
struct Places<'a> {
    stmt: rusqlite::CachedStatement<'a>,
    field: i64,
    batch: VecDeque<(i64, Vec<u8>)>,
    size: usize,
    used: usize,
}

enum Place<'a> {
    Here(&'a [u8]),
    NotHere,
    /// Nor in any later record.
    NoMore,
}

impl<'a> Places<'a> {
    fn new(sqlite: &'a Connection, field: i64) -> Result<Places<'a>, Error> {
        let stmt = sqlite.prepare_cached(
            "SELECT record, words FROM extent WHERE field=?1 AND record>=?2 ORDER BY record LIMIT ?3",
        )?;
        Ok(Places { stmt, field, batch: VecDeque::new(), size: 4, used: 0 })
    }

    /// `record` must be larger each time.
    fn find(&mut self, record: i64) -> Result<Place<'_>, Error> {
        while self.batch.front().is_some_and(|(at, _)| *at < record) {
            self.batch.pop_front();
        }
        if self.batch.is_empty() {
            self.size = if self.used * 2 >= self.size { (self.size * 2).min(512) } else { (self.size / 2).max(4) };
            self.used = 0;
            let rows = self.stmt.query_map((self.field, record, self.size as i64), |r| Ok((r.get(0)?, r.get(1)?)))?;
            for row in rows {
                self.batch.push_back(row?);
            }
        }
        match self.batch.front() {
            None => Ok(Place::NoMore),
            Some((at, blob)) if *at == record => {
                self.used += 1;
                Ok(Place::Here(blob))
            }
            Some(_) => Ok(Place::NotHere),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn query_text() {
        assert_eq!(quoted("a b"), "\"a b\"");
        assert_eq!(quoted("a \"b*"), "\"a  b\" *");
    }

    #[test]
    fn extents() {
        let mut v = Vec::new();
        read_extents(&[3, 2, 0x80, 0x01, 5], &mut v);
        assert_eq!(v, [(3, 2), (131, 5)]);
        read_extents(&[], &mut v);
        assert!(v.is_empty());
    }
}
