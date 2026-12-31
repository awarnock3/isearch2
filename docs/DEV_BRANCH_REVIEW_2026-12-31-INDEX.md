# Third review: the core of the index

## A. Executive Summary

**Assessment: searches for words were right. Searches for long phrases, for phrases in
fields, and in fields with elements inside one another were not, and mostly without a
message. All of this is fixed.**

This review uses the prompt of the
[review of 30 December](DEV_BRANCH_REVIEW_2026-12-30.md), for the part that the first
two left open. It found 12 defects: 3 high, 6 medium, 3 low. All of them were reproduced.
**All 12 are fixed** in the same pull request as this report. Each fix has an entry in
the [bug catalog](BUG_CATALOG.md).

- **Reviewed:** commit `210ded6`, which is `dev` at `49ae63f` with pull requests #36
  and #37. In `src/`, these files as a whole: `index`, `tokengen`, `multiterm`,
  `ftsindex`, `idb`, `vidb`, `irset`, `rset`, `squery`, `infix2rpn`, `string`,
  `registry`, `mdtsqlite`, `dfdt`, `fct`, `fpt`, `filemap`, `hash` and `mergeunit`.
  In `doctype/`, `Isearch-cgi/` and the programs, the places that depend on them.
- **Not reviewed:** the code for Windows; the Rust port; `soundex`, `thesaurus`, `stem`
  and `marclib` beyond what the first two reviews say; the numbers in `irset` that give
  the order of the results were read, but not compared with a reference. **Together, the
  three reviews do not cover the whole project.**
- **Look at next:** the rest of the Rust port. It was written from the C++ code and had
  findings 1, 2 and 5 too; the branch `fix/rust-phrases` corrects them.

The source was not changed during the review. The fixes came after it.

## B. Project Architecture

`Iindex` writes the documents one after the other into one long row of positions. The
original engine sorts the position of each word by the 32 bytes that begin there, and
searches with a binary search. Each field has a file with the first and last position of
each place where it is, also in order. A `.vdb` file joins several databases by asking
one after the other. The defects come from four rules that the code did not state:

- 32 bytes are enough to sort by, but not to say that a long phrase is there.
- The places of a field have to be in order, and must not overlap.
- Each place is a pair, which has to be kept or removed as a pair.
- A key says which document it is only within one database.

FTS5 does not have the first problem. That made it a good reference: most findings came
from asking both engines the same question.

## C. Findings by Severity

Line numbers are those of `210ded6`. The recommendation is what was done. The tests are in
`tests/test_tools.py`; other files are named.

### High

#### 1. Only the first 32 bytes of a phrase are compared

- **Location:** `src/index.cxx:2404,2721`, `src/multiterm.cxx:461`
- **Description:** nothing looked at the rest of a longer phrase or word.
- **Conditions:** original engine. `"word00 word01 word02 word03 word04 word05 nothere"`
  finds a document with other words at the end.
- **Why it matters:** the result looks right, and the user has to read the document to
  see that it is not. Titles are often this long.
- **Recommendation:** compare all of it with the text of each document found.
- **Test:** `phrases`

#### 2. Long phrases that begin with common words find nothing

- **Location:** `src/index.cxx:2404`
- **Description:** the phrase was cut 32 bytes after its start, but it is looked up by
  its first word that is not a common one. Too little of that word was left.
- **Conditions:** original engine. `"to be or not to be that is the question"` and
  `"the national aeronautics and space administration"` find nothing.
- **Recommendation:** count the 32 bytes from that word.
- **Test:** `phrases`

#### 3. `Iutil -c` can make a field unreadable

- **Location:** `src/idb.cxx:2038`
- **Description:** it looked up the first and last position of a place each for itself.
  The last position of an empty place is before the first one, and can be in another
  document. If one of the two documents was deleted, half of the pair was left over.
- **Conditions:** `COLONDOC` and `IAFADOC`, if the last field of a file is empty, and the
  next document is deleted.
- **Why it matters:** the original engine then says that the database is damaged. With
  both engines, every later `Iutil -c` and `Iindex -update` fails.
- **Recommendation:** read and write pairs; do not write empty places at the end of a
  file.
- **Test:** `index_files`

### Medium

#### 4. An element ends too early if one of the same name is inside

- **Location:** `doctype/sgmltag.cxx:222`, `doctype/sgmlnorm.cxx:301`,
  `doctype/html.cxx:478`, `src/index.cxx:433`
- **Description:** the first end tag was taken for the end of the outer element. The
  search in the original engine also needs places that do not overlap.
- **Conditions:** a list in a list in HTML, or sections in sections in SGML. The words
  after the inner one are not found in the field.
- **Recommendation:** match each end tag with the last open element of its name. If not
  every one has an end, as in much HTML, keep the old rule.
- **Test:** `nested_tags`, `tests/doctype/test_sgmltag.cxx`

#### 5. A phrase can go on after the end of the field

- **Location:** `src/index.cxx:2721`, `src/multiterm.cxx:461`
- **Conditions:** original engine. `name/"river bank"` finds a row of a table with
  `river` in the column `name` and `bank` in the next one.
- **Recommendation:** the end of the field is the limit, as the end of the document is.
- **Test:** `phrases`

#### 6. With a `.vdb` file, results lead to wrong documents

- **Location:** `src/Isearch.cxx:609,710`, `Isearch-cgi/api_search.cxx:360`,
  `Isearch-cgi/isrch_srch.cxx:934-965`, `src/vidb.cxx:249,470`
- **Description:** the key did not say which database a document is in, so all programs
  looked in the first one. If one database was missing, the search API gave the results
  of the others with status 200. `isrch_srch` had no links to the fields of documents
  from the others.
- **Recommendation:** put the number of the database in front of the key, as in `1:249`;
  fail if one is missing; look for the fields of a document in its own database.
- **Test:** `several_databases`

#### 7. More than 999 different fields share one file

- **Location:** `src/dfdt.cxx:302`, `src/idb.cxx:876`
- **Description:** each further field had the text of all of them. There was no message,
  though the guide promises one.
- **Conditions:** all types except those for data, such as CSV and JSON.
- **Recommendation:** one message; index the text of the others without a field.
- **Test:** `index_files`, `tests/src/test_dfdt.cxx`

#### 8. An index that cannot be written takes the place of a good one

- **Location:** `src/index.cxx:1017-1038,1210`, `src/idb.cxx:2038-2061`,
  `src/dfdt.cxx:276`, `src/registry.cxx:389`
- **Description:** the results of writing and renaming were not looked at.
- **Conditions:** confirmed with a limit for the size of a file (`ulimit -f`): status 0,
  and a database that finds nothing. With a full disk, `Iindex` did stop.
- **Recommendation:** look at them, and stop. The old database stays.
- **Test:** `index_files`, `tests/src/test_registry.cxx`

#### 9. A field that never has any text makes the database seem damaged

- **Location:** `src/idb.hxx:147`
- **Description:** the field was in the list of fields, but had no file.
- **Conditions:** `SOIF`, if a field is empty in all documents. Searches in it fail with
  the original engine, and `Iutil -c` with both.
- **Recommendation:** make the file with the field.
- **Test:** `index_files`

### Low

| # | Finding | Location | Test |
|---|---|---|---|
| 10 | A blank first line is a document with the whole file: one too many, and FTS5 finds every word twice (ONELINE) | `src/index.cxx:685` | `index_files` |
| 11 | After a file with a line break in its name, or one of more than 2,047 bytes, all others are left out, with status 0 | `src/idb.cxx:1258` | `index_files` |
| 12 | `isrch_html`, `isrch_fetch` and `search_form` cannot open a `.vdb` file | `isrch_html.cxx:592`, `isrch_fetch.cxx:115`, `search_form.cxx:175` | `several_databases` |

## D. Cross-Cutting Concerns

- **Two engines, two answers.** Findings 1, 2 and 5 are places where the engines
  disagreed. `tests/test_tools.py` now asks both.
- **What was not a problem:** files and memory are given back on all paths that were
  read; damaged parts of an index lead to an error, as the first review asked; documents
  of 6 MB are shown in at most 1.3 seconds in all types and formats.
- **An empty file** is a document without words, whose end is before its start. No program
  has trouble with it, and it is left as it is.
- **Decided by the maintainer:** for a `.vdb` database, `/api/v1/databases` listed the
  fields of the first database only, as the API guide said. A `.vdb` database should look
  like any other, so it now lists the fields of all of them. `.vdb` files were also not
  in that list at all, unless there was a `.mdb` file of the same name; now they are.
- **Not used:** `INDEX::SoundexSearch()` (`src/index.cxx:2057`) and
  `TOKENGEN::SetQuoteStripping()` have no callers. The first one would not end if it had.
- **Left as it is:** `TAGLIST` has the simple rule of finding 4. Its list of tags is
  meant for flat files.

## E. Testing Assessment

`tests/test_tools.py` has 67 new tests, 124 in all. With the programs from before, 34 of
them fail; now none does. There are 959 unit tests and 741 integration tests, and all
pass. The integration tests also run without an error in a build with AddressSanitizer
and UndefinedBehaviorSanitizer, and in one with `-funsigned-char`.

Both engines were also asked 5,110 random phrases of up to 14 words, in documents and in
fields, with accents, line breaks, common words and `*`. Their answers are the same, apart
from three differences that `TUTORIAL.md` describes: the number of spaces, `the*`, and
capital letters with an accent after `-diacritics`. With the programs from before, 228 of
the first 873 were different.

Two things made the difference in this review: the same query for both engines, and a
check of every position in the files of the fields before and after half of the documents
were deleted. The second one found findings 3 and 9 and needs only a few seconds.

Not tested: ARM hardware, Windows, databases of more than 2^32 bytes with the new code.

## F. Build and Portability Assessment

The build has no warnings. The formats of the files have not changed. New databases can be
read by older versions, and older databases by this one.

## G. Recommended Improvements

**Immediate**

1. Merge pull requests #36, #37 and this one, in this order. This one contains the other
   two.
2. Index again: HTML, SGMLTAG and SGMLNORM files with elements inside one another, and
   databases with more than 999 fields. If `Iutil -c` or a search says that a database is
   damaged, index that one again too.
3. Programs that read keys from `isrch_api` or `Isearch -json` for a `.vdb` database: a
   key can now have a number and a colon in front.

**Near-term**

4. Merge the branch `fix/rust-phrases` into `rustport`.

**Longer-term**

5. Remove `SoundexSearch()`.
6. One rule for elements inside one another in all types, also `TAGLIST`.

## H. Overall Assessment

The core is in good order for what most people do: words, words in fields, `and`, `or` and
`andnot`. The defects were at its edges, where a rule had to hold that was not written
down. They are now written down where they matter, and tested.

The five most important actions, all done in this pull request:

1. Long phrases are compared to their end.
2. Phrases that begin with common words are found.
3. `Iutil -c` keeps the files of the fields whole.
4. Results from several databases lead to the right document.
5. A database is only replaced by one that was written completely.
