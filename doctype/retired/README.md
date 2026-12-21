# Retired document types

These are no longer built or tested. They are kept so that one can be
brought back if a collection that needs it turns up.

| Doctype | Why retired |
|---|---|
| GOPHER, IRLIST, IKNOWDOC | The service or program they read for is gone |
| GILS, GILSXML | GILS metadata is no longer in use |
| ANZLIC, ANZMETA, FGDC, FGDCSITE, DIF, CIPC, CIPP, EOS_GUIDE | Superseded metadata standards |
| LITMED, SGMLGILS (`incoming/`) | Were not in the build |

FGDC is the one most likely to come back, if a current source of records
is found.

## Restoring one

1. `git mv` its `.cxx` and `.hxx` back to `doctype/`, and its test from
   `tests/doctype/retired/` to `tests/doctype/`.
2. Add it to `doctype/dtconf.inf`, and add the `.cxx` to
   `TEST_ENGINE_DOCTYPE_SRCS` in the top-level `Makefile`. Some need
   another doctype restored or present: see the comments in the source.
3. Rebuild the doctype registry: `(cd doctype && make dtconf && ./dtconf)`.

An existing database built with a retired doctype can still be searched,
but its records are presented as plain text, and nothing can be appended
to it under the old name.
