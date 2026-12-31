# Second review: document types, older web programs, command-line tools

## A. Executive Summary

**Assessment: good for daily use once the findings below are fixed. Before that, two
ordinary mistakes at the command line could destroy a database.**

This review uses the prompt of the
[review of 30 December](DEV_BRANCH_REVIEW_2026-12-30.md), for the parts that it left
out. It found 31 defects: 9 high, 13 medium, 9 low. All of them were reproduced, except
two that are marked "found by reading". **All 31 are fixed** in the same pull request
as this report. Each fix has an entry in the [bug catalog](BUG_CATALOG.md).

- **Reviewed:** commit `6b192d7`, which is `dev` at `49ae63f` with pull request #36.
  The document types in `doctype/`; in `Isearch-cgi/`, `isrch_srch`, `isrch_html`,
  `isrch_fetch`, `search_form` and `cgi-util`; in `src/`, `Iindex`, `Iutil`, `Iget`
  and `zpresent`, and the files that they need for document records (`mdt*`), merging,
  dates, metadata, synonyms and library records.
- **Not reviewed:** the index and query code in `src/`, which the first review covers
  in part; `tokengen.cxx`, `infix2rpn.cxx` and `string.cxx` as a whole; the code for
  Windows; the Rust port. In `uspat.cxx`, `pato_TextHtmlElement()` was only compared
  with `pato_HtmlElement()`. **Together, the two reviews do not cover the whole
  project.**
- **Look at next:** `src/index.cxx` and `src/tokengen.cxx`, then `string.cxx`.

The source was not changed during the review. The fixes came after it.

## B. Project Architecture

A document type decides where the documents in a file begin and end
(`ParseRecords()`), which fields they have (`ParseFields()`), and how they are shown
(`Present()`). `Iindex` calls the first two, and all programs that show results call the
third. Three things follow from that:

- `Present()` runs in the web server too. A message on stdout, an endless loop or a
  buffer that is too short concerns everybody who can search, not only the person who
  makes the index.
- Most of the old types read files with their own loop over characters or lines. The
  same mistakes are therefore in several types.
- `Iindex` and `Iutil` change databases. Since pull request #35 most changes are made on
  a copy, but `Iutil -replace` was not, and `Iindex` looked at its arguments too late.

## C. Findings by Severity

Line numbers are those of `6b192d7`. The recommendation is what was done.

### High

#### 1. `Iindex` with a typing error in a file name empties the database

- **Location:** `src/Iindex.cxx:1052`
- **Description:** files that do not exist were left out without a message. If there was
  no other, an empty database took the place of the old one, with status 0.
- **Conditions:** `Iindex -d MAIL flie.txt`
- **Why it matters:** a night run with a wrong path loses the database, and nobody
  notices.
- **Recommendation:** name missing files; change nothing if there are none at all.
- **Test:** `tests/test_tools.py`

#### 2. `Iutil -replace` can destroy both databases

- **Location:** `src/Iutil.cxx:880-925`
- **Description:** it deleted the old database first, then moved the files of the new
  one into that folder under their own names.
- **Conditions:** different names: there is no database of the old name any more. Same
  folder: the same. Different disks: the old one is deleted, the new one cannot be
  moved, and the status is 0. Databases with similar names, such as `news.old`, were
  moved too.
- **Recommendation:** copy first, then exchange, as `Iindex -update` does.
- **Test:** `tests/test_tools.py`, `tests/src/test_dbcopy.cxx`

#### 3. Some patents are shown forever

- **Location:** `doctype/uspat.cxx:1971,3068`
- **Description:** in a reissue (`REIS`) without a `COD`, the loop did not go on to the
  next group.
- **Conditions:** such a patent is shown as HTML. Each request keeps a processor busy.
- **Recommendation:** take the step to the next group out of the `if`.
- **Test:** `tests/test_tools.py`

#### 4. A long number in a patent is written past the end of a buffer

- **Location:** `doctype/uspat.cxx:1093-1120`
- **Description:** `AddCommas()` makes a number longer, and its result went into 256
  bytes without a check.
- **Conditions:** confirmed with a number of 230 digits: stack-buffer-overflow in
  AddressSanitizer. Whoever writes the file decides what is written there.
- **Recommendation:** a string of any length, and copies with a limit.
- **Test:** `tests/test_tools.py` with a sanitizer build

#### 5. The byte 0xFF ends a MEDLINE file, or `Iindex` never ends

- **Location:** `doctype/medline.cxx:191`, `src/registry.cxx:607`
- **Description:** the result of `fgetc()` was stored in a `char`. 0xFF was then the end
  of the file, and the documents after it were lost. Where `char` has no sign, as on
  Linux for ARM, the end was never found.
- **Conditions:** MEDLINE and FILMLINE; `Iutil -gils` and `meta.xml` only on ARM. ARM was
  imitated with `-funsigned-char`. All 617 integration tests passed with it, so no test
  had covered this.
- **Recommendation:** an `int`.
- **Test:** `tests/test_tools.py`

#### 6. A comment that ends with `--->` hides the fields after it

- **Location:** `doctype/sgmlnorm.cxx:654`
- **Description:** the search for the end of a comment took three bytes at a time. It
  also skipped a tag directly after `-->`.
- **Conditions:** HTML and SGMLNORM. Such comments are common, and the title is often
  after one.
- **Recommendation:** compare at each place.
- **Test:** `tests/test_tools.py`

#### 7. Library records are shown without their accented letters

- **Location:** `src/marc.cxx:448`
- **Description:** "Müller, Jürgen" was shown as "Mller, Jrgen", though a search found
  it. Records in MARC-8 were not shown in UTF-8.
- **Conditions:** each USMARC record with such letters.
- **Recommendation:** keep these bytes; show MARC-8 as UTF-8.
- **Test:** `tests/test_tools.py`

#### 8. Queries are cut after 255 characters without a message

- **Location:** `Isearch-cgi/cgi-util.cxx:117-312`
- **Description:** values from forms and URLs went into buffers of 256 bytes.
- **Conditions:** a simple search for 40 words found 19 of 40 documents. One with `or`
  was refused as wrong.
- **Why it matters:** the result looks complete.
- **Recommendation:** no such buffers. Requests have a limit of 1 MB since pull request
  #36.
- **Test:** `tests/Isearch-cgi/test_cgi-util.cxx`, `tests/test_tools.py`

#### 9. A zero byte in a mail folder moves all mails after it

- **Location:** `doctype/mailfolder.cxx:319`, `maildigest.cxx:179`, `listdigest.cxx:180`
- **Description:** the place in the file was counted with `strlen()`. All mails after
  the zero byte began and ended at the wrong place.
- **Conditions:** old mail folders often have such bytes.
- **Recommendation:** ask the file for the place.
- **Test:** `tests/test_tools.py`, `tests/src/test_common.cxx`

### Medium

#### 10. A document is shown only up to its first zero byte

- **Location:** `src/string.cxx:576`, `src/common.cxx:873,1122`, `doctype/filename.cxx:206`
- **Description:** three functions for all types stopped there, and so did FILENAME,
  which is for files such as pictures.
- **Conditions:** `Isearch`, `Iget`, the web pages and the search API. There was no
  message.
- **Recommendation:** use the length of the text.
- **Test:** `tests/test_tools.py`, `tests/src/test_common.cxx`

#### 11. Messages in the middle of the results

- **Location:** `doctype/ftp.cxx:30`, `emacsinfo.cxx:310`, `filename.cxx:141-190`
- **Description:** `Present()` printed errors on stdout.
- **Conditions:** a file of one line without its end. The JSON was not valid, and
  `isrch_api` printed the message before the HTTP headers.
- **Recommendation:** show the line; other messages go to stderr.
- **Test:** `tests/test_tools.py`

#### 12. A small XML or JSON file can need all memory

- **Location:** `doctype/xmlnorm.cxx:49`, `doctype/json.cxx:95`
- **Description:** each element has the names of all those around it.
- **Conditions:** 16,000 levels, a file of about 100 KB: 26 seconds and 699 MB for XML,
  15 seconds and 1,020 MB for JSON.
- **Recommendation:** at most 1,000 levels.
- **Test:** `tests/test_tools.py`, `tests/doctype/test_datatypes.cxx`

#### 13. The last field of a patent is not found by its name

- **Location:** `doctype/uspat.cxx:4916-5023`
- **Conditions:** each patent, for the words of its last field.
- **Recommendation:** go on until there is no field.
- **Test:** `tests/test_tools.py`

#### 14. A reference in a patent gets a date that it does not have

- **Location:** `doctype/uspat.cxx:4526`
- **Description:** the date was made of what the buffer had before: patent
  9,999,051,219 was of "May 12".
- **Recommendation:** show no date.
- **Test:** `tests/test_tools.py`

#### 15. PARA and REFERBIB take a file with CR LF for one document

- **Location:** `doctype/para.cxx:117`, `doctype/referbib.cxx:203`
- **Conditions:** text files from Windows.
- **Recommendation:** a line with only CR LF is blank.
- **Test:** `tests/test_tools.py`

#### 16. HTMLTAG misses most `<meta>` fields and spoils some titles

- **Location:** `doctype/htmltag.cxx:135,160`
- **Description:** only `NAME="` and `CONTENT="` in capital letters were found.
  The attributes of `<title lang="fr">` were a part of the title.
- **Recommendation:** read the attributes properly.
- **Test:** `tests/test_tools.py`

#### 17. Two documents can have the same key

- **Location:** `src/mdt.cxx:502`
- **Description:** a key is two numbers side by side: 1 and 118, or 11 and 18.
- **Conditions:** `Iindex -a`. It is rare: a simulation of up to 3 million documents did
  not meet one. `Iget` then shows the wrong document, and `Iutil -del` deletes it.
- **Recommendation:** go on until no document has the key.
- **Test:** `tests/src/test_mdt.cxx`

#### 18. `Iutil -newpaths` mixes up folders

- **Location:** `src/Iutil.cxx:601-645`
- **Conditions:** folders with "=" in the name, or that differ only in capital letters.
- **Recommendation:** a map in place of a list of "old=new".
- **Test:** `tests/test_tools.py`

#### 19. `zpresent -l` finds nothing if each key has its own line

- **Location:** `src/zpresent.cxx:200`
- **Description:** the ends of the lines were taken out, so all keys became one.
- **Recommendation:** read the list by lines.
- **Test:** `tests/test_tools.py`

#### 20. FILENAME overwrites files of the user

- **Location:** `doctype/filename.cxx:50`
- **Conditions:** a file `photo.jpg.fn` that is not from `Iindex`.
- **Recommendation:** leave it, and say so.
- **Test:** `tests/test_tools.py`

#### 21. `Iindex -syn` with a list that does not exist

- **Location:** `src/Iindex.cxx:1051`
- **Description:** the new database had no synonyms, without a message, and with
  status 0.
- **Recommendation:** look for the list before anything is changed.
- **Test:** `tests/test_tools.py`

#### 22. MARCDUMP: the last line is missing, and links are wrong

- **Location:** `doctype/marcdump.cxx:459,770`
- **Description:** a link had the subfields after it in its address.
- **Recommendation:** stop at the next subfield.
- **Test:** `tests/test_tools.py`

### Low

| # | Finding | Location | Test |
|---|---|---|---|
| 23 | Errors in options end with status 0 | `src/Iindex.cxx:684-742`, `src/Iutil.cxx` | `test_tools.py` |
| 24 | `Iutil` ignores options that it does not know, and `-gt NOSUCH` is accepted | `src/Iutil.cxx:239` | `test_tools.py` |
| 25 | `Iutil -gilsdocs` keeps one document of each file | `src/Iutil.cxx:823` | `test_tools.py` |
| 26 | `isrch_fetch` shows an empty page for a key that does not exist | `Isearch-cgi/isrch_fetch.cxx:124` | `test_tools.py` |
| 27 | `isrch_html` can be asked for every document at once | `Isearch-cgi/isrch_html.cxx:178` | `test_tools.py` |
| 28 | The tags of an error of `zpresent` are not tags | `src/zpresent.cxx:76` | `test_tools.py` |
| 29 | A word longer than a line loses a letter at each break in library records | `src/marc.cxx:482-597` | `test_tools.py` |
| 30 | A patent with 0 claims shows memory without a value (found by reading) | `doctype/uspat.cxx:2682,3750` | none |
| 31 | A tag of 4,096 bytes or more has no end in memory (found by reading) | `doctype/htmltag.cxx:119` | none |

## D. Cross-Cutting Concerns

- **Success without a result.** Findings 1, 2, 8, 21, 23 and 24 have one thing in common:
  something went wrong, and the program said nothing. Scripts can now rely on the
  status. **Scripts that passed wrong options without noticing will now stop.**
- **Fixed buffers.** `uspat.cxx` still has many of them. All are now written with a
  limit, but a text can be cut there.
- **Copies of code.** `pato_HtmlElement()` and `pato_TextHtmlElement()` in `uspat.cxx`
  are nearly the same, and so are `isrch_srch` and `isrch_html`. Four of the fixes had to
  be made twice.
- **Safe, as far as reviewed:** a `DATABASE` such as `../x` in the web programs is
  stripped of its path; names of databases and error messages are escaped; a wrong
  document type does not change the database.

**Suspicions that were not confirmed.** They are not counted as findings:

- `uspat.cxx` could put highlighting inside a tag, and has lists that take time with the
  square of their length.
- SOIF could lose fields if a file has several objects. *Confirmed and fixed later:
  `BUGFIX #5` in `doctype/soif.cxx`.*
- `SGMLTAG::find_end_tag()` could be slow for files with very many tags. *Not so: 40,000
  tags take 0.4 to 0.6 seconds, also without end tags or inside one another.*
- ZIP and EPUB files have a limit for each member, not for all of them together.
  *Confirmed and fixed later: `BUGFIX #1` in `doctype/zipfile.cxx`.*
- A form with more than 100 fields loses the others without a message.

## E. Testing Assessment

The tests covered ordinary files well, and damaged ones hardly at all. New is
`tests/test_tools.py`, which runs the finished programs, also as part of
`integration_tests.sh`. With the programs from before, 49 of its 57 tests fail; now
none does. There are 955 unit tests and 674 integration tests, and all pass.

The new tests also run without an error in a build with AddressSanitizer and
UndefinedBehaviorSanitizer, and in one with `-funsigned-char`. So do all integration
tests.

Not tested: real MEDLINE and USPAT files with damage, as there were none; ARM hardware.

## F. Build and Portability Assessment

The build has no warnings with `-Wall -Wextra` for the programs. The sign of `char` was the
one portability problem found (finding 5). A run of the integration tests with
`-funsigned-char` finds such errors on any computer, and takes a few minutes. The code for
Windows was not reviewed.

## G. Recommended Improvements

**Immediate**

1. Merge pull request #36 and this one.
2. Index again: MEDLINE, USPAT, HTML, HTMLTAG and mail with zero bytes, and PARA and
   REFERBIB files from Windows.
3. Look through scripts that call `Iindex` or `Iutil`: errors now end with status 1.

**Near-term**

4. Review `src/index.cxx` and `src/tokengen.cxx`.
5. Look into the suspicions in section D, the limits for ZIP files first.

**Longer-term**

6. One function in place of two in `uspat.cxx`, and one web program in place of
   `isrch_srch` and `isrch_html`.
7. One shared way to read lines and characters for the old document types.

## H. Overall Assessment

The newer document types, such as DOCX, EPUB, CSV and the XML types, are sound; the only
problem found there was the depth of XML and JSON. The older ones work for clean files, and
had trouble with unusual ones. The command-line tools were too quiet about errors.

The five most important actions, all done in this pull request:

1. `Iindex` never replaces a database with an empty one because of a typing error.
2. `Iutil -replace` copies first.
3. Patents can be shown without endless loops or damaged memory.
4. Long queries are read completely.
5. Library records and documents with zero bytes are shown completely.
