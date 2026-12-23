# Search performance

What was slow in searching and indexing, what was changed in December 2026,
and what to keep in mind when changing this code. The index format is the
same, and so are the options, but `-m` has a new default. Where results differ from before, that is a bug fixed
in [BUG_CATALOG.md](BUG_CATALOG.md); see "What has changed in the index"
below.

## Results

42 queries (words, wildcards, phrases, fields, `-and` and `-rpn`) against
198,175 US patents, a 1.6 GB index. Each query was run 7 times with the
files already in memory; the times are the sums of the median times.

| Build | Total | Median query | Slowest query |
|---|---|---|---|
| Before (`b22cfca`) | 80.9 s | 360 ms | 46.7 s |
| 1. Document lookups | 11.7 s | 109 ms | 4.2 s |
| 2. Result sets | 9.2 s | 91 ms | 2.8 s |
| 3. Field tables | 6.6 s | 86 ms | 2.8 s |

Each row includes the ones above it. The slowest query is `a*`, which
matches every document. A query that finds few documents was already quick
and is no quicker now.

Sections 4 and 5 came later and were measured on another day, when the
machine was busier, together with the builds before them. These are the sums
of the best of 5 times (of 1 for the first build), and the processor time:

| Build | Total | Median query | Slowest query | Processor time |
|---|---|---|---|---|
| Before (`b22cfca`) | 131.6 s | 632 ms | 74.7 s | 117.4 s |
| 1 to 3 | 11.4 s | 123 ms | 5.4 s | 10.3 s |
| 4 and 5 | 5.0 s | 82 ms | 1.9 s | 4.6 s |

All 53 queries (11 more of phrases) give the same matches in the same order
in the last two builds, with every match listed.

When the files are not in memory, reading the disk takes most of the time.
Twelve of the queries took 171 s in all before and 102 s after.

Every build gave the same documents, in the same order, with the same
scores, for all 42 queries.

`-O3 -flto` instead of `-O2` gained another 2%, which is not worth a change
to the build.

## The FTS5 engine

`Iindex -engine fts5` keeps the index of words in SQLite FTS5. Measured on
23 December 2026 with 198,175 US patents (1.7 GB of text), `-m 400`, and the
same 53 queries, showing the first ten results. Best of 3 times each, with
the files in memory:

| | `isearch` | `fts5` |
|---|---|---|
| Indexing, elapsed | 193 s | 253 s |
| Indexing, processor time | 113 s | 166 s |
| Index of words | 1,106 MB | 596 MB |
| All queries | 7.2 s | 8.7 s |
| Median query | 96 ms | 66 ms |
| Slowest query (`a*`, all documents) | 2.3 s | 4.0 s |

The 37 queries without a phrase gave the same number of matches. Phrases gave
the same or more, for example 2,848 instead of 2,789 for `"neural network"`:
FTS5 also finds the words when a line break and an indent are between them.

`near` took 32 to 60 ms: `neural near network` has 2,859 matches.

## 1. Document lookups

A search has to find the document of every hit. Each lookup was two SQLite
queries, and each of those took and dropped the file locks: 1.5 million
system calls for one query of two words. The source file was also opened
again for every step of the binary search in the index.

- `MdtSqlite` keeps the rows it has read. After about one lookup for
  every 25 documents it reads the start and end of every document once and
  searches that table in memory.
- `MDT::ExpectLookups(n)` tells it that `n` lookups are coming, so a large
  search reads the table at once. Call it only when the lookups are likely
  to follow: reading the table takes about 50 ms for 198,175 documents.
- `MDT::GetSpan()` gives the search loop the few numbers it needs, without
  building an `MDTREC` and its strings for every hit.
- `INDEX` keeps the last source file open.

Any write to the document table drops what is held in memory.

## 2. Result sets

- The small functions of `IRESULT` are inline.
- `IRSET` sorts with `std::sort` and `std::stable_sort`, not `qsort()` with
  a callback.
- A term's hits are merged into the result set in place, and the set is
  given its full size once, with `Reserve()`, instead of growing in steps.

## 3. Field tables

To search in a field, each hit is checked against the field's table of
start and end positions (the `.001`, `.002`, ... files). The search held
50,000 entries of the table in memory, as a window that was meant to slide
along with the hits. The window's position was passed by value, so it was
forgotten after every slide, and the next hits were again looked for in the
wrong place. The 800 KB window was read again every 12 hits.

The results were still right: hits come in increasing order, so a wrong
entry was always past the hit, and that sent the search back to the start
of the window, where the right entries were. It was only slow.

- The position is now passed by reference.
- A table of up to 4,000,000 entries (64 MB) is read in whole.
- If there is less than one hit for every 4,000 entries, the entries are
  read straight from the file.

The three limits are `FIELDCACHEWHOLE`, `FIELDCACHEWINDOW` and
`FIELDCACHERATIO` in `src/index.hxx`. Few test databases are large enough to
use the window. To test it, build with small limits, for example 100, 64
and 1000000000, and compare the results with those of a normal build. This
was done for the change, with the 42 queries on a 10,000-patent index and
with field searches on tables of up to 120,000 entries.

A search on a field that does not exist also leaked the list of hits. It is
now freed.

## 4. Results

The time of a search for a common word went into its list of results.

- `INDEX` sorts the positions it finds by 11 bits at a time (`SortGps()`),
  leaving out the bits that are the same in all of them.
- Hits in the same document that follow each other are counted in one entry
  as they are found (`IRSET::AddHit()`). There used to be one entry for each
  hit, to be sorted and merged later.
- The rows of the document table that are held in memory take 40 bytes
  instead of 56, and a lookup first tries the row of the last one and the
  next.
- `RSET` doubles its size when it is full. It used to grow by 100 entries
  and copy the whole list each time.
- An empty `STRING` owns no memory.

## 5. Phrases, and an index in several parts

- Whether a word is a stop word is looked up in a hash table, and what
  counts as a letter in a table of 256 entries (`CharTable()`).
- A phrase that begins with a stop word (`"a method for"`) reads the text in
  front of every hit. This is now one `pread()`, not a seek and a read of
  4 KB.
- A field's table is opened and read once for all parts of the index.
- The document table tells which documents are in the same file
  (`MDTSPAN::File`). A step of the binary search between two positions that
  are known to be in the open file needs no lookup at all.
- With many parts, a search expects the lookups for all of them, and so
  reads the document table at once where each part alone has too few hits
  for that.

Do not take two documents to be in the same file because they have the same
`GlobalFileStart`. After `Iutil -c` it can be the same for two files.

## 6. Pages of results

The web programs and the API looked up every document that matched, and then
showed ten. They now look up the documents of the page. The first page for
`battery` takes 200 ms instead of 640, and the one for `a*` 2 to 5 seconds
instead of two minutes or more.

## Indexing

198,175 patents, 1.6 GB, on two processors:

| Build | Options | Processor time | Elapsed |
|---|---|---|---|
| Before | `-m 400` | 281 s | 404 s |
| Now | `-m 400` | 93 to 97 s | 228 to 250 s |
| Now | default (`-m 32`) | 75 to 80 s | 121 to 249 s |

The elapsed time depends on how busy the disk is. For 10,000 patents and
`-merge` it went from 89 s to between 16 and 21 s.

- The words are sorted as numbers: by their first two characters into
  buckets, then by eight characters at a time (`SortWordIndex()`). It was
  `qsort()` with a callback that compared the text.
- The field files stay open from one record to the next, at most 64 of them.
  Each used to be opened and closed for every record.
- The parsers no longer copy a record's list of fields several times, and
  the names of the patent fields are split once, not for every record.
- A merge reads the text for a block of words at a time, in the order of the
  source file, and takes the next word from a heap (`MERGEUNIT`,
  `INDEX::MergeParts()`).

### How much memory to give it

`Iindex` loads as much text as `-m` says, in megabytes, sorts it, and writes
one part of the index. The default was 1, which cuts these patents into
about 1,700 parts, and a search has to look in every one. The default is now
32.

That gives 51 parts. The 42 queries take 5.8 s with them, and 5.4 s with the
5 parts of `-m 400`.

If a database is searched often, build it with a larger `-m`, or merge the
parts afterwards with `Iutil -optimize`. Both give the same index, to the
byte, if `-m` is larger than the data.

### What has changed in the index

The format is the same. The order of some words is not, because two old
bugs are fixed: see items 9 of `src/index.cxx` and 3 of `src/filemap.hxx` in
[BUG_CATALOG.md](BUG_CATALOG.md). An old index can still be searched, but
only a new one finds all phrases.

## Memory

A search for `battery` uses 18 MB, one for `neural network` 24 MB. The
largest, `a*`, uses 90 MB; it was 243 MB before all of this, and 193 MB after
sections 1 to 3.
