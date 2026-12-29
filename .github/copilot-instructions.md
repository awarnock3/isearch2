# Copilot instructions for Isearch2

# GitHub Copilot Instructions

Behavioral guidelines for AI-assisted coding in this repository. Based on the
principles from [Andrej Karpathy's CLAUDE.md](https://github.com/forrestchang/andrej-karpathy-skills/blob/main/CLAUDE.md).

**Tradeoff:** These guidelines bias toward caution over speed. For trivial
one-liner changes, use judgment.

---

## 1. Think Before Coding

**Don't assume. Don't hide confusion. Surface tradeoffs.**

Before implementing:

- State your assumptions explicitly. If uncertain, ask.
- If multiple interpretations exist, present them — don't pick silently.
- If a simpler approach exists, say so. Push back when warranted.
- If something is unclear, stop. Name what's confusing. Ask.

---

## 2. Simplicity First

**Minimum code that solves the problem. Nothing speculative.**

- No features beyond what was asked.
- No abstractions for single-use code.
- No "flexibility" or "configurability" that wasn't requested.
- No error handling for impossible scenarios.
- If you write 200 lines and it could be 50, rewrite it.

Ask yourself: "Would a senior engineer say this is overcomplicated?" If yes,
simplify.

---

## 3. Surgical Changes

**Touch only what you must. Clean up only your own mess.**

When editing existing code:

- Don't "improve" adjacent code, comments, or formatting.
- Don't refactor things that aren't broken.
- Match existing style, even if you'd do it differently.
- If you notice unrelated dead code, mention it — don't delete it.

When your changes create orphans:

- Remove imports/variables/functions that *your* changes made unused.
- Don't remove pre-existing dead code unless asked.

The test: every changed line should trace directly to the user's request.

---

## 4. Goal-Driven Execution

**Define success criteria. Loop until verified.**

Transform tasks into verifiable goals:

- "Add validation" → "Write tests for invalid inputs, then make them pass"
- "Fix the bug" → "Write a test that reproduces it, then make it pass"
- "Refactor X" → "Ensure tests pass before and after"

For multi-step tasks, state a brief plan:

```
1. [Step] → verify: [check]
2. [Step] → verify: [check]
3. [Step] → verify: [check]
```

Strong success criteria let you loop independently. Weak criteria ("make it
work") require constant clarification.

---

## 5. Bash / Shell Conventions

This is primarily a **macOS utility scripts** repository. The following patterns
are found throughout the codebase.

### Shebangs

The codebase uses `#!/usr/bin/env bash` for portable scripts and `#!/bin/zsh`
only for macOS-specific system scripts (e.g. those touching Keychain, LaunchD,
or Zsh-only builtins). Plain `#!/bin/sh` appears in older uninstall scripts.

### Error handling

Scripts open with `set -euo pipefail` — exit on error, treat unset variables as
errors, and propagate pipe failures. This is standard across all bash scripts in
the repo.

### Output and colors

The codebase uses ANSI escape codes for color-coded output:

```bash
GREEN='\033[0;32m'
RED='\033[1;91m'
RESET='\033[0m'
```

Timestamps are formatted as `date "+%Y-%m-%d @ %H:%M:%S"`. Log files live under
`~/bin/` (e.g. `~/bin/brew_update_logs.txt`).

### Visual separators

80-character dash lines (`---...---`) are used as visual section boundaries in
concatenated output and in long scripts. The pattern is:

```bash
printf '%0.s-' {1..80}; echo
```

### Argument parsing

Scripts use manual `case "$1" in` switching or `while [[ $# -gt 0 ]]` loops
rather than `getopts`. Long and short flag pairings (`-f|--force`,
`-q|--quiet`, `-n|--dry-run`) are the standard form.

### Temporary files and cleanup

Temp directories are created with `mktemp -d` and cleaned up via `trap`:

```bash
TMPDIR=$(mktemp -d)
trap 'rm -rf "$TMPDIR"' EXIT
```

### Environment variable controls

Optional debug or artifact-retention behavior is gated by env vars
(`KEEP=1`, `DEBUG_SPLIT=1`) rather than hardcoded flags, keeping the default
execution clean.

### Privileged operations

`sudo` is used only where strictly required. Scripts that need it state so at
the top in a comment and prompt the user before proceeding.

### Interactive menus

Destructive operations (e.g. wiping metadata, uninstalling software) use an
interactive menu with a confirmation step before executing. The pattern is a
`select` or `read -p` prompt.

### New bash script skeleton

When creating a new bash script, the codebase structure looks like this:

```bash
#!/usr/bin/env bash
set -euo pipefail

# ── Colors ────────────────────────────────────────────────────────────────────
GREEN='\033[0;32m'
RED='\033[1;91m'
RESET='\033[0m'

# ── Usage ─────────────────────────────────────────────────────────────────────
usage() {
    echo "Usage: $(basename "$0") [options]"
    echo ""
    echo "Options:"
    echo "  -f, --force    Overwrite existing files"
    echo "  -q, --quiet    Suppress output"
    echo "  -n, --dry-run  Show what would happen without doing it"
    echo "  -h, --help     Show this help message"
    exit 0
}

# ── Main ──────────────────────────────────────────────────────────────────────
main() {
    # parse args
    while [[ $# -gt 0 ]]; do
        case "$1" in
            -f|--force)   FORCE=1  ; shift ;;
            -q|--quiet)   QUIET=1  ; shift ;;
            -n|--dry-run) DRY_RUN=1; shift ;;
            -h|--help)    usage ;;
            *) echo -e "${RED}Unknown option: $1${RESET}"; usage ;;
        esac
    done
}

main "$@"
```

**Dos and don'ts for new bash scripts:**

- Do gate optional behavior behind env vars (`KEEP=1`) or flags, not hardcoded values.
- Do use `mktemp -d` + `trap` for any temp directory.
- Do show a confirmation prompt before any destructive action.
- Don't use `ls` to iterate files — use `find` or globs.
- Don't parse `ls` output.
- Don't use `cat file | grep` — use `grep file` directly.

---

## 6. Python Conventions

The Python scripts in this repo are small, self-contained utilities (networking
tools, a Streamlit UI). They do not use `argparse` or complex CLI frameworks.

### Argument parsing

Scripts use `sys.argv` with direct index access for simple positional arguments.
Error messages are printed to `stderr` and the script exits with code `1` on
bad input.

### I/O multiplexing

Telnet/socket scripts use `select.select()` for bidirectional non-blocking I/O
rather than threading.

### Error handling

`try/except` blocks catch specific exceptions and print colored fallback
messages. Bare `except:` clauses are not used.

### New Python script skeleton

```python
#!/usr/bin/env python3
"""One-line description of what this script does."""

import sys

GREEN = "\033[0;32m"
RED = "\033[1;91m"
RESET = "\033[0m"


def main():
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <arg>", file=sys.stderr)
        sys.exit(1)

    # ... implementation


if __name__ == "__main__":
    main()
```

**Dos and don'ts for new Python scripts:**

- Do keep scripts self-contained with no external config file dependencies.
- Do use `sys.exit(1)` on failure and `sys.exit(0)` (or implicit) on success.
- Don't add `argparse` unless the script has more than 3 flags.
- Don't import third-party packages without documenting the install step in a comment.

---


**These guidelines are working if:** diffs are minimal and traceable, rewrites
due to overcomplication are rare, and clarifying questions come before
implementation rather than after mistakes.

## Build, test, and lint commands

This repository uses GNU make/autoconf and C++ sources (`.cxx`/`.hxx`).

- First-time setup (generates `src/conf.h` and `src/Makefile.000`):
  - `./configure`
- Build core engine + CGI tools:
  - `make`
- Clean build artifacts:
  - `make clean`
- Install CLI binaries (`Iindex`, `Isearch`, `Iutil`, `Iget`, `zsearch`, `zpresent`):
  - `make install`
  - custom path: `make install INSTALL=/your/bin/path`
- Build CGI tools only (after core build):
  - `cd Isearch-cgi && make`

There's no lint target, but there are two automated Makefile targets
now (see CLAUDE.md for the full cleanup-effort context both live in):
`make tests`/`make tests-asan` (Catch2 unit tests), and `make
smoke-test` (builds `isearch`/`isearch-cgi`, indexes the sample corpus,
and verifies each document is actually findable by search).

To run the smoke test by hand instead: note the sample `.txt` files
live under `data/TEXT/`, not directly in `data/`.

```bash
./bin/Iindex -d /tmp/ISEARCH_SMOKE ./data/TEXT/*.txt && ./bin/Isearch -d /tmp/ISEARCH_SMOKE dust
```

## High-level architecture

- **Entry points (`src/`)**: CLI programs (`Iindex`, `Isearch`, `Iutil`, `Iget`, `zsearch`, `zpresent`) are thin frontends that parse flags and delegate to DB/search classes.
- **Core DB/search engine (`src/`)**:
  - `IDB` manages database files, indexing queues, metadata tables, and result presentation.
  - `INDEX` executes term/boolean/date/numeric/spatial searches.
  - `SQUERY`, `IRSET`, `RSET`, `RESULT`, `RECORD` carry parsed query state and search results.
- **Document-type plugin layer (`doctype/`)**:
  - `DOCTYPE` is the base parser/presenter contract.
  - Specific doctypes (`html`, `mailfolder`, `usmarc`, etc.) implement field parsing and rendering behavior.
  - `dtconf` reads `doctype/dtconf.inf`, then generates `src/dtreg.cxx`/`src/dtreg.hxx` and `src/Makefile` from templates so selected doctypes are compiled into the engine.
- **Virtual database aggregation**:
  - `VIDB` wraps one or more physical `IDB` databases.
  - If `<db>.vdb` exists, each line points to a constituent DB, and searches merge results across all of them.
- **Web/CGI integration (`Isearch-cgi/`)**:
  - CGI executables (`isrch_srch`, `isrch_fetch`, `isrch_html`, `search_form`) link against `bin/libIsearch.a`.

## Key conventions

- **Use generated files as build outputs**:
  - Do not hand-edit `src/dtreg.cxx`, `src/dtreg.hxx`, or generated `src/Makefile`; update `doctype/dtconf.inf` and templates (`src/Makefile.000.in`) instead.
- **Database naming model**:
  - `-d` always takes a database root (path + stem), and the engine manages multiple files via known extensions (`.mdt`, `.inx`, `.dfd`, etc.).
- **Custom core types and string API**:
  - Prefer project types (`STRING`, `STRLIST`, `INT`, `GPTYPE`, `GDT_BOOLEAN`) over std replacements in core code.
  - Case-insensitive equality often uses `CaseEquals(...)` or `operator^=` on `STRING`.
- **Doctype hooks drive indexing and presentation**:
  - `BeforeIndexing`/`ParseRecords`/`ParseWords`/`ParseFields` affect indexed content.
  - `BeforeSearching`/`AfterSearching`/`Present` affect query interpretation and output formatting.
