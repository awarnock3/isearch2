# Isearch2

Isearch2 is a C++ search/indexing engine and toolset for local document collections. It supports full-text and fielded search, Boolean queries, ranked results, and multiple document parsers ("doctypes"), plus optional CGI programs for web-based search.

## Current status

- Modernized to build with **ISO C++17** defaults in this repository.
- Includes a built-in **Markdown doctype** (`doctype/markdown.cxx`), enabled in `doctype/dtconf.inf`.
- Reads tables and data too: the doctypes `CSV`, `JSON` and `JSONL`. Fields can be searched for numbers and dates.
- Reads books in EPUB, Word documents, and those of LibreOffice: the doctypes `EPUB`, `DOCX` and `ODT`.
- Reads metadata records in ISO 19115 and FGDC XML, and taxonomic treatments: the doctypes `ISO19115`, `FGDC` and `TAXON`.
- Reads the weekly files of US patents since 1976 as the patent office publishes them, and shows each patent as a page: the doctype `USPTO`.
- `Iindex -update` keeps a database in step with [its files](TUTORIAL.md#keeping-a-database-up-to-date).

## Repository layout

- `src/` - core engine and CLI entry points.
- `doctype/` - pluggable document parsers and presentation logic.
- `Isearch-cgi/` - CGI frontends (`isrch_srch`, `isrch_fetch`, `isrch_html`, `search_form`).
- `mcp-search-server/` - lets AI agents search the databases (MCP).
- `data/` - sample text corpus for local smoke tests.
- `bin/` - build output binaries and static library.
- `TUTORIAL.md` - the user's guide: start here to use Isearch.
- `API-User-Guide.md`, `API-Examples.md`, `api/openapi/` - the HTTP API.
- `docs/` - for developers: [bug catalog](docs/BUG_CATALOG.md), [search performance](docs/SEARCH-PERFORMANCE.md), design notes.
- `doc/html/` - the source documentation, made by Doxygen.
- `CHANGES`, `COPYRIGHT` - history.

## Build prerequisites

- Linux/Unix-like environment
- `make`
- C/C++ toolchain with C++17 (`gcc`/`g++` or compatible)
- system math library (`libm`)
- Expat development headers and library (`libexpat1-dev` on Debian/Ubuntu,
  `expat` from Homebrew)
- shell tools used by the build system

SQLite and Snowball are bundled in `vendor/`; no system installations are
needed. `./configure` checks for their source files, Expat, `libm` and a
C++17 compiler. If Expat is not in one of the usual places, say where:

```bash
./configure CPPFLAGS=-I/opt/expat/include LDFLAGS=-L/opt/expat/lib
```

## Build and clean

```bash
./configure
make
```

Builds:
- core static library: `bin/libIsearch.a`
- CLI tools: `bin/Iindex`, `bin/Isearch`, `bin/Iutil`, `bin/Iget`, `bin/zsearch`, `bin/zpresent`
- CGI tools in `Isearch-cgi/`

Clean targets:

```bash
make clean
make realclean
```

`make realclean` also removes the generated `src/Makefile` and `src/conf.h`;
the next `make` runs `./configure` again by itself.

`make -j4` (or however many CPUs you have) builds in parallel. Changing a
header rebuilds everything that includes it. The first time you update to a
version with this feature, run `make clean` once so the old objects are
rebuilt too.

isearch-tui has its own repository. If it is checked out as `Isearch-tui/`
here, `make clean` and `make install` include it; if not, they skip it.

## Install

Default install path:

```bash
make install
```

Custom install path:

```bash
make install INSTALL=/your/bin/path
```

## Source documentation

`doc/html/index.html` is the HTML documentation of the source. After
changing code, `make docs` generates it again; this needs the Doxygen
version named in the Makefile.

## Quick start (local smoke test)

`make smoke-test` builds `isearch`/`isearch-cgi`, indexes the sample
corpus, and verifies each document is actually findable by search —
see CLAUDE.md for what it checks.

To do it by hand instead (note: the sample `.txt` files live under
`data/TEXT/`, not directly in `data/`):

```bash
./bin/Iindex -d /tmp/ISEARCH_SMOKE ./data/TEXT/*.txt
./bin/Isearch -d /tmp/ISEARCH_SMOKE dust
```

JSON result output (search metadata + hit list only):

```bash
./bin/Isearch -d /tmp/ISEARCH_SMOKE -json dust
```

## Core CLI tools

- `Iindex` - build/update indexes from source documents.
- `Isearch` - execute full-text and fielded searches.
- `Iutil` - maintenance/inspection operations on databases.
- `Iget` - record/document retrieval utility.
- `zsearch`, `zpresent` - XML-oriented search/presentation tools.

## Doctype system

Doctypes determine how documents are parsed, indexed, and presented. Enabled doctypes are configured in:

- `doctype/dtconf.inf`

[TUTORIAL.md](TUTORIAL.md#fields-and-document-types) lists them.

The doctype config generator (`doctype/dtconf`) creates build artifacts in `src/`:

- `src/dtreg.cxx`
- `src/dtreg.hxx`
- `src/Makefile`

Treat those generated files as outputs; edit `doctype/dtconf.inf` and templates instead.

## CGI tools

`Isearch-cgi/` provides CGI programs and scripts for browser-based querying. Typical flow:

1. Build core engine (`make` at repo root).
2. Build CGI binaries (`cd Isearch-cgi && make` or from top-level `make`).
3. Configure/deploy CGI scripts per your web server setup.

See [Isearch-cgi/README.md](Isearch-cgi/README.md) for the web forms and
[Isearch-cgi/README-API.md](Isearch-cgi/README-API.md) for the HTTP API.

To request JSON from `isrch_srch`, send `OUTPUT=JSON` (or `FORMAT=JSON`) in CGI parameters.
`search_form` now exposes this as a result format selector.

## AI agents (MCP)

`mcp-search-server/isearch_mcp.py` lets AI agents such as Claude search and
read your databases, through the Model Context Protocol. It needs Python 3.8
and no web server. For Claude Code:

```bash
claude mcp add isearch --scope user --env ISEARCH_DB_PATH=/srv/isearch/db -- \
    python3 /home/you/isearch2/mcp-search-server/isearch_mcp.py
```

See [mcp-search-server/README.md](mcp-search-server/README.md) for other
programs and the settings. `make mcp-test` tests it.

## Database model

Commands use a database root via `-d` (path + stem), and Isearch manages related files using that root name:

| File | Holds |
|---|---|
| `.dbi` | general information, such as the version and the document type |
| `.mdb` | the table of documents, in SQLite (`.mdt`, `.mdk` and `.mdg` in older databases) |
| `.inx`, or `.inx.1`, `.inx.2`, ... with `.num` | the index of words, in one part or several |
| `.fts` | the index of words in SQLite FTS5, in place of `.inx` and only with `Iindex -engine fts5` |
| `.dfd`, `.001`, `.002`, ... | the names of the fields, and where each field is |
| `.sta` | whether the database is ready or busy |
| `.lck` | nothing; it is there while a program changes the database |
| `.use` | nothing; searches and `Iindex` use it to wait for each other |
| `.updating` | a folder with the new files, while `Iindex` works; see [the guide](TUTORIAL.md#searching-while-iindex-works) |
| `.syn`, `.spx`, `.scx` | synonyms, if any |
| `.unpacked` | a folder with the text of EPUB, Word, LibreOffice and `TAXON` files, if there is any |

The text of all other documents stays in the original files, also that of
[XML](TUTORIAL.md#xml).

## Historical credits

Isearch was originally developed through contributions from MCNC/CNIDR, Etymon, and community contributors, with support from the National Science Foundation (NCR-9216963).
