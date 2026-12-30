# GPTYPE 64-bit audit (P1, step T2)

Source: `upstream/dev` at 9d3e408. `GPTYPE` is `typedef UINT4 GPTYPE;` (`src/defs.hxx:71`),
a 32-bit global byte offset. 542 lines in `src/`, `doctype/` and `Isearch-cgi/` mention it
(`src/index.cxx` 101, `multiterm.cxx` 24, `idb.cxx` 21, `index.hxx` 18, the rest spread thinly,
mostly one doctype signature per file). Counts below come from grep and are a guide, not a proof.

## A. On-disk layouts that change size when GPTYPE widens

These are written as raw structs, so a wider `GPTYPE` silently changes the file format.
Each needs an explicit on-disk width, chosen by the format version stamp.

| Structure | Where | Notes |
|---|---|---|
| `MDTREC` (4 offsets) | `mdtrec.hxx:107`, `mdt.cxx` fwrite/fread of `sizeof(MDTREC)` | 2,660 bytes today. Four 8-byte fields plus alignment make a different size. |
| `GPREC` (3 x GPTYPE) | `mdt.hxx:52`, `mdt.cxx:86,549` | whole-array fread/fwrite |
| `KEYREC` | `mdt.hxx:59`, `mdt.cxx:99,563` | holds an `Index`, widths follow GPTYPE |
| `FC` (field start/end pair) | `fc.hxx`, `idb.cxx:480,625-669` | read by `sizeof(FC)` |
| `.inx` postings | `index.cxx:918,1043-1121,1741-1925,2057,2153` | via `GpFread`/`GpFwrite` |
| `.num`, `.dfd`, geo entries | `index.cxx:271-433` | leading `GPTYPE` per entry, then `DOUBLE`s |
| merge units | `mergeunit.cxx:253-263`, `idb.cxx:296,1417` | |

`GpFread`/`GpFwrite` (`idb.cxx:196-230`) currently only byte-swap, and assume the element
size is `sizeof(GPTYPE)`. 102 call sites pass `sizeof(GPTYPE)`. They are the single place
to add legacy 32-bit to 64-bit conversion.

## B. Bugs found that exist today, independent of the widening

- `gpcomp` in `src/index.cxx:1649` and `src/multiterm.cxx:104` return `*x - *y` of two
  unsigned 32-bit values narrowed to `int`. For two offsets more than 2^31 apart the sign is
  wrong, so `qsort` misorders the posting list. These two were missed by the earlier cleanup
  (the same bug was fixed in `mdt.cxx` and `fct.cxx`). Both are used on prefix and
  multi-term searches. They are a likely contributor to the wrong counts on `prefix2`,
  `and-or` and `nested` in the large-set benchmark. This is separate from offset wrap.
- `src/index.cxx:477`: `new GPTYPE[IndexMemorySize+1]` allocates per element, so a 64-bit
  `GPTYPE` doubles indexing memory for the same `-m` value. Needs a decision on what `-m`
  means.
- `src/gdt.h:149`: `INT8`/`UINT8` are not defined for MSVC (`#ifndef _MSC_VER`). Windows
  builds need `<stdint.h>` types instead.

## C. File positions

183 `fseek`/`ftell` uses, 62 with `(long)` casts. `long` is 32-bit on Windows and 64-bit on
Linux, so Linux is mostly fine and Windows fails above 2 GiB. Most are in `index.cxx` (46),
`intlist.cxx` (15; removed on 2026-12-30), `idb.cxx` (15), `multiterm.cxx` (10), `nlist.cxx` (9; removed on 2026-12-30). Replace with one
helper (`fseeko`/`ftello` with `_FILE_OFFSET_BITS=64`, `_fseeki64` on Windows).

## D. In-memory only (change with the typedef, no format effect)

Doctype `ParseFields`/`ParseWords` signatures and local variables (about 250 mentions across
`doctype/`), `IRESULT` hit tables, `RESULT`, `RECORD` offsets. Check for narrowing casts:
only one explicit `(int|long|UINT4)` cast of a GP value was found by grep, and 8 `printf`
format strings that print offsets (`%u`/`%lu`/`%d`) need `PRIu64`.

## E. Tests

128 mentions in `tests/`. Many assert `sizeof(GPTYPE) == 4` or struct sizes; these change
on purpose and are updated in the same commit.

## Plan for the conversion

1. Add large-file I/O helper and use it everywhere (C).
2. Fix `gpcomp` x2 on its own commit, before the widening (B). Test with offsets above 2^31.
3. Add a format version stamp and per-structure on-disk readers/writers (A), keeping the
   32-bit layouts readable and writable.
4. Widen `GPTYPE` to `uint64_t` last, once every on-disk site names its width.
