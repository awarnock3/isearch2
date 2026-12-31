//! Opening an Isearch database: the `.dbi` registry, the SQLite document
//! table (`.mdb`), the field table (`.dfd`), and the index of words: `.inx`
//! pointer files, or an FTS5 index (`.fts`, see fts.rs).
//!
//! Everything is read-only. Records are looked up in SQLite one at a time
//! and kept; a query that needs many records loads the whole table once,
//! after which a lookup is a binary search in memory.

use memmap2::Mmap;
use rusqlite::OptionalExtension;
use std::cell::{Cell, RefCell};
use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::fs::File;
use std::io::Write;
use std::path::{Path, PathBuf};

use crate::fts::FtsIndex;
use crate::reader::{InUse, SourceFiles};
use crate::stoplist::StopWords;
use crate::query::atoi;
use crate::thesaurus::{Fold, Thesaurus};
use crate::Error;

/// The index format this port reads: 64-bit offsets (see IsearchMagicNumber
/// in src/defs.hxx).
pub const MAGIC_NUMBER: i64 = 8;
/// StemRules in idb.cxx: the version of the rules for `Iindex -stem`.
const STEM_RULES: &str = "1";

/// One row of the document table (MDTREC), without its strings.
#[derive(Debug, Clone, Copy)]
pub struct Doc {
    /// 1-based MDT index (the `docs.id` column).
    pub id: u64,
    pub file_id: u32,
    /// Global file start.
    pub gfs: u64,
    /// Local record start and end (inclusive).
    pub lrs: u64,
    pub lre: u64,
    pub deleted: bool,
    /// gfs + lrs and gfs + lre: the record's global range.
    pub gstart: u64,
    pub gend: u64,
}

/// Displayable fields of a document, read on demand.
#[derive(Debug, Clone, Default)]
pub struct DocInfo {
    pub key: Vec<u8>,
    pub path: Vec<u8>,
    pub filename: Vec<u8>,
    pub lrs: u64,
    pub lre: u64,
}

#[derive(Debug, Clone)]
pub struct Field {
    /// Not always UTF-8.
    pub name: Vec<u8>,
    pub file_number: i64,
    pub field_type: String,
}

/// Once a query is expected to need this many single-record SQLite
/// lookups, the whole table is loaded instead. Loading 200,000 records
/// takes about as long as 3,000 single lookups.
const BULK_AFTER: u64 = 3_000;

/// Records found so far, keyed by global start; or, once loaded in bulk,
/// all of them.
#[derive(Default)]
struct DocCache {
    seen: BTreeMap<u64, Doc>,
    lookups: u64,
    /// All records sorted by gstart, once loaded.
    all: Option<Vec<Doc>>,
}

#[derive(Default)]
struct Files {
    ids: HashMap<(i64, Vec<u8>), u32>,
    paths: Vec<PathBuf>,
    sources: SourceFiles,
}

pub struct Database {
    pub stem: PathBuf,
    sqlite: rusqlite::Connection,
    total: usize,
    dir_paths: HashMap<i64, Vec<u8>>,
    cache: RefCell<DocCache>,
    files: RefCell<Files>,
    pub fields: Vec<Field>,
    /// One mapped `.inx` file per chunk, in search order; none with FTS5.
    pub chunks: Vec<Mmap>,
    /// The index of words, for a database made with `Iindex -engine fts5`.
    pub fts: Option<FtsIndex>,
    pub stop_words: StopWords,
    /// Whether dashes, curly quotes and so on are between words. Not so in
    /// databases made before that was possible: their index is in another order.
    pub blank_marks: bool,
    /// Whether the index of words is sorted without accents (INDEX::
    /// SetFolding). Not so with FTS5, which does that itself.
    pub fold_accents: bool,
    /// Whether letters with a stroke are compared as those without.
    pub strokes: bool,
    /// Whether accents matter (`Iindex -diacritics`).
    pub diacritics: bool,
    pub wrong_endian: bool,
    /// The type of all documents, if they have the same.
    pub doctype: String,
    /// What was wrong with the files of the database: INDEX::SearchError. If
    /// there is something, the results are not complete.
    problem: RefCell<Option<Error>>,
    /// What the last search told the user about the query.
    remarks: RefCell<Vec<Vec<u8>>>,
    /// Whether there may be FGDC documents.
    has_fgdc: Cell<bool>,
    /// As long as this is there, Iindex does not exchange the files.
    _in_use: InUse,
}

/// INDEX::SetDamaged: the error for `what`, such as "the list of words".
pub(crate) fn damaged(what: &str) -> Error {
    Error::new(format!("ERROR: The database is damaged: {what} cannot be read. Index the documents again."))
}

/// Says on the console why a file cannot be read, as perror() does.
pub(crate) fn say_why(p: &Path, e: &std::io::Error) {
    // Without " (os error 2)".
    let reason = e.to_string();
    eprintln!("{}: {}", p.display(), reason.split(" (os error").next().unwrap_or(""));
}

/// Reads a value from the `.dbi` registry, e.g. `DbInfo/MagicNumber`.
/// The registry is a tree written one node per line as `+name`, indented
/// one space per level; a leaf value is the single child of its node.
fn registry_value(text: &str, path: &[&str]) -> Option<String> {
    let mut want = 0;
    let mut lines = text.lines();
    while let Some(line) = lines.next() {
        let depth = line.len() - line.trim_start_matches(' ').len();
        let Some(name) = line.trim_start_matches(' ').strip_prefix('+') else { continue };
        if depth == want && want < path.len() && name == path[want] {
            want += 1;
            if want == path.len() {
                let v = lines.next()?;
                return v.trim_start_matches(' ').strip_prefix('+').map(str::to_string);
            }
        }
    }
    None
}

/// File names need not be UTF-8.
fn path_from_bytes(name: Vec<u8>) -> PathBuf {
    #[cfg(unix)]
    {
        use std::os::unix::ffi::OsStringExt;
        PathBuf::from(std::ffi::OsString::from_vec(name))
    }
    #[cfg(not(unix))]
    PathBuf::from(String::from_utf8_lossy(&name).into_owned())
}

/// What a path in the document table begins with if the text of the document
/// was unpacked to the folder `<stem>.unpacked` (books in EPUB, Word files).
const UNPACKED: &[u8] = b"*.unpacked/";

/// The real path of such text, as FullPath() in common.cxx. Others stay as
/// they are.
fn full_path(stem: &[u8], stored: &[u8]) -> Vec<u8> {
    match stored.strip_prefix(UNPACKED) {
        Some(rest) => [stem, &UNPACKED[1..], rest].concat(),
        None => stored.to_vec(),
    }
}

/// The path and name of the document itself, as OriginalFile() in common.cxx.
fn original_file(stored: Vec<u8>, name: Vec<u8>) -> (Vec<u8>, Vec<u8>) {
    let (Some(mut rest), Some(file)) = (stored.strip_prefix(UNPACKED), name.strip_suffix(b".txt")) else {
        return (stored, name);
    };
    let mut path = Vec::new();
    while let Some(&c) = rest.first() {
        let letter = match rest.get(..3) {
            Some(b"%2E") => Some(b'.'),
            Some(b"%25") => Some(b'%'),
            Some(b"%3A") => Some(b':'),
            _ => None,
        };
        path.push(letter.unwrap_or(c));
        rest = &rest[if letter.is_some() { 3 } else { 1 }..];
    }
    (path, file.to_vec())
}

/// Maps a file of the index that is mostly binary searched. Not for the
/// documents: anybody can change those, and if a mapped file gets shorter, the
/// program that reads it is stopped. Without MADV_RANDOM each page
/// fault reads a whole readahead window (8 MB on some disks), which made
/// cold-cache searches read hundreds of times more than they use.
pub(crate) fn map_file(p: &Path) -> std::io::Result<Mmap> {
    let f = File::open(p)?;
    // SAFETY: the index is opened read-only, and InUse keeps Iindex from
    // changing it while a search runs.
    let m = unsafe { Mmap::map(&f)? };
    #[cfg(unix)]
    let _ = m.advise(memmap2::Advice::Random);
    Ok(m)
}

/// Asks for a byte range that is about to be read in order. Done in pieces
/// because the kernel may cap how much one request reads.
pub(crate) fn prefetch(m: &Mmap, start: usize, end: usize) {
    #[cfg(unix)]
    {
        const PIECE: usize = 1 << 20;
        let end = end.min(m.len());
        for at in (start..end).step_by(PIECE) {
            let _ = m.advise_range(memmap2::Advice::WillNeed, at, PIECE.min(end - at));
        }
    }
    #[cfg(not(unix))]
    let _ = (m, start, end);
}

/// Parses the `.dfd` field table (see DFDT::SaveTable): a count, then per
/// field its file number, an attribute count, and (set id, type, value)
/// triples. Attribute type 1 is the field name, 8 the field type. None if a
/// part of it is missing.
fn read_dfd(data: &[u8]) -> Option<Vec<Field>> {
    fn number<T: std::str::FromStr>(line: &[u8]) -> Option<T> {
        std::str::from_utf8(line).ok()?.trim().parse().ok()
    }
    let mut lines = data.strip_suffix(b"\n")?.split(|&c| c == b'\n');
    let mut out = Vec::new();
    for _ in 0..number::<usize>(lines.next()?)? {
        let mut f = Field { name: Vec::new(), file_number: number(lines.next()?)?, field_type: String::new() };
        for _ in 0..number::<usize>(lines.next()?)? {
            let (_set, kind, value) = (lines.next()?, lines.next()?, lines.next()?);
            match kind.trim_ascii() {
                b"1" => f.name = value.to_vec(),
                b"8" => f.field_type = String::from_utf8_lossy(value).into_owned(),
                _ => {}
            }
        }
        out.push(f);
    }
    Some(out)
}

impl Database {
    /// Opens the database whose files are `<stem>.dbi`, `<stem>.mdb`, ...
    pub fn open(stem: &Path) -> Result<Database, Error> {
        let with = |ext: &str| {
            let mut s = stem.as_os_str().to_owned();
            s.push(ext);
            PathBuf::from(s)
        };
        let in_use = InUse::take(stem);
        let dbi = std::fs::read(with(".dbi"))
            .map(|b| String::from_utf8_lossy(&b).into_owned())
            .map_err(|_| {
                if with(".vdb").exists() || stem.extension().is_some_and(|e| e == "vdb") && stem.exists() {
                    return Error::new(format!(
                        "{} is a list of databases (.vdb). This port searches only one database at a time.",
                        stem.display()
                    ));
                }
                Error::new(format!("Database {} does not exist.", stem.display()))
            })?;
        let magic: i64 = registry_value(&dbi, &["DbInfo", "MagicNumber"])
            .and_then(|s| s.trim().parse().ok())
            .unwrap_or(0);
        if magic != MAGIC_NUMBER {
            return Err(Error::new(format!(
                "The specified database is not compatible with this version (index format {magic}, need {MAGIC_NUMBER})."
            )));
        }
        let big = registry_value(&dbi, &["DbInfo", "BigEndian"]).map(|s| s.trim() == "1").unwrap_or(false);
        let wrong_endian = big != cfg!(target_endian = "big");

        let mdb = with(".mdb");
        // SQLite takes a file of 0 or 1 bytes for a list without documents. The
        // header of such a file alone has 100 bytes.
        if !mdb.metadata().is_ok_and(|m| m.len() >= 100) {
            return Err(if !mdb.exists() && with(".mdt").exists() {
                Error::new(format!(
                    "{} not found: this port reads only the SQLite document table (convert a flat .mdt with Iutil first).",
                    mdb.display()
                ))
            } else {
                Error::new(
                    "ERROR: The database is damaged: the list of documents is missing. Index the documents again."
                        .into(),
                )
            });
        }
        let no_documents = |e: rusqlite::Error| {
            eprintln!("{}: {e}", mdb.display());
            damaged("the list of documents")
        };
        let sqlite = rusqlite::Connection::open_with_flags(
            &mdb,
            rusqlite::OpenFlags::SQLITE_OPEN_READ_ONLY | rusqlite::OpenFlags::SQLITE_OPEN_NO_MUTEX,
        )
        .map_err(no_documents)?;
        if crate::fts::end_is_cut_off(&sqlite, &mdb).map_err(no_documents)? {
            return Err(damaged("the list of documents"));
        }
        // One transaction for all that follows. Otherwise SQLite locks the file
        // and looks for changes again for each record.
        let read_paths = || -> rusqlite::Result<(HashMap<i64, Vec<u8>>, i64)> {
            sqlite.execute_batch("BEGIN")?;
            let mut st = sqlite.prepare("SELECT id, path FROM paths")?;
            let rows = st.query_map([], |r| {
                Ok((r.get::<_, i64>(0)?, full_path(stem.as_os_str().as_encoded_bytes(), r.get_ref(1)?.as_bytes()?)))
            })?;
            let paths = rows.collect::<rusqlite::Result<_>>()?;
            Ok((paths, sqlite.query_row("SELECT count(*) FROM docs", [], |r| r.get(0))?))
        };
        let (dir_paths, total) = read_paths().map_err(no_documents)?;

        // Without any fields there is no such file.
        let fields = match std::fs::read(with(".dfd")) {
            Ok(data) => read_dfd(&data).ok_or_else(|| damaged("the list of fields"))?,
            Err(_) if with(".dfd").exists() || with(".001").exists() => return Err(damaged("the list of fields")),
            Err(_) => Vec::new(),
        };

        // The .num file holds the number of .inx chunks; with more than
        // one, they are named .inx.1, .inx.2, ...
        let inx = with(".inx");
        let mut chunks = Vec::new();
        let num = match std::fs::read(with(".num")) {
            Ok(text) if text.is_empty() && !with(".fts").exists() => {
                return Err(damaged("the number of parts of the index"));
            }
            Ok(text) => Some(atoi(&text)),
            Err(_) => None,
        };
        let setting = |name| registry_value(&dbi, &["DbInfo", name]).unwrap_or_default();
        // IDB::GetFolding: older databases do not say this.
        let strokes = setting("Strokes").trim() == "1";
        let fts = match setting("Engine").to_ascii_lowercase().as_str() {
            "" | "isearch" => None,
            "fts5" => {
                let stemming = setting("Stemming");
                if !matches!(stemming.trim(), "" | STEM_RULES) {
                    return Err(Error::new(format!(
                        "The database {} was made with other rules for -stem than this version of Isearch has.\n\
                         Index the documents again.",
                        with("").display()
                    )));
                }
                let diacritics = setting("Diacritics").trim() == "1";
                Some(FtsIndex::open(&with(".fts"), diacritics, strokes, !stemming.trim().is_empty())?)
            }
            other => return Err(Error::new(format!("The database needs the search engine {other}."))),
        };
        // IDB::GetDiacritics: databases of the first engine that do not say it are
        // older ones, in which accents matter.
        let diacritics = match setting("Diacritics").trim() {
            "" => fts.is_none(),
            other => other == "1",
        };
        let fold_accents = fts.is_none() && !diacritics;
        let blank_marks = fold_accents || setting("BlankMarks").trim() == "1";
        let languages = setting("Language");
        let stop_words = StopWords::new(if languages.is_empty() { "en" } else { &languages }, !diacritics);
        let map_words = |p: PathBuf| match map_file(&p) {
            Ok(m) if m.len() % 8 == 0 => Ok(m),
            Ok(_) => Err(damaged("the list of words")),
            Err(e) => {
                say_why(&p, &e);
                Err(damaged("the list of words"))
            }
        };
        match num {
            _ if fts.is_some() => {}
            Some(n) if n > 1 => {
                for k in 1..=n {
                    let mut p = inx.as_os_str().to_owned();
                    p.push(format!(".{k}"));
                    chunks.push(map_words(PathBuf::from(p))?);
                }
            }
            Some(n) if n < 1 => {}
            _ => chunks.push(map_words(inx)?),
        }

        // The first databases with FGDC do not have this entry.
        let doctype = setting("DocType");
        let has_fgdc = setting("Fgdc").trim() == "1"
            || doctype.eq_ignore_ascii_case("FGDC")
            || with(".fgdc-sources").exists()
            || with(".fgdc-pending").exists();
        Ok(Database {
            stem: stem.to_path_buf(),
            sqlite,
            total: total as usize,
            dir_paths,
            cache: RefCell::new(DocCache::default()),
            files: RefCell::new(Files::default()),
            fields,
            chunks,
            fts,
            stop_words,
            blank_marks,
            fold_accents,
            strokes,
            diacritics,
            wrong_endian,
            doctype,
            problem: RefCell::new(None),
            remarks: RefCell::default(),
            has_fgdc: Cell::new(has_fgdc),
            _in_use: in_use,
        })
    }

    /// INDEX::Remark: tells the user something about the query, such as that there
    /// is no such field. Each remark comes only once in a search.
    pub(crate) fn remark(&self, parts: &[&[u8]]) {
        let line = [parts.concat().as_slice(), b"\n"].concat();
        let mut remarks = self.remarks.borrow_mut();
        if !remarks.contains(&line) {
            let _ = std::io::stderr().write_all(&line);
            remarks.push(line);
        }
    }

    /// The remark that the database has no such field. The name need not be UTF-8.
    pub(crate) fn remark_no_field(&self, field: &[u8]) {
        self.remark(&[b"Field ", field, b" not present in this index."]);
    }

    /// Forgets the remarks, for the next search.
    pub(crate) fn clear_remarks(&self) {
        self.remarks.borrow_mut().clear();
    }

    /// Remembers what is wrong with the files of the database, for take_problem().
    /// The first one counts.
    pub(crate) fn set_problem(&self, e: Error) {
        self.problem.borrow_mut().get_or_insert(e);
    }

    fn documents_damaged(&self, e: &rusqlite::Error) {
        if self.problem.borrow().is_none() {
            eprintln!("{}.mdb: {e}", self.stem.display());
        }
        self.set_problem(damaged("the list of documents"));
    }

    /// The error, if the files of the database could not be read since the last time.
    /// All results are wrong then.
    pub fn take_problem(&self) -> Result<(), Error> {
        self.problem.take().map_or(Ok(()), Err)
    }

    /// IDB::ValidateFgdcSources: an error if a file with FGDC has changed since it
    /// was indexed. To be asked before and after a search.
    pub fn check_fgdc(&self) -> Result<(), Error> {
        if !self.has_fgdc.get() {
            return Ok(());
        }
        let mut names = BTreeSet::new();
        let mut read = || -> rusqlite::Result<()> {
            let mut st = self.sqlite.prepare_cached(
                "SELECT DISTINCT path, filename FROM docs WHERE deleted=0 AND doctype='FGDC' COLLATE NOCASE",
            )?;
            let mut rows = st.query([])?;
            while let Some(r) = rows.next()? {
                let path = self.dir_paths.get(&r.get(0)?).cloned().unwrap_or_default();
                names.insert([path.as_slice(), r.get_ref(1)?.as_bytes()?].concat());
            }
            Ok(())
        };
        if let Err(e) = read() {
            self.documents_damaged(&e);
            return self.take_problem();
        }
        if names.is_empty() {
            self.has_fgdc.set(false);
            return Ok(());
        }
        crate::reader::check_sources(&self.stem, &names)
    }

    /// The synonyms given with `Iindex -syn`.
    pub fn thesaurus(&self) -> Thesaurus {
        let fold = match (self.diacritics, self.strokes) {
            (true, _) => Fold::Nothing,
            (_, false) => Fold::Accents,
            (_, true) => Fold::Strokes,
        };
        Thesaurus::open(&self.stem, fold, self.wrong_endian)
    }

    pub fn total_docs(&self) -> usize {
        self.total
    }

    fn file_id(&self, path_id: i64, filename: &[u8]) -> u32 {
        let mut f = self.files.borrow_mut();
        if let Some(&id) = f.ids.get(&(path_id, filename.to_vec())) {
            return id;
        }
        let mut full = self.dir_paths.get(&path_id).cloned().unwrap_or_default();
        full.extend_from_slice(filename);
        let id = f.paths.len() as u32;
        f.paths.push(path_from_bytes(full));
        f.ids.insert((path_id, filename.to_vec()), id);
        id
    }

    fn row_doc(&self, r: &rusqlite::Row) -> rusqlite::Result<Doc> {
        let filename = r.get_ref(2)?.as_bytes()?;
        Ok(Doc {
            id: r.get::<_, i64>(0)? as u64,
            file_id: self.file_id(r.get(1)?, filename),
            gfs: r.get::<_, i64>(3)? as u64,
            lrs: r.get::<_, i64>(4)? as u64,
            lre: r.get::<_, i64>(5)? as u64,
            deleted: r.get::<_, i64>(6)? != 0,
            gstart: r.get::<_, i64>(7)? as u64,
            gend: r.get::<_, i64>(8)? as u64,
        })
    }

    fn load_all(&self) -> Vec<Doc> {
        let mut out = Vec::with_capacity(self.total);
        let mut read = || -> rusqlite::Result<()> {
            let q = "SELECT id, path, filename, gfs, lrs, lre, deleted, gstart, gend FROM docs";
            let mut st = self.sqlite.prepare(q)?;
            let mut rows = st.query([])?;
            // Consecutive records are usually in the same file.
            let mut last: Option<(i64, Vec<u8>, u32)> = None;
            while let Some(r) = rows.next()? {
                let (path_id, name) = (r.get::<_, i64>(1)?, r.get_ref(2)?.as_bytes()?);
                let file_id = match &last {
                    Some((p, n, id)) if *p == path_id && n.as_slice() == name => *id,
                    _ => {
                        let id = self.file_id(path_id, name);
                        last = Some((path_id, name.to_vec(), id));
                        id
                    }
                };
                let g = |i| r.get::<_, i64>(i).map(|n| n as u64);
                out.push(Doc {
                    id: g(0)?,
                    file_id,
                    gfs: g(3)?,
                    lrs: g(4)?,
                    lre: g(5)?,
                    deleted: g(6)? != 0,
                    gstart: g(7)?,
                    gend: g(8)?,
                });
            }
            Ok(())
        };
        if let Err(e) = read() {
            self.documents_damaged(&e);
        }
        out.sort_by(|a, b| a.gstart.cmp(&b.gstart).then(b.id.cmp(&a.id)));
        out
    }

    /// Tells the cache that about `n` more lookups are coming, so it can
    /// load the whole table up front instead of one record at a time.
    pub fn expect_lookups(&self, n: usize) {
        let need = {
            let c = self.cache.borrow();
            c.all.is_none() && c.lookups + n as u64 > BULK_AFTER
        };
        if need {
            let all = self.load_all();
            self.cache.borrow_mut().all = Some(all);
        }
    }

    /// MDT::LookupByGp: the record whose [gstart, gend] holds `gp`. Like
    /// MdtSqlite, takes the last record starting at or before `gp`.
    pub fn lookup_gp(&self, gp: u64) -> Option<Doc> {
        let mut c = self.cache.borrow_mut();
        if let Some(all) = &c.all {
            let n = all.partition_point(|d| d.gstart <= gp);
            return (n > 0 && gp <= all[n - 1].gend).then(|| all[n - 1]);
        }
        if let Some((_, d)) = c.seen.range(..=gp).next_back() {
            if gp <= d.gend {
                return Some(*d);
            }
        }
        c.lookups += 1;
        if c.lookups > BULK_AFTER {
            drop(c);
            let all = self.load_all();
            self.cache.borrow_mut().all = Some(all);
            return self.lookup_gp(gp);
        }
        let q = "SELECT id, path, filename, gfs, lrs, lre, deleted, gstart, gend FROM docs WHERE gstart<=?1 ORDER BY gstart DESC LIMIT 1";
        let found = self
            .sqlite
            .prepare_cached(q)
            .and_then(|mut st| st.query_row([gp as i64], |r| self.row_doc(r)).optional());
        let d = found.unwrap_or_else(|e| {
            self.documents_damaged(&e);
            None
        })?;
        c.seen.insert(d.gstart, d);
        (gp <= d.gend).then_some(d)
    }

    /// Gives `f` at most `len` bytes of a document's file, from `at` on; fewer if the
    /// file ends there. None if it cannot be opened.
    pub fn with_source<R>(&self, file_id: u32, at: u64, len: usize, f: impl FnOnce(&[u8]) -> R) -> Option<R> {
        let files = &mut *self.files.borrow_mut();
        files.sources.read(file_id, &files.paths[file_id as usize], at, len, f)
    }

    /// Displayable fields for one result, from SQLite.
    pub fn doc_info(&self, mdt_index: u64) -> Result<DocInfo, Error> {
        let q = "SELECT d.key, p.path, d.filename, d.lrs, d.lre FROM docs d JOIN paths p ON p.id=d.path WHERE d.id=?1";
        self.sqlite
            .query_row(q, [mdt_index as i64], |r| {
                let bytes = |i| -> rusqlite::Result<Vec<u8>> { Ok(r.get_ref(i)?.as_bytes()?.to_vec()) };
                let (path, filename) = original_file(bytes(1)?, bytes(2)?);
                Ok(DocInfo {
                    key: bytes(0)?,
                    path,
                    filename,
                    lrs: r.get::<_, i64>(3)? as u64,
                    lre: r.get::<_, i64>(4)? as u64,
                })
            })
            .map_err(|_| damaged("the list of documents"))
    }

    /// The field's data file (`<stem>.NNN`), or None if the field is unknown.
    /// Like IDB::DfdtGetFileName, the name is matched upper-cased.
    pub fn field(&self, name: &[u8]) -> Option<(&Field, PathBuf)> {
        let name = name.to_ascii_uppercase();
        let f = self.fields.iter().find(|f| f.name == name && (1..=999).contains(&f.file_number))?;
        let mut p = self.stem.as_os_str().to_owned();
        p.push(format!(".{:03}", f.file_number));
        Some((f, PathBuf::from(p)))
    }

    /// SRCH_DATE::GetTodaysDate, such as 20261230. SQLite knows the time zone.
    pub fn today(&self) -> f64 {
        self.sqlite
            .query_row("SELECT CAST(strftime('%Y%m%d', 'now', 'localtime') AS REAL)", [], |r| r.get(0))
            .unwrap_or(-1.0)
    }

    pub fn read_gp(&self, m: &[u8], i: usize) -> u64 {
        let b: [u8; 8] = m[i * 8..i * 8 + 8].try_into().unwrap();
        let v = u64::from_ne_bytes(b);
        if self.wrong_endian { v.swap_bytes() } else { v }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn unpacked() {
        assert_eq!(full_path(b"/db/B", b"*.unpacked//a/"), b"/db/B.unpacked//a/");
        assert_eq!(full_path(b"/db/B", b"/a/"), b"/a/");
        let of = |p: &str, n: &str| {
            let (p, n) = original_file(p.into(), n.into());
            String::from_utf8([p, n].concat()).unwrap()
        };
        assert_eq!(of("*.unpacked/%2E%2E/100%25/C%3A/", "m.epub.txt"), "../100%/C:/m.epub");
        assert_eq!(of("/a%25/", "m.txt"), "/a%25/m.txt");
    }

    #[test]
    fn fields() {
        let whole = b"2\n1\n1\n1.2\n1\nGR\xf6SSE\n2\n2\n1.2\n1\nDAY\n1.2\n8\nDATE\n";
        let read = read_dfd(whole).unwrap();
        assert_eq!((read[0].name.as_slice(), read[1].field_type.as_str()), (&b"GR\xf6SSE"[..], "DATE"));
        // Any part that is missing is an error.
        assert!((0..whole.len()).all(|n| read_dfd(&whole[..n]).is_none()));
        assert!(read_dfd(b"0\n").unwrap().is_empty());
    }

    #[test]
    fn registry() {
        let t = "+DbInfo\n +VersionNumber\n  +2.00\n +MagicNumber\n  +8\n +BigEndian\n  +0\n";
        assert_eq!(registry_value(t, &["DbInfo", "MagicNumber"]).as_deref(), Some("8"));
        assert_eq!(registry_value(t, &["DbInfo", "BigEndian"]).as_deref(), Some("0"));
        assert_eq!(registry_value(t, &["DbInfo", "Nope"]), None);
    }
}
