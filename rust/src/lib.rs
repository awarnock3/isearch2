//! A minimal, read-only Rust port of the Isearch search path.
//!
//! It opens indexes built by the C++ `Iindex` (64-bit format, SQLite
//! document table) and answers the same queries as `Isearch`: plain terms
//! (ORed), `-and`, and `-rpn` postfix queries with OR, AND and ANDNOT;
//! `field/term`, `term*` right truncation, `term:N` weights and phrases.
//! Indexing, doctypes, record display and numeric, date and geographic
//! searches are not ported.

pub mod db;
pub mod irset;
pub mod query;
pub mod search;
mod stoplist;

use std::fmt;

#[derive(Debug)]
pub struct Error(String);

impl Error {
    pub fn new(msg: String) -> Error {
        Error(msg)
    }
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.0)
    }
}

impl std::error::Error for Error {}

impl From<rusqlite::Error> for Error {
    fn from(e: rusqlite::Error) -> Error {
        Error(format!("document table: {e}"))
    }
}

/// Parses and runs a query; the result is sorted by score, as Isearch
/// shows it. `rpn` reads the query as postfix (`-rpn`); otherwise the
/// terms are ORed. `all_and` turns every operator into AND (`-and`).
pub fn run_query(db: &db::Database, query: &str, rpn: bool, all_and: bool) -> Result<irset::IrSet, Error> {
    let mut ops = if rpn { query::parse_rpn(query.as_bytes()) } else { query::parse_default(query.as_bytes()) };
    if all_and {
        query::all_and(&mut ops);
    }
    let s = search::Searcher::new(db);
    let mut set = s.search(&ops)?;
    set.sort_by_score();
    Ok(set)
}
