/*@@@
File:		mdtsqlite.cxx
Description:	Class MdtSqlite - the MDT stored in one SQLite file (<stem>.mdb)
@@@*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

#include "../vendor/sqlite/sqlite3.h"
#include "mdtsqlite.hxx"

// Every column the MDTREC carries, plus gstart/gend (global start + local
// start/end) which LookupByGp() searches.
static const char* SchemaSql =
  "CREATE TABLE IF NOT EXISTS paths(id INTEGER PRIMARY KEY, path TEXT NOT NULL UNIQUE);"
  "CREATE TABLE IF NOT EXISTS docs("
  " id INTEGER PRIMARY KEY, key TEXT NOT NULL, doctype TEXT NOT NULL,"
  " path INTEGER NOT NULL, filename TEXT NOT NULL,"
  " gfs INTEGER NOT NULL, gfe INTEGER NOT NULL, lrs INTEGER NOT NULL, lre INTEGER NOT NULL,"
  " deleted INTEGER NOT NULL, gstart INTEGER NOT NULL, gend INTEGER NOT NULL);"
  "CREATE INDEX IF NOT EXISTS docs_key ON docs(key);"
  "CREATE INDEX IF NOT EXISTS docs_gp ON docs(gstart);";

static void Fail(const char* What, sqlite3* Db) {
  fprintf(stderr, "MdtSqlite: %s: %s\n", What, Db ? sqlite3_errmsg(Db) : "");
  exit(1);
}

void MdtSqlite::Exec(const char* Sql) {
  char* Err = 0;
  if (sqlite3_exec(Db, Sql, 0, 0, &Err) != SQLITE_OK) {
    fprintf(stderr, "MdtSqlite: %s (%s)\n", Err ? Err : "error", Sql);
    sqlite3_free(Err);
    exit(1);
  }
}

void MdtSqlite::Prepare(sqlite3_stmt** Stmt, const char* Sql) {
  if (sqlite3_prepare_v2(Db, Sql, -1, Stmt, 0) != SQLITE_OK) Fail(Sql, Db);
}

MdtSqlite::MdtSqlite(const STRING& DbFileStem)
  : Db(0), StmtAdd(0), StmtGet(0), StmtByKey(0), StmtByGp(0), StmtSet(0),
    StmtPathFind(0), StmtPathAdd(0), TotalEntries(0), Changed(GDT_FALSE),
    ReadOnly(GDT_FALSE), CreatedHere(false), InTransaction(false), LastPathId(0),
    AllLoaded(false), Lookups(0), StmtRowByGp(0), StmtAllRows(0) {
  STRING Fn;
  Fn = DbFileStem;
  Fn += DbExtMdtSqlite;
  {
    FILE* Probe = fopen(Fn, "rb");
    if (Probe) fclose(Probe); else CreatedHere = true;
    FilePath = (const char*)Fn;
  }
  if (sqlite3_open_v2(Fn, &Db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, 0) != SQLITE_OK) {
    sqlite3_close(Db);
    Db = 0;
    if (sqlite3_open_v2(Fn, &Db, SQLITE_OPEN_READONLY, 0) != SQLITE_OK) {
      perror(Fn);
      exit(1);
    }
    ReadOnly = GDT_TRUE;
  }
  if (ReadOnly == GDT_FALSE) {
    Exec("PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;");
    Exec(SchemaSql);
  }
  Prepare(&StmtGet,
    "SELECT d.key,d.doctype,p.path,d.filename,d.gfs,d.gfe,d.lrs,d.lre,d.deleted "
    "FROM docs d JOIN paths p ON p.id=d.path WHERE d.id=?1");
  Prepare(&StmtByKey, "SELECT id FROM docs WHERE key=?1 ORDER BY id LIMIT 1");
  Prepare(&StmtByGp, "SELECT id,gend FROM docs WHERE gstart<=?1 ORDER BY gstart DESC LIMIT 1");
  Prepare(&StmtRowByGp,
    "SELECT id,gfs,lrs,lre,deleted,gstart,gend FROM docs WHERE gstart<=?1 "
    "ORDER BY gstart DESC LIMIT 1");
  Prepare(&StmtPathFind, "SELECT id FROM paths WHERE path=?1");
  if (ReadOnly == GDT_FALSE) {
    Prepare(&StmtPathAdd, "INSERT INTO paths(path) VALUES(?1)");
    Prepare(&StmtAdd,
      "INSERT INTO docs(id,key,doctype,path,filename,gfs,gfe,lrs,lre,deleted,gstart,gend) "
      "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12)");
    Prepare(&StmtSet,
      "UPDATE docs SET key=?2,doctype=?3,path=?4,filename=?5,gfs=?6,gfe=?7,lrs=?8,lre=?9,"
      "deleted=?10,gstart=?11,gend=?12 WHERE id=?1");
  }
  sqlite3_stmt* Count = 0;
  Prepare(&Count, "SELECT count(*) FROM docs");
  if (sqlite3_step(Count) == SQLITE_ROW) TotalEntries = (SIZE_T)sqlite3_column_int64(Count, 0);
  sqlite3_finalize(Count);
}

void MdtSqlite::BeginIfNeeded() {
  if (!InTransaction) {
    Exec("BEGIN");
    InTransaction = true;
  }
}

long long MdtSqlite::PathId(const CHR* Path) {
  if (LastPathId && LastPath == Path) return LastPathId;
  long long Id = 0;
  sqlite3_reset(StmtPathFind);
  sqlite3_bind_text(StmtPathFind, 1, Path, -1, SQLITE_TRANSIENT);
  if (sqlite3_step(StmtPathFind) == SQLITE_ROW) {
    Id = sqlite3_column_int64(StmtPathFind, 0);
  } else {
    sqlite3_reset(StmtPathAdd);
    sqlite3_bind_text(StmtPathAdd, 1, Path, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(StmtPathAdd) != SQLITE_DONE) Fail("insert path", Db);
    Id = sqlite3_last_insert_rowid(Db);
  }
  sqlite3_reset(StmtPathFind);
  LastPath = Path;
  LastPathId = Id;
  return Id;
}

// Binds the twelve columns of a docs row, starting at parameter First (the
// id is parameter 1 and bound by the caller).
void MdtSqlite::Bind(const MDTREC& Rec, sqlite3_stmt* Stmt, int First) {
  STRING S;
  CHR Key[DocumentKeySize], Type[DocumentTypeSize], Path[DocPathNameSize], File[DocFileNameSize];
  Rec.GetKey(&S);          S.GetCString(Key, DocumentKeySize);
  Rec.GetDocumentType(&S); S.GetCString(Type, DocumentTypeSize);
  Rec.GetPathName(&S);     S.GetCString(Path, DocPathNameSize);
  Rec.GetFileName(&S);     S.GetCString(File, DocFileNameSize);
  const sqlite3_int64 Gfs = (sqlite3_int64)Rec.GetGlobalFileStart();
  const sqlite3_int64 Gfe = (sqlite3_int64)Rec.GetGlobalFileEnd();
  const sqlite3_int64 Lrs = (sqlite3_int64)Rec.GetLocalRecordStart();
  const sqlite3_int64 Lre = (sqlite3_int64)Rec.GetLocalRecordEnd();
  int i = First;
  sqlite3_bind_text(Stmt, i++, Key, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(Stmt, i++, Type, -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(Stmt, i++, PathId(Path));
  sqlite3_bind_text(Stmt, i++, File, -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(Stmt, i++, Gfs);
  sqlite3_bind_int64(Stmt, i++, Gfe);
  sqlite3_bind_int64(Stmt, i++, Lrs);
  sqlite3_bind_int64(Stmt, i++, Lre);
  sqlite3_bind_int(Stmt, i++, Rec.GetDeleted() == GDT_TRUE ? 1 : 0);
  sqlite3_bind_int64(Stmt, i++, Gfs + Lrs);
  sqlite3_bind_int64(Stmt, i++, Gfs + Lre);
}

void MdtSqlite::AddEntry(const MDTREC& MdtRecord) {
  if (ReadOnly == GDT_TRUE) return;
  DropCache();
  BeginIfNeeded();
  sqlite3_reset(StmtAdd);
  sqlite3_bind_int64(StmtAdd, 1, (sqlite3_int64)TotalEntries + 1);
  Bind(MdtRecord, StmtAdd, 2);
  if (sqlite3_step(StmtAdd) != SQLITE_DONE) Fail("insert document", Db);
  sqlite3_reset(StmtAdd);
  TotalEntries++;
  Changed = GDT_TRUE;
}

void MdtSqlite::GetEntry(const SIZE_T Index, MDTREC* MdtrecPtr) const {
  if (Index == 0 || Index > TotalEntries) return;
  auto Hit = EntryCache.find(Index);
  if (Hit != EntryCache.end()) {
    *MdtrecPtr = Hit->second;
    return;
  }
  sqlite3_reset(StmtGet);
  sqlite3_bind_int64(StmtGet, 1, (sqlite3_int64)Index);
  if (sqlite3_step(StmtGet) != SQLITE_ROW) {
    *MdtrecPtr = MDTREC();
    sqlite3_reset(StmtGet);
    return;
  }
  MDTREC Rec;
  Rec.SetKey(STRING((const CHR*)sqlite3_column_text(StmtGet, 0)));
  Rec.SetDocumentType(STRING((const CHR*)sqlite3_column_text(StmtGet, 1)));
  Rec.SetPathName(STRING((const CHR*)sqlite3_column_text(StmtGet, 2)));
  Rec.SetFileName(STRING((const CHR*)sqlite3_column_text(StmtGet, 3)));
  Rec.SetGlobalFileStart((GPTYPE)sqlite3_column_int64(StmtGet, 4));
  Rec.SetGlobalFileEnd((GPTYPE)sqlite3_column_int64(StmtGet, 5));
  Rec.SetLocalRecordStart((GPTYPE)sqlite3_column_int64(StmtGet, 6));
  Rec.SetLocalRecordEnd((GPTYPE)sqlite3_column_int64(StmtGet, 7));
  Rec.SetDeleted(sqlite3_column_int(StmtGet, 8) ? GDT_TRUE : GDT_FALSE);
  sqlite3_reset(StmtGet);
  // A whole-table pass (indexing) would otherwise keep every record.
  if (EntryCache.size() >= 65536) EntryCache.clear();
  EntryCache.emplace(Index, Rec);
  *MdtrecPtr = Rec;
}

void MdtSqlite::SetEntry(const SIZE_T Index, const MDTREC& MdtRecord) {
  if (ReadOnly == GDT_TRUE) return;
  if (Index == 0 || Index > TotalEntries) return;
  DropCache();
  BeginIfNeeded();
  sqlite3_reset(StmtSet);
  sqlite3_bind_int64(StmtSet, 1, (sqlite3_int64)Index);
  Bind(MdtRecord, StmtSet, 2);
  if (sqlite3_step(StmtSet) != SQLITE_DONE) Fail("update document", Db);
  sqlite3_reset(StmtSet);
  Changed = GDT_TRUE;
}

SIZE_T MdtSqlite::LookupByKey(const STRING& Key) {
  if (TotalEntries == 0) return 0;
  CHR K[DocumentKeySize];
  Key.GetCString(K, DocumentKeySize);   // same truncation as MdtFlat
  sqlite3_reset(StmtByKey);
  sqlite3_bind_text(StmtByKey, 1, K, -1, SQLITE_TRANSIENT);
  SIZE_T Id = 0;
  if (sqlite3_step(StmtByKey) == SQLITE_ROW) Id = (SIZE_T)sqlite3_column_int64(StmtByKey, 0);
  sqlite3_reset(StmtByKey);
  return Id;
}

// Read cache: see mdtsqlite.hxx.
static const SIZE_T BulkAfter = 3000;

void MdtSqlite::DropCache() {
  SeenRows.clear();
  std::vector<Row>().swap(AllRows);
  AllLoaded = false;
  Lookups = 0;
  EntryCache.clear();
}

// Reads (id, place) for every document. Without ORDER BY, which would walk
// the gstart index and fetch each row from the table; sorting here is
// cheaper.
void MdtSqlite::LoadAllRows() {
  Prepare(&StmtAllRows, "SELECT id,gfs,lrs,lre,deleted,gstart,gend FROM docs");
  AllRows.clear();
  AllRows.reserve(TotalEntries);
  while (sqlite3_step(StmtAllRows) == SQLITE_ROW) {
    Row R;
    R.Id = (SIZE_T)sqlite3_column_int64(StmtAllRows, 0);
    R.Gfs = (GPTYPE)sqlite3_column_int64(StmtAllRows, 1);
    R.Lrs = (GPTYPE)sqlite3_column_int64(StmtAllRows, 2);
    R.Lre = (GPTYPE)sqlite3_column_int64(StmtAllRows, 3);
    R.Deleted = sqlite3_column_int(StmtAllRows, 4) != 0;
    R.GStart = (GPTYPE)sqlite3_column_int64(StmtAllRows, 5);
    R.GEnd = (GPTYPE)sqlite3_column_int64(StmtAllRows, 6);
    AllRows.push_back(R);
  }
  sqlite3_finalize(StmtAllRows);
  StmtAllRows = 0;
  std::sort(AllRows.begin(), AllRows.end(), [](const Row& a, const Row& b) {
    return a.GStart != b.GStart ? a.GStart < b.GStart : a.Id < b.Id;
  });
  SeenRows.clear();
  AllLoaded = true;
}

void MdtSqlite::ExpectLookups(const SIZE_T Count) {
  if (!AllLoaded && Lookups + Count > BulkAfter) LoadAllRows();
}

// The document whose gstart is the greatest one <= Gp, as
// "WHERE gstart<=Gp ORDER BY gstart DESC LIMIT 1" finds it (on equal
// gstart, the highest id), or 0 if there is none. The caller checks gend.
const MdtSqlite::Row* MdtSqlite::FindRow(const GPTYPE Gp) {
  if (AllLoaded) {
    auto It = std::upper_bound(AllRows.begin(), AllRows.end(), Gp,
                               [](const GPTYPE g, const Row& r) { return g < r.GStart; });
    return It == AllRows.begin() ? 0 : &*(It - 1);
  }
  auto Seen = SeenRows.upper_bound(Gp);
  if (Seen != SeenRows.begin()) {
    --Seen;
    if (Gp <= Seen->second.GEnd) return &Seen->second;
  }
  if (++Lookups > BulkAfter) {
    LoadAllRows();
    return FindRow(Gp);
  }
  sqlite3_reset(StmtRowByGp);
  sqlite3_bind_int64(StmtRowByGp, 1, (sqlite3_int64)Gp);
  const Row* Found = 0;
  if (sqlite3_step(StmtRowByGp) == SQLITE_ROW) {
    Row R;
    R.Id = (SIZE_T)sqlite3_column_int64(StmtRowByGp, 0);
    R.Gfs = (GPTYPE)sqlite3_column_int64(StmtRowByGp, 1);
    R.Lrs = (GPTYPE)sqlite3_column_int64(StmtRowByGp, 2);
    R.Lre = (GPTYPE)sqlite3_column_int64(StmtRowByGp, 3);
    R.Deleted = sqlite3_column_int(StmtRowByGp, 4) != 0;
    R.GStart = (GPTYPE)sqlite3_column_int64(StmtRowByGp, 5);
    R.GEnd = (GPTYPE)sqlite3_column_int64(StmtRowByGp, 6);
    Found = &(SeenRows[R.GStart] = R);
  }
  sqlite3_reset(StmtRowByGp);
  return Found;
}

SIZE_T MdtSqlite::LookupByGp(const GPTYPE Gp) {
  if (TotalEntries == 0) return 0;
  const Row* R = FindRow(Gp);
  return (R && Gp <= R->GEnd) ? R->Id : 0;
}

SIZE_T MdtSqlite::GetSpan(const GPTYPE Gp, MDTSPAN* Span) {
  const Row* R = TotalEntries ? FindRow(Gp) : 0;
  if (R && Gp <= R->GEnd) {
    Span->Index = R->Id;
    Span->GlobalFileStart = R->Gfs;
    Span->LocalRecordStart = R->Lrs;
    Span->LocalRecordEnd = R->Lre;
    Span->Deleted = R->Deleted ? GDT_TRUE : GDT_FALSE;
  } else {
    Span->Index = 0;
    Span->GlobalFileStart = Span->LocalRecordStart = Span->LocalRecordEnd = 0;
    Span->Deleted = GDT_FALSE;
  }
  return Span->Index;
}

// Drops deleted documents and renumbers the rest 1..N in their old order.
SIZE_T MdtSqlite::RemoveDeleted() {
  if (ReadOnly == GDT_TRUE) return 0;
  BeginIfNeeded();
  const SIZE_T Before = TotalEntries;
  Exec("CREATE TABLE docs_new AS SELECT row_number() OVER (ORDER BY id) AS id,"
       " key,doctype,path,filename,gfs,gfe,lrs,lre,deleted,gstart,gend"
       " FROM docs WHERE deleted=0;"
       "DROP TABLE docs;"
       "ALTER TABLE docs_new RENAME TO docs;"
       "CREATE UNIQUE INDEX docs_id ON docs(id);"
       "CREATE INDEX docs_key ON docs(key);"
       "CREATE INDEX docs_gp ON docs(gstart);");
  sqlite3_finalize(StmtGet);   StmtGet = 0;
  sqlite3_finalize(StmtByKey); StmtByKey = 0;
  sqlite3_finalize(StmtByGp);  StmtByGp = 0;
  sqlite3_finalize(StmtAdd);   StmtAdd = 0;
  sqlite3_finalize(StmtSet);   StmtSet = 0;
  sqlite3_finalize(StmtRowByGp); StmtRowByGp = 0;
  DropCache();
  Prepare(&StmtRowByGp,
    "SELECT id,gfs,lrs,lre,deleted,gstart,gend FROM docs WHERE gstart<=?1 "
    "ORDER BY gstart DESC LIMIT 1");
  Prepare(&StmtGet,
    "SELECT d.key,d.doctype,p.path,d.filename,d.gfs,d.gfe,d.lrs,d.lre,d.deleted "
    "FROM docs d JOIN paths p ON p.id=d.path WHERE d.id=?1");
  Prepare(&StmtByKey, "SELECT id FROM docs WHERE key=?1 ORDER BY id LIMIT 1");
  Prepare(&StmtByGp, "SELECT id,gend FROM docs WHERE gstart<=?1 ORDER BY gstart DESC LIMIT 1");
  Prepare(&StmtAdd,
    "INSERT INTO docs(id,key,doctype,path,filename,gfs,gfe,lrs,lre,deleted,gstart,gend) "
    "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12)");
  Prepare(&StmtSet,
    "UPDATE docs SET key=?2,doctype=?3,path=?4,filename=?5,gfs=?6,gfe=?7,lrs=?8,lre=?9,"
    "deleted=?10,gstart=?11,gend=?12 WHERE id=?1");
  sqlite3_stmt* Count = 0;
  Prepare(&Count, "SELECT count(*) FROM docs");
  if (sqlite3_step(Count) == SQLITE_ROW) TotalEntries = (SIZE_T)sqlite3_column_int64(Count, 0);
  sqlite3_finalize(Count);
  Changed = GDT_TRUE;
  return Before - TotalEntries;
}

// The indexes are maintained by SQLite, so these have nothing to do.
void MdtSqlite::IndexSortByIndex() { Changed = GDT_TRUE; }
void MdtSqlite::Resize(const SIZE_T) {}
void MdtSqlite::SortKeyIndex() {}
void MdtSqlite::SortGpIndex() {}
void MdtSqlite::FlipIndexBytes() {}

SIZE_T MdtSqlite::GetTotalEntries() const { return TotalEntries; }
INT MdtSqlite::GetChanged() const { return Changed; }

void MdtSqlite::FlushMDTIndexes() {
  if (InTransaction) {
    Exec("COMMIT");
    InTransaction = false;
  }
}

MdtSqlite::~MdtSqlite() {
  FlushMDTIndexes();
  sqlite3_finalize(StmtAdd);
  sqlite3_finalize(StmtGet);
  sqlite3_finalize(StmtByKey);
  sqlite3_finalize(StmtByGp);
  sqlite3_finalize(StmtSet);
  sqlite3_finalize(StmtPathFind);
  sqlite3_finalize(StmtPathAdd);
  sqlite3_finalize(StmtRowByGp);
  sqlite3_close(Db);
  // Opening a database that does not exist (a failed search, say) must not
  // leave an empty table behind.
  if (CreatedHere && TotalEntries == 0 && Changed == GDT_FALSE) {
    remove(FilePath.c_str());
    remove((FilePath + "-wal").c_str());
    remove((FilePath + "-shm").c_str());
  }
}
