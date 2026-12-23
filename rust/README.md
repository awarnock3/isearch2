# isearch-rs

A minimal Rust port of the Isearch **search** path. It reads indexes built
by the C++ `Iindex` and returns the same results as `Isearch`: the same
documents, in the same order, with the same scores.

It exists to compare the two languages on one large index. It is not a
replacement for the C++ programs.

## What is ported

- Opening a database: `.dbi` (format 8, 64-bit offsets), the SQLite
  document table `.mdb`, the field table `.dfd`, and the `.inx` chunks.
- Queries: terms ORed (the default), `-and`, and `-rpn` with `OR`, `AND`,
  `ANDNOT`.
- Terms: `field/term`, `term*` (right truncation), `term:N` (weight),
  phrases, and the leading-stop-word handling.
- Scoring and the 0–100 scaled score.
- Output: Isearch's normal, `-t` and `-json` formats, `-startdoc`,
  `-enddoc`, `-byterange`.

## What is not

- Indexing, doctypes and record display. Results have no brief.
- Numeric, date and geographic searches, `NEAR`, `-infix`, `-syn`.
- Flat `.mdt` document tables. Convert them to SQLite with `Iutil` first.
- Writing anything. The index is opened read-only.

## Same answers, on purpose

The port follows the C++ step by step, including its quirks, so that a
query means the same thing to both programs:

- The binary search probes the same entries in the same order.
- Result sets are sorted by MDT index **highest first**, as
  `IrsetIndexCompare` does. That order decides the order scores are summed
  in, and so the last bits of each score.
- `ANDNOT` keeps the left operand's documents that are not in the right
  operand, and keeps the right operand's score range, as in the C++.
- In the default query mode, a whole quoted phrase keeps its closing quote
  (`"a b"` searches for `a b"`). Once one term was quoted, later terms no
  longer have `:N` weights split off.

One difference: for a field search, the C++ caches the first 50,000
(start, end) pairs of the field file. When the cache slides to a new
window, later lookups still index it as if it started at pair 0. This port
does a plain binary search over the whole file.

## Build

    cd rust
    cargo build --release

The binary is `target/release/isearch-rs`. SQLite is compiled in
(`rusqlite` with the `bundled` feature), so nothing else is needed.

## Use

    target/release/isearch-rs -d /path/to/db -q battery lithium
    target/release/isearch-rs -d /path/to/db -json -rpn neural network and

`-stats` prints open and search times and the number of text reads to
stderr. `-repeat N` runs the query N times in one process and prints
timings.

## Checking and timing against Isearch

    tools/compare.py ../bin/Isearch target/release/isearch-rs DB tools/queries-patent.txt
    tools/bench.py   ../bin/Isearch target/release/isearch-rs DB tools/queries-patent.txt out.json [--cold --source FILE...]

`compare.py` runs every query through both programs with `-json` and
requires identical results (the brief is ignored). `bench.py` times each
query as a separate process, warm or with the files evicted from the page
cache.
