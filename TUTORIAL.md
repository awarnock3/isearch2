# Using Isearch

Isearch finds words and phrases in a collection of files. You index the
collection once with `Iindex`, search it as often as you like with `Isearch`,
and look after the index with `Iutil`.

This guide starts with a small example that you can type in, and then takes
each subject in turn. It describes version 2.00.

- [Installing](#installing)
- [A first database](#a-first-database)
- [Searching](#searching)
- [Fields and document types](#fields-and-document-types)
- [More about indexing](#more-about-indexing)
- [Looking after a database](#looking-after-a-database)
- [Using Isearch from a program or the web](#using-isearch-from-a-program-or-the-web)
- [When something is not found](#when-something-is-not-found)
- [Options](#options)

## Installing

You need a Unix-like system, `make`, and a C++17 compiler such as `g++`.

```bash
./configure
make
```

The programs are then in `bin/`. To install them in `/usr/local/bin`, run
`make install` as root; for another place, `make install INSTALL=/your/path`.

## A first database

Make a folder with three small files:

```bash
mkdir letters
cat > letters/one.txt <<'END'
Dear Archie,
The search engine was finished in Raleigh. The patent collection is next.
END
cat > letters/two.txt <<'END'
Dear Nassib,
The patent office sent more tapes. A search of the tapes takes a day.
END
cat > letters/three.txt <<'END'
Dear all,
Boolean search is working: read/write memory and patents pending.
END
```

Index them:

```bash
Iindex -d MAIL letters/*.txt
```

`-d` names the database. This one consists of several files in the current
folder, all beginning with `MAIL.`. A name with a path, such as
`-d /srv/isearch/MAIL`, puts them somewhere else.

Now search:

```bash
Isearch -d MAIL patent
```

```
Searching database MAIL:
Query String = patent

2 document(s) matched your query, 2 document(s) displayed.

      Score   File
   1.   100   /home/you/letters/one.txt
one.txt
   2.   100   /home/you/letters/two.txt
two.txt

Select file #:
```

Type a number to read that document, or press Return to leave.

Two things to know:

- The index does not contain the text. Isearch reads the documents
  themselves, so keep them where they were when you indexed them. If you move
  them, see [Moved files](#moved-files). If you change them, index again.
- `Iindex` replaces a database that already exists. To add to it, use
  [`-a`](#adding-documents).

If you run `Iindex` in a terminal without a database name or without files, it
asks for what is missing, and shows the command before it runs it.

## Searching

Upper and lower case make no difference anywhere in a query.

| To find documents with | Type |
|---|---|
| any of these words | `Isearch -d MAIL patent search` |
| all of these words | `Isearch -d MAIL -and patent search` |
| a phrase | `Isearch -d MAIL '"patent collection"'` |
| words that begin with | `Isearch -d MAIL 'patent*'` |
| a word in one field | `Isearch -d WEB title/library` |
| one but not the other | `Isearch -d MAIL -infix 'patent andnot tapes'` |
| two words close together | `Isearch -d MAIL -infix 'patent near search'` |

### Several words

Without options, a document matches if it has any of the words. That finds
too much rather than too little, but the best matches come first. With `-and`
a document must have all of them.

### Phrases

Put a phrase in double quotes. The shell removes double quotes, so put single
quotes around them, as in `'"patent collection"'`.

Punctuation inside a phrase counts as a space: `"read/write memory"` finds
"read write memory" as well. The number of spaces does matter, except in a
database made with [`-engine fts5`](#two-search-engines). A line break in the
place of a space counts as a space.

### Beginnings of words

A `*` at the end of a word stands for any ending: `patent*` finds "patent"
and "patents". It only works at the end. Put quotes around the word, or the
shell may replace it with file names.

### And, or, not

With `-infix` you write a query with operators and parentheses:

```bash
Isearch -d MAIL -infix '(patent and search) andnot tapes'
```

| Operator | Also | Finds documents with |
|---|---|---|
| `and` | `&&` | both |
| `or` | <code>&#124;&#124;</code> | either, or both |
| `andnot` | `and not`, `&!` | the first but not the second |

Without parentheses the query is read from left to right, whatever the
operators are. Where there is no operator, `and` is meant:
`patent (tape or disk)` is `patent and (tape or disk)`. To search for one of
the operators as a word, put it in quotes: `"near"`.

If something is missing, Isearch says what:

```
INFIX QUERY ERROR: There must be a word after "or".
```

`-rpn` takes the same query with each operator after its two operands:

```bash
Isearch -d MAIL -rpn patent search and tapes andnot
```

### Near

A database that was made with [`-engine fts5`](#two-search-engines) also has
`near`. It finds words that are close to each other, in any order:

```bash
Isearch -d MAIL -infix 'patent near search'
Isearch -d MAIL -infix 'patent near/3 search'
```

There may be 10 words between them, or as many as the number after the
slash. On each side is one word or phrase: write
`(patent near search) or (patent near tapes)`, not
`patent near (search or tapes)`. In `a near b near c` all three have to be
close together. With a field on one side, as in `title/patent near search`,
both words have to be in that field. Numbers, dates and areas cannot stand beside
`near`.

With other databases `near` gives an error message.

### Numbers, dates and areas

Some fields have numbers, dates or areas on a map in them instead of words. In
`ISO19115` these are always the same ones; see
[Geographic metadata](#geographic-metadata). For tables, JSON and some other types,
[you say which they are](#fields-with-numbers-and-dates) when you index. In these
fields you can search for a value, for less or more than that, and for what is
between two values:

| Query | What it finds |
|---|---|
| `dateStamp/2020` | any day in 2020 |
| `'dateStamp/>=2020-05'` | from May 2020 on; also `>`, `<` and `<=` |
| `extent.beginPosition/1985..1990` | from the start of 1985 to the end of 1990 |
| `timePeriod/2001-09` | times that have a day in September 2001 in them |
| `'northBoundLatitude/<0'` | numbers below zero |
| `'RECT{50 40 -10 20}'` | areas that have a place in common with this one |

Put the query in quotes, so that the shell does not take `<`, `>` and `{` for its own.

A date is a year, a month such as `2020-05` or `202005`, or a day such as
`2020-05-31`. `now` is today. One side of `..` can be left out: `..1990`.

The four numbers of `RECT` are the edges in the north, the south, the west and the
east, in degrees. South and west are negative. If the area goes across the line where
the date changes, west is the larger number: `RECT{10 -10 170 -170}`. `RECT` looks in
all fields that have areas; with a field before it, only in that one.

These go together with words:

```bash
Isearch -d GEO -infix 'keyword/salinity and RECT{50 40 -10 20} and timePeriod/>=2015'
```

If a field has several values, one of them is enough. Two conditions in a query can be
true for different values: `eastBoundLongitude/<0 and northBoundLatitude/>50` can find
a document with two areas. `RECT` always compares whole areas.

### Order and scores

The best match has a score of 100, and the others are measured against it.
A document scores higher the more often it has your words, and rare words
count for more than common ones. The length of a document is not taken into
account, except in a database made with `-engine fts5`, where a word counts
for more in a short document.

You can give a word more weight, or a negative one to push documents down the
list without losing them:

```bash
Isearch -d MAIL patent:5 search
Isearch -d MAIL patent tapes:-1
```

### Common words

Very common words, such as "the", "and" and "is", and single letters and
digits are not indexed, except in the [attributes](#xml) of XML and the codes in
[patents](#us-patents). Searches ignore them: `-and the patent` finds the same
as `patent`, and a search for "the" alone finds nothing. In a phrase they
count, as long as the phrase also has another word: `"the patent office"` finds
just that. The list is in `src/sw.hxx`. For documents that are not in English,
choose [another list](#french-german-italian-and-other-languages).

### Synonyms

Write a file with a word on the left of each line and its synonyms on the
right:

```
seek = search + find        # this is a comment
```

Name it when you index, and use `-syn` when you search:

```bash
Iindex -d MAIL -syn synonyms.txt letters/*.txt
Isearch -d MAIL -syn find
```

That search looks for "find", "search" and "seek", and so does one for "seek"
or "search". A synonym can be a phrase, such as `car = motor car`. The rest of
the query stays as it is: `-syn -infix 'find andnot letter'` leaves out the
documents with "letter". Words with a `*` are not looked up. If a word is on
more than one line, the first one counts. Accents do not matter here either: the
line `École = lycée` also helps those who type `ecole`.

### What is shown

`-p` chooses what is shown for each document:

| | |
|---|---|
| `-p B` | the brief record: the title if there is one, otherwise the file name. This is the default. |
| `-p F` | the full document |
| `-p TITLE` | that field |
| `-p TITLE,B` | several, separated by commas; a vertical bar is shown between them |

Some document types have more, such as `S` for a summary. The most are for
[patents](#us-patents).

For long lists, `-startdoc 11 -enddoc 20` shows only those places in the list.
`-q` prints the results and stops instead of asking for a number, and
`-prefix` and `-suffix` mark the words that were found in a document that you
select.

## Fields and document types

A document type tells Isearch how to find the documents in a file, and the
fields in a document. Give it with `-t` when you index:

```bash
Iindex -d WEB -t HTML pages/*.html
Isearch -d WEB title/library
Isearch -d WEB 'title/"satellite images"'
```

The field goes before a `/`, outside the quotes. To see which fields a
database has:

```bash
Iutil -d WEB -vf
```

Without `-t`, each file is one document of plain text, without fields.

| Type | For |
|---|---|
| `HTML` | web pages |
| `HTMLTAG` | web pages, with only a title field |
| `MARKDOWN` | Markdown; the first heading is the brief record |
| `XMLNORM` | [XML files](#xml); elements and attributes become fields |
| `TAXON` | [Taxonomic Literature](#taxonomic-literature) (TL-2) of the Smithsonian; every author is a document |
| `ISO19115` | [geographic metadata](#geographic-metadata) in the XML of ISO 19139 |
| `FGDC` | [geographic metadata](#geographic-metadata-of-the-fgdc) after the older standard of the FGDC |
| `SGMLNORM` | SGML and XML-like files; attributes become fields too |
| `SGMLTAG` | the same, simpler; only tags without attributes become fields |
| `TAGLIST` | the same, but only `TITLE` and `H1` to `H4` |
| `USPTO` | [US patents](#us-patents) in the weekly files of the patent office; every patent is a document |
| `USPAT` | US patents until 2001, in the Green Book format, with other fields and pages; use it with `-s PATN` |
| `BIBTEX` | [bibliographies](#bibliographies-in-bibtex) for BibTeX and biblatex; every entry is a document |
| `REFERBIB`, `MEDLINE`, `FILMLINE` | other bibliographies |
| `USMARC`, `MARCDUMP` | library records |
| `MAILFOLDER`, `MAILDIGEST`, `LISTDIGEST` | mail |
| `COLONDOC`, `IAFADOC`, `MEMODOC` | lines like `Subject: text` |
| `SOIF`, `EMACSINFO` | Harvest records (each one is a document), GNU Info files |
| `SIMPLE` | plain text; `-o lines=3` makes the brief record three lines |
| `FIRSTLINE` | plain text whose first line is a headline |
| `ONELINE` | every line is a document, as in a phone list |
| `PARA` | every paragraph is a document |
| `FILENAME` | finds files by their name, not by what is in them |
| `FTP` | the first line describes the rest of the file |
| `CSV` | [tables](#tables-and-json) from spreadsheets and databases; every row is a document |
| `JSON`, `JSONL` | [data in JSON](#tables-and-json), or with JSON on every line |
| `EPUB` | [books](#books-and-word-documents); every chapter is a document |
| `DOCX` | [Word documents](#books-and-word-documents) |
| `ODT` | [documents of LibreOffice](#books-and-word-documents) and other OpenDocument files |

The files `doctype/*.doc` say more about some of them.

### XML

`XMLNORM` indexes each well-formed XML file as one document. For example:

```bash
Iindex -d CATALOG -t XMLNORM catalogue/*.xml
Isearch -d CATALOG title/lighthouse
Isearch -d CATALOG 'catalog.book.title@lang/en'
```

Elements have both a short field name such as `TITLE` and a path such as
`CATALOG.BOOK.TITLE`. Attributes use the element's name and `@`, for example
`TITLE@LANG` or `CATALOG.BOOK.TITLE@LANG`. An element also has the text of those
in it.

`-p B` shows the title, `-p S` the texts and attributes with their names, `-p title`
one field, and `-p F` the whole file.

The files are searched where they are, and nothing is copied. Keep them there, and
index them again after changing them. This also means:

- A tag divides words: `H<sub>2</sub>O` is found as three.
- Letters written as codes, such as `M&#252;ller`, are only found with
  `-engine fts5`. Names for texts that the file itself defines in its `DOCTYPE`
  are not read by either engine.
- Files in UTF-16 are not indexed. Convert them to UTF-8 first:
  `iconv -f UTF-16 -t UTF-8`, and change the encoding in the first line if it
  names one.

A file with an error in its XML is not indexed. `Iindex` says which line it is in,
so that it can be corrected. Other files are never opened, even if the XML asks for
them.

In attributes, every word counts, also the common ones that searches ignore
elsewhere: `part@number/3` finds `<part number="3">`. (Index databases again
that were made before December 30, 2026.)

Field names use local names, not namespace URIs, and the engine treats them
case-insensitively. Thus different namespaces or XML names differing only in
case can share a field. Names are normalized in the same way as JSON fields.
There is a limit of 999 distinct fields per database; additional fields remain
searchable without a field name.

Databases made with `XMLNORM` before December 30, 2026 kept a copy of the text in
`<database>.unpacked`. Index such files again: words are still found in these
databases, but `-p` does not show them properly.

### Taxonomic Literature

`TAXON` is for the XML files of *Taxonomic Literature*, 2nd edition (TL-2), from
the Smithsonian Institution Libraries. Each file is a volume. Every author in it
becomes a document, and so does each index at its end:

```bash
Iindex -d TL2 -t TAXON tl2-data-v1.2/*.xml
Isearch -d TL2 name/lehmann
Isearch -d TL2 -infix '@number/2 and em/veronica'
```

The fields are the elements of the schema of these files: `NAME` (with what is
said about the person), `SECTION`, `TITLE` with `NUMBER`, `FULL_TITLE`,
`SHORT_TITLE` and `NOTES`, `ENTRY` for a line of an index, and `EM` and `SM` for
words in italics and small capitals. An element also has the text of those in it.

Attributes have a `@` before their name. `@number/819` finds what is in volume
819 or on page 819, `page@number/819` only the page:

| Field | What it finds |
|---|---|
| `@NUMBER` | the number of a volume or a page |
| `VOLUME@NUMBER`, `PAGE@NUMBER` | only one of them |
| `@SUPPLEMENTAL_VOLUME` | `yes` or `no` |
| `@TYPE` | which index it is: `titles` or `names` |

`-p B` shows the name of the author, `-p S` the pieces with their names, and
`-p F` the author's XML from the original file. Words that were divided at the end of a
line, such as `Depart-` and `ment`, are found as one word, and also as two.

A file with an error in its XML is not indexed. `Iindex` says which line it is in, so
that it can be corrected. In version 1.2 of the files, that is volume 2.

The text that is searched is in `TL2.unpacked`; it is smaller than the XML files.
Keep these where they are.

For the XML files of another schema, a document type like this one needs only a
table of names, which `doctype/xsd2table.py` makes out of the schema.

### Geographic metadata

`ISO19115` is for descriptions of geographic data after ISO 19115 and 19115-2. The
standard ISO 19139 says how to write these in XML, so files called "ISO 19139" are
of this type too. Every `MD_Metadata` or `MI_Metadata` becomes a document:

```bash
Iindex -d GEO -engine fts5 -t ISO19115 iso19115/*.xml
Isearch -d GEO 'citation.title/"sea surface temperature"'
Isearch -d GEO -infix 'keyword/salinity and contact.organisationName/noaa'
```

The elements are the fields, such as `abstract`, `keyword` and `dateStamp`. An
element that only says what sort of value follows is none, such as
`gco:CharacterString` or `gmd:CI_RoleCode`.

One name can be in many places. `title` is the title of the data, but also that
of each list of keywords. So each element with a value has a second name, with
the element before it that begins with a small letter:

| Field | What it finds |
|---|---|
| `citation.title` | the title of the data |
| `thesaurusName.title` | the title of a list of keywords |
| `contact.individualName` | who answers for the description |
| `citedResponsibleParty.individualName` | who made the data |
| `extent.beginPosition`, `extent.endPosition` | the time |
| `geographicElement.westBoundLongitude` | an edge of the area |

`-p S` shows a record with these names. It is the easiest way to find the right one;
`Iutil -d GEO -vf` lists them all.

Attributes have a `@` before their name: `@uom/m`, or `distance@uom/m`. Only
`codeList` is left out, the address where a code is explained.

The files are searched as they are, without a copy. If a file changes, index it
again. Only `-engine fts5` reads the codes in the text: letters such as `&#233;`,
and phrases with a code in them, such as "Earth's surface" when it is written
`Earth&#39;s surface`. The other engine finds the words around the code.

Dates, numbers and areas are found by their value, not as words. See
[Numbers, dates and areas](#numbers-dates-and-areas):

| Field | What it has |
|---|---|
| `dateStamp`, `extent.beginPosition` and others with a date | dates |
| `timePeriod` | the time from its `beginPosition` to its `endPosition`. If the end is not known, it goes on |
| `northBoundLatitude`, `distance`, `minimumValue` and others with a number | numbers |
| `EX_GeographicBoundingBox` | areas |

```bash
Isearch -d GEO 'RECT{50 40 -10 20}'
Isearch -d GEO -infix 'timePeriod/1985..1990 and title/temperature'
```

If the text in such a field is no number or date, `Iindex` says so, and it is only
found as words, without the name of the field.

A file with an error in its XML is not indexed. `Iindex` says which line it is in.

ISO 19115-3 is another, newer form of XML. Its files are read, but some of their
elements are not in the table, and Iindex says which.

### Geographic metadata of the FGDC

`FGDC` is for descriptions after the older American standard, FGDC-STD-001-1998.
Every `metadata` element becomes a document, and the elements in it are the
fields, under their short names:

```bash
Iindex -d MAPS -t FGDC maps/*.xml
Isearch -d MAPS 'title/"sea ice"'
Isearch -d MAPS -infix 'origin/usgs and bounding/RECT{50 40 -80 -70}'
Isearch -d MAPS 'westbc/<-85'
```

`bounding` is the area. Its edges `northbc`, `southbc`, `westbc` and `eastbc`, and
others such as `srcscale`, are numbers. Dates such as `pubdate` are words here:
`pubdate/1999*` finds the year.

`-p S` shows a record with these names, and `-p F` its XML.

The files are searched as they are, without a copy. If one of them has changed or
is gone, every search in the database stops with a message, until the database is
brought up to date with [`-update`](#keeping-a-database-up-to-date). If a run of
`Iindex -a` or `-inplace` was interrupted, make the database again.

### US patents

`USPTO` is for the weekly files of the US Patent and Trademark Office, with some
thousands of patents in each. It reads *Patent Grant Full Text* in all three formats:
XML since 2005 (`ipg260428.xml`), the older XML of 2002 to 2004 (`pg020101.xml`), and
the Green Book text until 2001 (`pftaps19990126_wk04.txt`). It also reads *Patent
Application Full Text* since 2005. Unpack the ZIP files first. All of them can go
into the same database:

```bash
Iindex -d PATENTS -engine fts5 -t USPTO pftaps*.txt pg*.xml ipg*.xml
Isearch -d PATENTS 'TTL/"heat exchanger"'
Isearch -d PATENTS -infix 'CLMS/battery and CPC/h01m and APD/>=20240101'
```

Use `-engine fts5` for them. The text has tags and codes in the middle of words, and
only this engine joins them again: `h2o` finds H<sub>2</sub>O, `co2` finds what was
written `CO.sub.2`, and `α` what was `.alpha.`. The numbers and classes below are
also only for it: the original engine finds them as they are in the file, such as
`PN/059000064`. A week in 2026, with 6,460
patents in 737 MB, takes about a minute and a half and 170 MB of memory. The index
has 162 MB. The files are searched where they are, without a copy, so keep them.

The fields have the names that the office used in its own searches:

| Field | What it finds |
|---|---|
| `PN`, `KD` | the number of the patent without zeros before it, `PN/7640626` or `PN/D452720`, and its kind, such as `B2` |
| `ISD`, `APD` | the [dates](#numbers-dates-and-areas) when it was granted and filed: `ISD/2026`, `APD/20190101..20190630` |
| `APN` | the number of the application |
| `TTL`, `ABST`, `CLMS`, `SPEC` | the title, the abstract, the claims, the description |
| `CPC`, `ICL` | the classes: `CPC/c08j`, `CPC/"C08J 7/12"`; `ICL` has the international ones |
| `CCL`, `LOC` | the US classes until 2015, `CCL/"508/521"`, and those of designs |
| `IN`, `IC`, `IS`, `ICN` | an inventor and their city, state and country: `IN/"Linden Ada"`, `IC/portland` |
| `AN`, `AC`, `AS`, `ACN` | the assignee, who owns the patent, and where they are |
| `AANM`, `AACI`, `AAST`, `AACO` | the applicant, and where they are |
| `LREP`, `EXP`, `EXA` | the attorney and the examiners |
| `REF`, `OREF` | the numbers of cited patents, and other cited documents |

The last name is before the first name, but in the files of 2002 to 2004 it is after
it. Until 2004, inventors in the United States have only a state, not a country. In
the fields with numbers, classes, states and countries, every word counts, also
those that searches [ignore](#common-words) elsewhere: `IS/or` finds Oregon and
`ICN/us` the United States.

`-p` chooses what is shown:

| | |
|---|---|
| `-p B` | the number and the title |
| `-p F` | the patent as a page to read, with its claims, tables and formulas |
| `-p FRO` | the front page: the title, people, dates, classes and abstract |
| `-p CLM` | the claims |
| `-p DES` | the description |
| `-p CIT` | the cited documents |
| `-p AB` | the abstract |
| `-p COMPACT` | the front page without the abstract |
| `-p S` | the fields with their names |
| `-p SOURCE` | the text as it is in the file |
| `-p CLASSIC` | the page of the document type `USPAT`, for patents until 2001; for the others the same as `F` |

With `-f HTML`, the page is a web page. The names of fields work too, such as
`-p TTL` or `-p PN,AN`, with a bar between them. In the API, `element_set=FRO,CLM`
shows the front page and then the claims, on one page. The pictures are in other files of the
office, and only their places are marked.

`USPAT` is the older type, only for the Green Book text. What it can show has the same
names in `USPTO`, so programs that ask for them go on working.

If there is an error in the XML of a patent, only that patent is not indexed, and
`Iindex` says where it is. Lists of genes, which are in the same files, are left out.
If you add the file of a new week, use `Iindex -a`.

### Tables and JSON

In a table, every row is a document and every column a field. The first row
has the names of the fields:

```bash
Iindex -d LAKES -engine fts5 -t CSV data/CSV/lakes.csv
Isearch -d LAKES shared_with/germany
```

Use the names in any case, with `_` for a space or a sign in them. `-p S` shows
the whole row with its names, and `-p AREA,DEPTH` only those columns:

```
$ Isearch -d LAKES -q -p S rhine
...
NAME: Bodensee
OTHER_NAMES: Lac de Constance, Lake Constance
AREA: 536
DEPTH: 251
SHARED_WITH: Germany, Austria
NOTES: Called the "Swabian Sea";
the Rhine flows through it
```

The columns may be separated by commas, semicolons, tabs or `|`; `Iindex` looks
at the first row. If it is wrong, say so with `-o delimiter=semicolon`, or
`comma`, `tab`, `pipe`, or any one character. If the first row is not a row of
names, add `-o header=no`. The fields are then `COLUMN1`, `COLUMN2` and so on.

Some tables begin with a title or other lines. `Iindex` leaves them out and says
how many. If a table has no names for its columns, give them with `-o columns=`:

```bash
Iindex -d COVID -t CSV -o columns=TITLE,ID,URL,AUTHOR,YEAR,NUMBER covid.csv
```

`Iindex` cannot always tell. If it is wrong, `-o skip=3` leaves out exactly the
first three lines, and `-o skip=0` none.

With `JSON`, every part of a list is a document. If the list is inside something
else, give its name with `-o records=`, such as `books` or `response.docs`. If
you forget it, `Iindex` tells you the name of a long list:

```bash
Iindex -d BOOKS -engine fts5 -t JSON -o records=books data/JSON/books.json
Isearch -d BOOKS author.name/durrenmatt
Isearch -d BOOKS author/geneva
```

`author.name` is the name in the author, and `author` everything in it. A file
without a list is one document. The names themselves are not indexed: a search
for `author` does not find all the books.

`JSONL` is for files with JSON on every line, such as logs. A line with a mistake
in it does no harm to the others:

```bash
Iindex -d EVENTS -t JSONL data/JSON/events.jsonl
Isearch -d EVENTS -and level/error host/beta
```

Some things to know:

- Use [`-engine fts5`](#two-search-engines). Many programs write "é" in JSON as
  `\u00e9`, and the other engine cannot read that.
- The brief record is the field `TITLE`, `NAME`, `SUBJECT` or `HEADLINE`.
  Without one, it is the row, or in JSON the first text of several words.
- Numbers are words here: `year/1880` finds that year, but not the years after it,
  and single digits are not indexed. With `-o numbers=` and `-o dates=` you can
  search for [more than that](#fields-with-numbers-and-dates).
- The files have to be in UTF-8 or an older 8-bit code. In Excel, choose "CSV
  UTF-8".
- A database can have 999 different fields. `Iindex` says so if there are more.

### Fields with numbers and dates

Say which fields have numbers or dates in them, and you can search for less, for
more, and for what is [between two values](#numbers-dates-and-areas):

```bash
Iindex -d LAKES -t CSV -o numbers=AREA,DEPTH data/CSV/lakes.csv
Isearch -d LAKES 'area/>500'
Isearch -d LAKES -infix 'depth/200..300 and shared_with/germany'

Iindex -d EVENTS -t JSONL -o dates=time data/JSON/events.jsonl
Isearch -d EVENTS -infix 'time/2026-12-24 and level/error'

Iindex -d BIB -t BIBTEX -o numbers=year data/BIBTEX/lighthouses.bib
Isearch -d BIB 'year/<1990'
```

This works with `CSV`, `JSON`, `JSONL`, `BIBTEX`, `XMLNORM`, `EPUB`, `DOCX` and `ODT`.
`Iindex` does not guess: a column of digits can just as well be telephone numbers.

Numbers can have a sign, a currency such as `$`, `€` or `CHF`, or a `%`, and a comma,
a blank or an apostrophe between thousands: `$1,234.50` or `1'234`. For numbers such
as `1.234,50`, add `-o decimal=comma`. Units such as `km` are not understood.

Dates can be written like this:

| In the file | |
|---|---|
| `2025-12-22`, `2025/12/22`, `20251222` | also with a time after it, which is left out |
| `22.12.2025` | the day is first |
| `22 Dec 2025`, `December 22, 2025`, `22 décembre 2025` | in English, French, German or Italian |
| `2025-12`, `December 2025`, `2025` | a month or a year |
| `03/04/2025`, `03-04-2025` | only with `-o dateorder=dmy` if the day is first, or `mdy` if the month is |

Some things to know:

- `Iindex` says how many values are no numbers or dates, and shows one. These are
  still found as words, but not with the name of the field.
- You cannot search for words in such a field: `time/christmas` is an error.
- The options belong to the database. You do not need them again with `-a`.
- A field that is in the database already stays as it is. To change that, make the
  database again.

### Bibliographies in BibTeX

Every entry is a document, and every value in it a field:

```bash
Iindex -d BIB -t BIBTEX data/BIBTEX/lighthouses.bib
Isearch -d BIB title/storm
Isearch -d BIB -and author/sample year/1987
```

`ENTRYTYPE` is the kind of entry, such as `article`, and `CITEKEY` its name.
`-p F` shows the entry as it is in the file, ready to copy.

Some things to know:

- An entry without an end, for lack of a `}`, stops at the next entry. `Iindex`
  says so.
- Use [`-engine fts5`](#two-search-engines) if the file has accents written the
  TeX way. `godel` and `Gödel` then find `Gödel`, `G{\"o}del` and `Godel`, and
  `association` finds `{A}ssociation`. The other engine reads the file as it is.
  There, `G{\"o}del` is the words "g", "o" and "del". `Iindex` tells you if a
  file has such letters.
- An abbreviation from `@string` is found by its own name: `journal/jl`, not
  `journal/lighthouses`. The same goes for months: `month/jul`.

### Books and Word documents

In a book, every chapter is a document:

```bash
Iindex -d LIBRARY -engine fts5 -t EPUB data/EPUB/lighthouse.epub
Isearch -d LIBRARY mackerel
Isearch -d LIBRARY -and author/example chapter/storm
```

The brief record is the title of the book and that of the chapter:

```
   1.   100   /home/you/isearch2/data/EPUB/lighthouse.epub
The Keepers of the Light: The Storm
```

The chapters come from the table of contents of the book. With `-o records=book`
the whole book is one document. Use that to find books in which two words are
far apart.

A Word document is always one document:

```bash
Iindex -d REPORTS -engine fts5 -t DOCX data/DOCX/harbour-report.docx
Isearch -d REPORTS heading/money
```

So is one of LibreOffice, or of another program that writes OpenDocument files. Use
`-t ODT` for these. That is meant for texts (`.odt`), but it also reads tables (`.ods`)
and slides (`.odp`):

```bash
Iindex -d LETTERS -engine fts5 -t ODT data/ODT/harbour-report.odt
```

| Field | What is in it |
|---|---|
| `TITLE`, `AUTHOR`, `SUBJECT`, `DATE`, `LANGUAGE`, `DESCRIPTION` | what the book or the document says about itself; not all of them have everything |
| `CHAPTER`, `PUBLISHER`, `IDENTIFIER`, `CONTRIBUTOR` | only in books; the identifier is often the ISBN |
| `KEYWORDS`, `CATEGORY` | not in books; the category only in Word documents |
| `HEADING` | each heading |
| `TEXT` | all of the text, without the fields above |

The description, the identifier and the contributors of a book belong to its
first chapter only.

Some things to know:

- `-p F` shows the text without its formatting. Headings begin with `#`.
- `Iindex` says which files it cannot read, and why. Some sites send a short
  message in place of a file when you have downloaded too many. That is then a
  `.docx` with only a text in it.
- The text is unpacked to a folder with the name of the database and
  `.unpacked`, next to its other files. Move or copy that folder with them.
  `Iutil -erase` deletes it, and `Iutil -c` deletes the text of documents that
  you removed. The folder has a copy of the text, so take care who can read it.
- If the file has changed since, or is gone, `Isearch` still finds its old text
  and says so. Then [replace it](#removing-documents).
- In Word and OpenDocument files, foot and end notes are at the end of the text. Page
  headers, comments and deleted text are left out.
- A book that is locked (DRM), a document with a password and the old `.doc`
  files of Word cannot be read. `Iindex` names each file that it leaves out,
  and why.
- To put several types in one database, index one of them, and then add the others
  with `-a`.

## More about indexing

### Several documents in one file

`-s` gives the text that begins each new document:

```bash
Iindex -d ARTICLES -s '###' articles.txt
```

The separator is the beginning of the document that follows it.

### Many files

`-r` indexes everything in a folder and the folders in it. It takes folders,
not patterns:

```bash
Iindex -d DOCS -r ~/doc
```

`-f` reads the names of the files from a file, or from another program if you
give `-` as the name. This is the way to index only some of the files in a
tree:

```bash
find ~/web -name '*.html' | Iindex -d WEB -t HTML -f -
```

### Adding documents

`-a` adds to a database instead of replacing it:

```bash
Iindex -d MAIL -a letters/four.txt
```

Each time you do this, the index gets another part, and a search has to look
in all of them. After many additions, join them:

```bash
Iutil -d MAIL -optimize
```

`Iindex -merge` does the same at the end of indexing.

### Keeping a database up to date

`-update` compares the files with the database. It indexes the files that are
new or have changed, and removes the documents of files that are gone:

```bash
Iindex -d WEB -t HTML -update -r ~/web
```

Use the same command each time, with the same options such as `-t` and `-s`.
Without a database, the first run makes one. If nothing has changed, a run takes
less than a second for tens of thousands of files.

- A file has changed if its size or the time of its last change is another one.
- Files of the database that you do not name stay in it, as long as they exist.
- A file with an error in it is tried again when it has changed. A document that
  you removed with `Iutil` also stays away until then.
- A database with `FGDC` files cannot be searched from the moment one of them
  changes until the next run. Run `Iindex` right after changing such files.
- If all files of the database are missing, as when a disk is not there, `Iindex`
  changes nothing and says so.
- A database from before January 2027 does not know the sizes and times of its
  files yet, so the first run indexes the files you name again.

To do this every hour, put a line like this in your crontab:

```
0 * * * * Iindex -d /srv/isearch/WEB -t HTML -update -merge -r /srv/web
```

Only one program at a time can change a database. If the last run has not ended,
or if someone is using `Iutil` on the database, `Iindex` says so and changes
nothing. While a database is being changed, there is a file `WEB.lck` next to
it. If a program was killed and the file is still there, you can ignore it. On
Windows there is no such lock.

### Searching while `Iindex` works

You can search during `Iindex -update`, and also while `Iindex` makes a whole
database again. `Iindex` works on a copy, in the folder `WEB.updating` next to
the database, and searches find the old state until the copy is ready. Then the
new files take the place of the old ones. That takes a few milliseconds, and
searches wait for it. `Iutil -c` and `Iutil -optimize` do the same.

- If `Iindex` ends with an error or is killed, the old database is still there.
  The next run deletes what is left of the copy.
- During the run, the disk needs space for the old and the new database. If there
  is not enough for the copy, `-update` says so and changes the database itself.
  Searches can then fail until it has ended. To do that always, use `-inplace`.
- `Iindex -a` changes the database itself, because a copy of a large database for
  one more document would take too long. Use `-update` if people search meanwhile.
- With the original engine, a search reads the documents themselves. If a program
  is writing one of them at that moment, the search can miss documents. To avoid
  that, write the new text to another file and then rename it.
- A database with [`FGDC` files](#geographic-metadata-of-the-fgdc) that have
  changed cannot be searched until the run has ended.

The empty file `WEB.use` lets searches and `Iindex` wait for each other. Leave it
where it is. On Windows there is no copy.

### Memory and speed

`-m` says how many megabytes of text to load at a time. The default is 32.
Every load makes a part of the index, so with a large collection a larger
value gives fewer parts and faster searches:

```bash
Iindex -d BIG -m 400 -r /data/texts
```

`Iindex` uses several times this amount of memory. The largest value is 2047,
and no document can be larger than 2 GB. If a document does not fit in the
amount you gave, `Iindex` raises it and says so. See
[docs/SEARCH-PERFORMANCE.md](docs/SEARCH-PERFORMANCE.md) for measurements.

### Two search engines

Isearch can keep its index of words in two ways. You choose when you make the
database, and after that everything in this guide works the same with both:

```bash
Iindex -d MAIL -engine fts5 letters/*.txt
```

| | `isearch` (the default) | `fts5` |
|---|---|---|
| The index is kept in | `MAIL.inx`, Isearch's own format | `MAIL.fts`, an SQLite FTS5 table |
| `near` | no | yes |
| Accents written as codes, such as `&ouml;` in web pages, `{\"o}` in BibTeX or `\u00f6` in JSON | not understood | read as the letter |
| `-stem`: other forms of a word | no | [yes](#french-german-italian-and-other-languages) |
| Phrases | the number of spaces matters | any number of spaces or punctuation marks between the words |
| `the*` | finds "theory" but not "the" | finds both |
| Order of the results | by how often the words are in the document | the same, but also by the length of the document (BM25) |

They find the same documents otherwise. For 198,175 patents (1.7 GB of text)
the index is 596 MB with `fts5` and 1,106 MB with `isearch`. Indexing took 253
seconds instead of 193. Most searches are about as fast or a little faster;
one that matches every document takes longer.

`Iutil -d MAIL -vi` shows which one a database has. To change it, index the
documents again. Databases with different engines can be searched
[together](#several-databases-as-one), but their scores cannot be compared.

### French, German, Italian and other languages

Say which language the documents are in:

```bash
Iindex -d LOIS -language fr lois/*.txt
```

**Accents.** You can type them or leave them out, in small letters or capitals:
`ete`, `été` and `ÉTÉ` find the same documents. The letters œ, æ and ß are found
as `oe`, `ae` and `ss`, so `coeur` finds "cœur" and `strasse` finds "Straße".
Letters with a stroke are found without it: `lodz` finds "Łódź", and `soren` finds
"Søren". The Icelandic ð and þ are `d` and `th`.
Only `ue` does not stand for ü: to find "München", type `munchen`, not
`muenchen`.

If accents matter, add `-diacritics` when you index. Then `cafe` and `café` are
different words, and so are "Strasse" and "Straße":

```bash
Iindex -d LOIS -diacritics -language fr lois/*.txt
```

Some files write accents as codes: web pages and SGML (`caf&eacute;`), BibTeX files,
JSON files, and library records (`USMARC`) that are not in UTF-8. Only [`-engine fts5`](#two-search-engines)
reads those. With the other engine, `Iindex` warns you when it meets one.

**Common words.** Searches normally ignore the most common English words, and
"or" and "but" are among them. A French user may well be looking for gold or for
a goal. `-language` chooses the list of the language instead. The languages are
`de` (German), `en` (English, the default), `fr` (French), `it` (Italian) and
`rm` (Romansh). For documents in several languages, give all of them:
`-language de,fr,it,rm`. The lists are in `src/language.hxx`.

A common word is ignored without its accent, too: `meme` like `même`. The
reverse does not hold. `sûr` is looked for, although `sur` is not. With `fts5`
it also finds the documents that only have "sur".

In an `-infix` query, `and`, `or`, `andnot` and `near` are operators in every
language. Put them in double quotes to search for the word: `lingot and "or"`.

**Apostrophes.** `hôtel` finds "l'hôtel", and `arte` finds "dell'arte", with
either kind of apostrophe.

**Endings.** Normally `loi` does not find "lois", and `loi*` finds both but also
"loin". Add `-engine fts5 -stem` when you index, and a word also finds its other
forms:

```bash
Iindex -d LOIS -engine fts5 -stem -language fr lois/*.txt
```

| Language | Type | It also finds |
|---|---|---|
| French | `loi` | lois |
| French | `petite` | petit, petits, petites |
| German | `Gesetz` | Gesetze, Gesetzes, Gesetzen |
| Italian | `legge` | leggi |
| English | `act` | acts, acted, acting |

Put a word in quotes to find it only as written: `"loi"`. `loi*` works as
before. `-stem` can be used with several languages, as in `-language de,fr`,
but there are no rules for Romansh. With `-language de`, `muenchen` also finds
"München".

The rules look only at the letters of a word, not at its meaning. They miss some
forms, such as "went" for `go`, and sometimes join words that have little to do
with each other: `musée` also finds "muse".

With `-stem` the index of words is about a quarter larger, and indexing takes
about half as long again. Searches take about the same time.

Documents can be in UTF-8 or in the older ISO 8859-1 and Windows-1252. `Iindex`
recognizes which. With `-diacritics`, use `-engine fts5`: the default engine then
compares the bytes in the file, so it does not see that "É" and "é" are the same
letter, nor that two files write "é" differently.

Databases made before December 2026 with the default engine do not ignore
accents. They work as before. Index the documents again to change that.

`-diacritics`, `-stem` and `-language` are chosen when the database is made. To
change them, index the documents again. `Iutil -vi` shows them.

## Looking after a database

```bash
Iutil -d MAIL -vi    # how many documents there are
Iutil -d MAIL -v     # list them
Iutil -d MAIL -vf    # list the fields
```

### Removing documents

The list from `-v` has the key of each document in square brackets:

```
(none): [10] (0 - 86) /home/you/letters/one.txt
```

`-del` takes one or more keys. The documents are no longer found, but can be
brought back with `-undel`. `-c` removes them for good:

```bash
Iutil -d MAIL -del 10
Iutil -d MAIL -undel 10
Iutil -d MAIL -c
```

Do not delete the file itself before you have run `-c`.

You need not do this for files that have changed or that you have deleted:
[`Iindex -update`](#keeping-a-database-up-to-date) finds them.

### Moved files

If the files are in another folder now, `Iutil -d MAIL -newpaths` shows each
folder and lets you type the new one. It leaves out [books and Word
documents](#books-and-word-documents): the database has their text, so they can
still be searched, but results show the old folder until you index them again.

### Several databases as one

Put their names in a file that ends in `.vdb`, one on each line, such as
`ALL.vdb`:

```
MAIL
/srv/isearch/ARTICLES
```

Then search them together with `Isearch -d ALL`.

From the second database on, the key of a result has the number of the database in
front, counted from 0: `1:249` is document `249` of `ARTICLES`. Use it like that with
`Iget -d ALL -id 1:249`. If one of the databases is missing, the search says so and
gives no results.

### Erasing a database

`Iutil -d MAIL -erase` deletes the index, not your documents.

### Databases from older versions

A database made before version 2.00 with 32-bit positions cannot be opened:
index the collection again. Do that too if a database made before December
2026 has more than one file in it, was merged, or was cleaned up with
`Iutil -c`. It still opens, but misses some phrases. In databases made before
January 2027 with the engine `isearch`, words next to a dash or a curly quote
(“ or ’) are not found either.

The list of documents is kept in an SQLite file, `.mdb`. Older databases with
`.mdt`, `.mdk` and `.mdg` files work as they are, and `Iutil -convert-mdt
sqlite` converts them.

## Using Isearch from a program or the web

`-t` prints one line for each match, with the score, file, key and brief
record, and no other text:

```
100 | /home/you/letters/one.txt | 10 | one.txt |
```

`-json` prints the same as JSON, with the total number of matches and the
place of each document in its file. `-byterange` adds those places to the
other formats. `Iget -d MAIL -id 10 -p F` fetches one document by its key.

For web pages and an HTTP API, see:

- [Isearch-cgi/README.md](Isearch-cgi/README.md): search forms
- [Isearch-cgi/README-API.md](Isearch-cgi/README-API.md): installing the API
- [API-User-Guide.md](API-User-Guide.md): using it

An AI agent, such as Claude, can also search your databases and read the
documents for you. [mcp-search-server/README.md](mcp-search-server/README.md)
tells how to set that up.

## When something is not found

- Is it a [common word](#common-words)?
- Is the word longer in the text? `patent` does not find "patents";
  `patent*` does.
- Did the shell change the query? Put single quotes around anything with
  `*`, `"`, `(` or `&`.
- Has the document changed or moved since it was indexed?
- "The query has only very common words": they are not in the index. Add a word
  that says more.
- "Field X not present in this index": see the names with `Iutil -vf`, and
  check that you indexed with the right `-t`.
- "Database X does not exist": `-d` needs the same path as when you indexed,
  without `.dbi` or another ending.
- "The database is damaged": one of its files is missing or not whole. If the
  database is a copy, copy all its files again. Otherwise index the documents again.

After an error, the exit status of `Isearch`, `Iindex` and `Iutil` is 1. If only no
document matches, that of `Isearch` is 0. `Iindex` names files that do not exist and
indexes the others. If there is none at all, it changes nothing, and the status is 1.

## Options

Run `Isearch` or `Iutil` without options, or `Iindex -h`, for the full list.
The ones used most:

| `Iindex` | |
|---|---|
| `-d NAME` | name of the database |
| `-t TYPE` | document type |
| `-a` | add to the database |
| `-update` | index new and changed files, and remove those that are gone |
| `-inplace` | work [without a copy](#searching-while-iindex-works); searches fail meanwhile |
| `-r` | go into folders |
| `-f FILE` | read the file names from FILE, or `-` |
| `-s TEXT` | separator between documents |
| `-m N` | load N megabytes at a time |
| `-engine fts5` | use the search engine that has `near` |
| `-diacritics` | letters with and without accents are different |
| `-stem` | with `-engine fts5`: a word also finds its other forms, such as "act" and "acts" |
| `-language fr` | the language of the documents: `de`, `en`, `fr`, `it`, `rm`, or several, as in `de,fr` |
| `-merge` | join the parts of the index |
| `-syn FILE` | synonyms |

| `Isearch` | |
|---|---|
| `-d NAME` | name of the database |
| `-and`, `-infix`, `-rpn` | how to read the query |
| `-syn` | also look for synonyms |
| `-p SET` | what to show: `B`, `F` or fields |
| `-q`, `-t`, `-json` | print the results and stop |
| `-startdoc N`, `-enddoc N` | part of the list |

| `Iutil` | |
|---|---|
| `-vi`, `-v`, `-vf` | summary, documents, fields |
| `-del KEY`, `-undel KEY`, `-c` | remove documents |
| `-optimize` | join the parts of the index |
| `-newpaths` | the files have moved |
| `-replace NAME` | put the database of `-d` in the place of the database NAME |
| `-erase` | delete the database |

---

Isearch was written by Nassib Nassar and Jim Fullton at MCNC/CNIDR, with
later work by Archie Warnock and others; see `COPYRIGHT` and `CHANGES`. This
guide replaces the brief tutorial of August 1995.
