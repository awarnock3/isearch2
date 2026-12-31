//! A minimal, read-only Rust port of the Isearch search path.
//!
//! It opens databases built by the C++ `Iindex` (64-bit format, SQLite
//! document table, either search engine) and answers the same queries as
//! `Isearch`: plain terms (ORed), `-and`, `-infix` and `-rpn`, with OR, AND,
//! ANDNOT and, for `-engine fts5`, NEAR; `field/term`, `term*` right
//! truncation, `term:N` weights and phrases, numbers, dates and areas, and
//! synonyms (`-syn`).
//! Indexing, doctypes and record display are not ported.

pub mod db;
mod fts;
pub mod irset;
pub mod query;
mod reader;
pub mod search;
mod stoplist;
pub mod text;
pub mod thesaurus;
mod values;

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
        Error(format!("SQLite: {e}"))
    }
}

/// How a query is written.
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Syntax {
    /// Words and phrases; any of them will do.
    Words,
    /// `-infix`: a and (b or c)
    Infix,
    /// `-rpn`: a b c or and
    Rpn,
}

/// Reads a query. Also returns its text as Isearch shows it, which is RPN for
/// an infix query. `all_and` turns every operator but NEAR into AND (`-and`).
pub fn parse_query(text: &[u8], syntax: Syntax, all_and: bool) -> Result<(Vec<u8>, Vec<query::Op>), Error> {
    let shown = if syntax == Syntax::Infix { query::infix_to_rpn(text)? } else { text.to_vec() };
    let mut ops = if syntax == Syntax::Words { query::parse_default(&shown) } else { query::parse_rpn(&shown) };
    // -and does not make an incomplete query a complete one.
    query::check(&ops)?;
    if all_and {
        query::all_and(&mut ops);
    }
    Ok((shown, ops))
}

/// Runs a query; the result is sorted by score, as Isearch shows it. An error if
/// a file of the database is damaged: the results would look complete.
pub fn run_query(searcher: &search::Searcher, ops: Vec<query::Op>) -> Result<irset::IrSet, Error> {
    // IDB::RunSearch asks the same things in this order.
    let db = searcher.db;
    db.check_fgdc()?;
    let set = searcher.search(&searcher.prepare(ops)?);
    db.take_problem()?;
    let mut set = set?;
    db.check_fgdc()?;
    set.sort_by_score();
    Ok(set)
}
