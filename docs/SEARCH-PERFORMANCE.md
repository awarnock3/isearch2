# Search performance

What was slow in a search, what was changed in December 2026, and what to
keep in mind when changing this code. None of it changes the index format,
the options or the results.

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

When the files are not in memory, reading the disk takes most of the time.
Twelve of the queries took 171 s in all before and 102 s after.

Every build gave the same documents, in the same order, with the same
scores, for all 42 queries.

`-O3 -flto` instead of `-O2` gained another 2%, which is not worth a change
to the build.

## 1. Document lookups

A search has to find the document of every hit. Each lookup was two SQLite
queries, and each of those took and dropped the file locks: 1.5 million
system calls for one query of two words. The source file was also opened
again for every step of the binary search in the index.

- `MdtSqlite` keeps the rows it has read. After 3,000 lookups it reads the
  start and end of every document once and searches that table in memory.
- `MDT::ExpectLookups(n)` tells it that `n` lookups are coming, so a large
  search reads the table at once. Call it only when the lookups are certain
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

## Memory

The typical query uses 22 MB, up from 14 MB. The largest, `a*`, uses 189 MB,
down from 243 MB.
