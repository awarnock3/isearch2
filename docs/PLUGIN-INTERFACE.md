# Backend plugin interface (design note, Option B)

Status: proposal for review. No code written yet.

## Decision being implemented

Archie chose Option B: a backend plugin implements the whole `IDB`
search, present and index surface. Front ends (`Isearch`, `Iindex`,
`Iutil`, `Iget`, the CGI programs, the future agent API) talk to one
interface and do not know which engine answers.

Build order: (1) wrap the existing engine as plugin zero, (2) SQLite FTS5,
(3) Amberfish, (4) maybe Lucene.

## Where the seam goes

Front ends hold a `VIDB*` (Isearch) or `IDBC*` (Iindex). `VIDB` fans out
over several `IDB` objects and merges result sets. `IDB` owns the index
(`MainIndex`), the document table (`MainMdt`), the field table (`MainDfdt`),
the registry and the doctype registry.

The seam is `IDB`'s public methods. They fall into five groups:

| Group | Methods (today) |
|---|---|
| Open/state | constructor, `IsDbCompatible`, `GetTotalRecords`, `DebugModeOn`, `ValidateDocType` |
| Search | `Search`, `AndSearch` (take `SQUERY`, return `IRSET*`), `KeyLookup` |
| Present | `BeginRsetPresent`, `Present` (several overloads), `EndRsetPresent`, `GetFieldData` |
| Index | `Index`, `AddRecord`, `DocTypeAddRecord`, `ParseWords`, `ParseFields` |
| Maintenance | `MergeIndexFiles`, `CollapseIndexFiles`, `DeleteByKey`, `UndeleteByKey`, `CleanupDb`, `KillAll` |

## Proposed shape

```cpp
// src/backend.hxx
class Backend {                       // abstract; one per engine
public:
  virtual ~Backend();
  virtual const char* Name() const = 0;           // "isearch", "fts5", ...
  virtual Capabilities Caps() const = 0;          // see below

  // open/state
  virtual bool   IsCompatible() = 0;
  virtual size_t TotalRecords() = 0;

  // search
  virtual IRSET* Search(const SQUERY&) = 0;
  virtual IRSET* AndSearch(const SQUERY&) = 0;
  virtual bool   KeyLookup(const STRING& key, RESULT*) = 0;

  // present
  virtual bool Present(const RESULT&, const STRING& element,
                       const STRING& syntax, STRING* out) = 0;
  virtual bool GetFieldData(const RESULT&, const STRING& field, STRING* out) = 0;

  // index (may return NotSupported for read-only engines)
  virtual Status AddRecord(const RECORD&) = 0;
  virtual Status Flush() = 0;
  virtual Status Delete(const STRING& key) = 0;
  virtual Status Merge() = 0;
};
```

`Capabilities` is a bit set: `Fielded`, `Proximity`, `RightTruncation`,
`Ranking`, `Snippets`, `Update`, `StoresDocuments`. Front ends test it
instead of guessing.

`IDB` becomes `IsearchBackend : Backend` with no behaviour change. This is
step one and it must leave the full suite and the benchmark hit counts
untouched.

## Registry

Same pattern as the doctype registry: a table from name to factory, plus
the database's `DbInfo` file records which backend owns it.

```
backend=isearch      (default; today's behaviour)
backend=fts5         (path to .sqlite file)
```

`VIDB` opens each member through the registry, so a virtual database can
mix engines.

## Results must look the same across engines

`IRSET`/`RESULT` already carry key, file, record start and end and a score.
Each plugin fills those. The rules:

1. **Key and path are the identity.** Front ends never see engine row ids.
2. **Scores are not comparable across engines.** A mixed `VIDB` merges by
   engine then score unless the user picks one engine. Document it; do not
   pretend bm25 and Isearch scores sit on one scale.
3. **Query language is Isearch's.** The plugin translates `SQUERY` to its
   native form. Anything it cannot translate is an explicit error, never a
   silent approximation.

## FTS5 plugin (second)

- Contentless (`content=''`), as Archie asked: documents stay in the
  collection files and the SQLite document table.
- Ranking default `bm25()`.
- Right truncation maps to `term*`. Left truncation is not supported by
  either engine.
- Fielded search maps to FTS5 column filters when fields are declared.
- `near` maps to FTS5's own `NEAR(a b, n)`; `Caps()` has `Proximity`. The
  Isearch engine has no `near`: it never worked there, and now gives an error
  message. FTS5 counts the distance in words, 10 unless told otherwise, not in
  characters as the unused code in `IRSET::CharProx` does. The operands must
  be words or phrases, so `(a or b) near c` has to be written out, or refused.
- The SQLite in `vendor/` has FTS5 in it, but has to be compiled with
  `-DSQLITE_ENABLE_FTS5`.
- No `snippet()`/`highlight()` in contentless mode; `Caps()` says so, and
  presentation reads text from the collection file as Isearch does today.

Known difference to document, not hide: FTS5 `unicode61` folds diacritics
(`Möwen` matches `mow*`); Isearch does not. On the 967,435-patent set this
gave 77,555 against 77,552 for `transmission*`. A `remove_diacritics=0`
tokenizer option makes FTS5 match Isearch more closely and should be a
configuration choice.

## Amberfish plugin (third)

Amberfish is a command-line indexer, so the plugin would run it as a
subprocess or link its library. Spike first: confirm it can address a
collection beyond 4 GiB (it has not been tested at this scale) before
committing to the wrapper.

## Conversion

`Iconvert --from isearch --to fts5` reads documents via the source
backend and re-adds them through the destination's `AddRecord`. This is
the two-way conversion from Archie's request 4, and it needs no format
knowledge beyond the interface.

## Risks

- `IDB` is large and its overloads leak internals (`Present` takes
  engine-specific arguments). Step one will shrink the surface to what
  front ends use; some rarely used overloads may stay Isearch-only behind
  a downcast.
- `GetFieldData` has many overloads. Keep the three that front ends call.
- Tests: the backend contract needs a shared test suite run against every
  plugin, like `test_mdt_backends.cxx` does for the two document tables.

## Questions for Archie

1. Is it acceptable that mixed-engine `VIDB` results are grouped per engine
   rather than merged by score?
2. Should `Iindex` pick the backend by command-line flag (`-backend fts5`)
   or only by the database's `DbInfo`?
