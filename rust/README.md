# isearch-rs

A minimal Rust port of the Isearch **search** path. It reads indexes built
by the C++ `Iindex` and returns the same results as `Isearch`: the same
documents, in the same order, with the same scores.

It exists to compare the two languages on one large index. It is not a
replacement for the C++ programs.

## What is ported

- Opening a database: `.dbi` (format 8, 64-bit offsets), the SQLite
  document table `.mdb`, the field table `.dfd`, and the index of words of
  either engine: the `.inx` chunks, or `.fts` (`Iindex -engine fts5`).
- Queries: terms ORed (the default), `-and`, `-infix` and `-rpn`, with `OR`,
  `AND`, `ANDNOT` and, for `fts5`, `NEAR`. A query that is not complete is
  refused with the same message.
- Books in EPUB and Word files, whose text `Iindex` keeps in
  `<database>.unpacked`. Results name the original file.
- Terms: `field/term`, `term*` (right truncation), `term:N` (weight) and
  phrases.
- Numbers, dates and areas, in databases of types that have them, such as `ISO19115`
  and `FGDC`. For example: `datestamp/>=2020-05`, `extent.beginposition/1985..1990`
  and `RECT{50 40 -10 20}`. `TUTORIAL.md` describes them.
- Fields of codes, such as `icn/us` and `kd/b2` in databases of the type `USPTO`. There,
  a word such as "US" or "or" counts like any other.
- Very common words are left out, in the languages of the database
  (`Iindex -language`). The lists are read from `../src/sw.hxx` and
  `../src/language.hxx` when the program is compiled.
- Words with or without their accents, `-diacritics`, and documents in
  Windows-1252.
- Other forms of a word (`Iindex -stem`). The rules are those of the C++:
  `build.rs` compiles `../src/stem.cxx`, `../src/stemfts.cxx` and the Snowball
  stemmers into the program.
- Synonyms (`Iindex -syn`, then `-syn` in the search).
- Scoring, with BM25 for `fts5`, and the 0–100 scaled score.
- Output: Isearch's normal, `-t` and `-json` formats, `-startdoc`,
  `-enddoc`, `-byterange`.
- What the C++ says about a query that finds nothing, such as that there is no such
  field, or that the query has only very common words.
- The checks. If a file of the database is damaged or missing, the search ends with
  a message and exit code 1, and there are no results: a part of them would look like
  all of them. A database of FGDC files is not searched when one of those has changed,
  as in the C++.
- The lock (`<database>.use`). `Iindex` can bring a database up to date while others
  search it.

## What is not

- Indexing, doctypes and record display. Results have no brief.
- Flat `.mdt` document tables. Convert them to SQLite with `Iutil` first.
- Lists of databases (`.vdb`). There is a message that says so.
- The `warning` in the JSON for a book or Word file that has changed since it was
  indexed.
- Writing anything. The index is opened read-only.

## Files that change during a search

The files of the index are mapped into memory: the lock keeps `Iindex` from changing
them. The documents are read, not mapped. Anybody can change those, and a program that
reads a mapped file is stopped (`SIGBUS`) if the file gets shorter.

## Same answers, on purpose

The port follows the C++ step by step, so that a query
means the same thing to both programs:

- The binary search probes the same entries in the same order.
- Result sets are sorted by MDT index **highest first**, as
  `IrsetIndexCompare` does. That order decides the order scores are summed
  in, and so the last bits of each score.
- `ANDNOT` keeps the left operand's documents that are not in the right
  operand, and keeps the right operand's score range, as in the C++.
- For `fts5`, both programs ask SQLite for the places of the words and compute
  BM25 themselves, in the same order. Keep the SQLite of `rusqlite` at the
  version in `vendor/sqlite`, now 3.55.0 in both: 3.46.0 counted too few words
  in some searches with `near`, which changed the order of the results.

It matches the C++ of 31 December 2026, which compares long phrases to their end
and keeps phrases inside their field. An older `Isearch`
gives other results for some queries; `CHANGES` and `docs/BUG_CATALOG.md` say
which.

## Build

    cd rust
    cargo build --release

The binary is `target/release/isearch-rs`. SQLite is compiled in
(`rusqlite` with the `bundled` feature). Besides Rust you need a C and a C++
compiler, for SQLite and the stemmers.

## Use

    target/release/isearch-rs -d /path/to/db -q battery lithium
    target/release/isearch-rs -d /path/to/db -json -rpn neural network and
    target/release/isearch-rs -d /path/to/db -infix 'patent (neural near/3 network)'

`-stats` prints open and search times and the number of text reads to
stderr. `-repeat N` runs the query N times in one process and prints
timings.

## Checking and timing against Isearch

    tools/compare.py ../bin/Isearch target/release/isearch-rs DB tools/queries-patent.txt
    tools/bench.py   ../bin/Isearch target/release/isearch-rs DB tools/queries-patent.txt out.json [--cold --source FILE...]

`compare.py` runs every query through both programs with `-json` and
requires identical results and messages (the brief is ignored).
`queries-codes.txt` is for databases of the type `USPTO`.
`random_queries.py` makes query files out of the words of some documents:

    tools/random_queries.py 400 1 TITLE,BODY docs/*.sgml > /tmp/queries
    tools/compare.py ../bin/Isearch target/release/isearch-rs DB /tmp/queries

`damage.py` checks the messages for damaged databases. It makes its own database in a
new temporary folder, and needs `Iindex`:

    tools/damage.py ../bin target/release/isearch-rs

`random_values.py` does the same for the numbers, dates and areas of a database:

    tools/random_values.py 400 1 DB wind sea > /tmp/queries

`bench.py` times each query as a separate process, warm or with the files
evicted from the page cache.
