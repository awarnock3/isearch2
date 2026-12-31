/*@@@
File:		mdtsqlite.cxx
Description:	Class MdtSqlite - the MDT stored in one SQLite file (<stem>.mdb)
@@@*/

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <algorithm>

#include "../vendor/sqlite/sqlite3.h"
#include "common.hxx"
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
  "CREATE INDEX IF NOT EXISTS docs_gp ON docs(gstart);"
  // Files as they were when they were indexed: see INDEXEDFILE.
  "CREATE TABLE IF NOT EXISTS files("
  " path INTEGER NOT NULL, filename TEXT NOT NULL, size INTEGER NOT NULL,"
  " mtime INTEGER NOT NULL, PRIMARY KEY(path, filename)) WITHOUT ROWID;";

/// Prints the message of SQLite and ends the program.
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

/// One step of a query: true if it gave a row, false if there are no more.
/// Any other answer is an error, and must not pass for "not found".
static bool HaveRow(sqlite3_stmt* Stmt) {
  const int Rc = sqlite3_step(Stmt);
  if (Rc != SQLITE_ROW && Rc != SQLITE_DONE) {
    Fail("cannot read the document table", sqlite3_db_handle(Stmt));
  }
  return Rc == SQLITE_ROW;
}

// How long to wait for another program that has the table locked.
static const int BusyMilliseconds = 60000;

MdtSqlite::MdtSqlite(const STRING& DbFileStem)
  : Db(0), StmtAdd(0), StmtGet(0), StmtByKey(0), StmtByGp(0), StmtSet(0),
    StmtPathFind(0), StmtPathAdd(0), TotalEntries(0), Changed(GDT_FALSE),
    ReadOnly(GDT_FALSE), CreatedHere(false), InTransaction(false), LastPathId(0),
    AllLoaded(false), LastRow(0), Lookups(0), LastFile(0), StmtRowByGp(0), StmtAllRows(0) {
  STRING Fn;
  Fn = DbFileStem;
  DbStem = DbFileStem;
  Fn += DbExtMdtSqlite;
  FilePath = (const char*)Fn;
  FILE* Probe = fopen(Fn, "rb");
  if (Probe) {
    fclose(Probe);
    OpenRead();
  } else {
    CreatedHere = true;
    OpenWrite();
  }
}

/// True if the table uses SQLite's write-ahead log, as those made before
/// BUGFIX #4 do, and the log is empty: everything is in the .mdb itself.
static bool IsQuietWal(const std::string& Path) {
  unsigned char Head[20];
  FILE* Fp = fopen(Path.c_str(), "rb");
  if (!Fp) return false;
  const size_t Got = fread(Head, 1, sizeof(Head), Fp);
  fclose(Fp);
  if (Got != sizeof(Head) || Head[18] != 2) return false;
  Fp = fopen((Path + "-wal").c_str(), "rb");
  if (!Fp) return true;
  const bool Empty = (fgetc(Fp) == EOF);
  fclose(Fp);
  return Empty;
}

/// Path as a file: URI, which is how SQLite takes the "immutable" option.
static std::string ImmutableUri(const std::string& Path) {
  std::string Uri = "file:";
#if defined(_MSDOS) || defined(_WIN32)
  if (Path.size() > 1 && Path[1] == ':') Uri += "///";
#endif
  if (Path[0] == '/') Uri += "//";
  for (const char c : Path) {
    const unsigned char u = (unsigned char)c;
#if defined(_MSDOS) || defined(_WIN32)
    if (c == '\\') { Uri += '/'; continue; }
#endif
    if (isalnum(u) || strchr("/._-~:", c)) {
      Uri += c;
    } else {
      char Hex[4];
      snprintf(Hex, sizeof(Hex), "%%%02X", u);
      Uri += Hex;
    }
  }
  return Uri + "?immutable=1";
}

// BUGFIX #19 (docs/BUG_CATALOG.md#srcidbhxx): a search left out the documents of
// such a page.
/// True if the last page of the file is not complete. SQLite reads such a page
/// as if the rest of it were zeros.
static bool EndIsCutOff(const std::string& Path) {
  unsigned char Head[18];
  FILE* Fp = fopen(Path.c_str(), "rb");
  if (!Fp) return false;
  bool Cut = false;
  if (fread(Head, 1, sizeof(Head), Fp) == sizeof(Head)) {
    // The size of a page, where 1 is 65536.
    const long Page = Head[16] * 256L + Head[17];
    Fseek64(Fp, 0, SEEK_END);
    Cut = Ftell64(Fp) % (Page > 1 ? Page : 65536) != 0;
  }
  fclose(Fp);
  return Cut;
}

// BUGFIX #4 (docs/BUG_CATALOG.md#srcidbhxx): a table was always opened for
// writing, with a write-ahead log. A search then failed for a user who may
// not write in the database's directory, as a web server usually may not,
// and now and then when several searches ran at once. A table that exists
// is now opened read-only; the first change opens it for writing.
void MdtSqlite::OpenRead() {
  int Rc;
  if (IsQuietWal(FilePath)) {
    // SQLite needs to write next to a table with a write-ahead log even to
    // read it. "immutable" avoids that, and is safe while the log is empty.
    Rc = sqlite3_open_v2(ImmutableUri(FilePath).c_str(), &Db,
                         SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, 0);
  } else {
    Rc = sqlite3_open_v2(FilePath.c_str(), &Db, SQLITE_OPEN_READONLY, 0);
  }
  if (Rc != SQLITE_OK) Fail(FilePath.c_str(), Db);
  sqlite3_busy_timeout(Db, BusyMilliseconds);
  ReadOnly = GDT_TRUE;
  // A run that stopped early can leave a file without tables in it. That is
  // an empty document table, not an error: use an empty one in memory. The
  // first change opens the file itself and creates the tables.
  sqlite3_stmt* Tables = 0;
  Prepare(&Tables, "SELECT 1 FROM sqlite_master WHERE type='table' AND name='docs'");
  const bool Found = HaveRow(Tables);
  sqlite3_finalize(Tables);
  if (EndIsCutOff(FilePath)) {
    fprintf(stderr, "ERROR: The database is damaged: the end of %s is missing. "
	    "Index the documents again.\n", FilePath.c_str());
    exit(1);
  }
  if (!Found) {
    sqlite3_close(Db);
    if (sqlite3_open(":memory:", &Db) != SQLITE_OK) Fail(":memory:", Db);
    Exec(SchemaSql);
  }
  PrepareAll();
}

void MdtSqlite::OpenWrite() {
  // SQLite opens a file it may not write read-only, and calls that success.
  if (sqlite3_open_v2(FilePath.c_str(), &Db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, 0)
        != SQLITE_OK || sqlite3_db_readonly(Db, "main") == 1) {
    fprintf(stderr, "MdtSqlite: cannot open %s for writing\n", FilePath.c_str());
    const size_t Slash = FilePath.rfind('/');
    if (Slash != std::string::npos && Slash > 0 &&
	access(FilePath.substr(0, Slash).c_str(), F_OK) != 0)
      fprintf(stderr, "The directory %s does not exist. Make it first.\n",
	      FilePath.substr(0, Slash).c_str());
    exit(1);
  }
  sqlite3_busy_timeout(Db, BusyMilliseconds);
  // This also converts a table that has a write-ahead log. If another
  // program has it open that fails, and the log goes on being used.
  sqlite3_exec(Db, "PRAGMA journal_mode=DELETE", 0, 0, 0);
  // Changes stay in memory up to this many pages (64 MB). Beyond that they
  // go to the file early, and searches have to wait for the end of the run.
  Exec("PRAGMA cache_spill=16384");
  Exec(SchemaSql);
  ReadOnly = GDT_FALSE;
  PrepareAll();
}

void MdtSqlite::Close() {
  for (sqlite3_stmt** Stmt : { &StmtAdd, &StmtGet, &StmtByKey, &StmtByGp, &StmtSet,
                               &StmtPathFind, &StmtPathAdd, &StmtRowByGp }) {
    sqlite3_finalize(*Stmt);
    *Stmt = 0;
  }
  sqlite3_close(Db);
  Db = 0;
}

void MdtSqlite::PrepareAll() {
  for (sqlite3_stmt** Stmt : { &StmtAdd, &StmtGet, &StmtByKey, &StmtByGp, &StmtSet,
                               &StmtPathFind, &StmtPathAdd, &StmtRowByGp }) {
    sqlite3_finalize(*Stmt);
    *Stmt = 0;
  }
  Prepare(&StmtGet,
    "SELECT d.key,d.doctype,p.path,d.filename,d.gfs,d.gfe,d.lrs,d.lre,d.deleted "
    "FROM docs d JOIN paths p ON p.id=d.path WHERE d.id=?1");
  Prepare(&StmtByKey, "SELECT id FROM docs WHERE key=?1 ORDER BY id LIMIT 1");
  Prepare(&StmtByGp, "SELECT id,gend FROM docs WHERE gstart<=?1 ORDER BY gstart DESC LIMIT 1");
  Prepare(&StmtRowByGp,
    "SELECT id,gfs,deleted,gstart,gend FROM docs WHERE gstart<=?1 "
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
  CountEntries();
}

void MdtSqlite::CountEntries() {
  sqlite3_stmt* Count = 0;
  Prepare(&Count, "SELECT count(*) FROM docs");
  if (HaveRow(Count)) TotalEntries = (SIZE_T)sqlite3_column_int64(Count, 0);
  sqlite3_finalize(Count);
}

// Call before any change to the table.
void MdtSqlite::BeginIfNeeded() {
  if (InTransaction) return;
  if (ReadOnly == GDT_TRUE) {
    Close();
    OpenWrite();
  }
  Exec("BEGIN IMMEDIATE");
  InTransaction = true;
  CountEntries();	// another program may have changed it since
}

long long MdtSqlite::PathId(const CHR* Path) {
  if (LastPathId && LastPath == Path) return LastPathId;
  long long Id = 0;
  sqlite3_reset(StmtPathFind);
  sqlite3_bind_text(StmtPathFind, 1, Path, -1, SQLITE_TRANSIENT);
  if (HaveRow(StmtPathFind)) {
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
  Rec.GetPathName(&S);
  StoredPath(DbStem, S).GetCString(Path, DocPathNameSize);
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
  if (!HaveRow(StmtGet)) {
    *MdtrecPtr = MDTREC();
    sqlite3_reset(StmtGet);
    return;
  }
  MDTREC Rec;
  Rec.SetKey(STRING((const CHR*)sqlite3_column_text(StmtGet, 0)));
  Rec.SetDocumentType(STRING((const CHR*)sqlite3_column_text(StmtGet, 1)));
  Rec.SetPathName(FullPath(DbStem,
			   STRING((const CHR*)sqlite3_column_text(StmtGet, 2))));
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
  if (HaveRow(StmtByKey)) Id = (SIZE_T)sqlite3_column_int64(StmtByKey, 0);
  sqlite3_reset(StmtByKey);
  return Id;
}

// Read cache: see mdtsqlite.hxx.

// A row of "SELECT id,gfs,deleted,gstart,gend...".
MdtSqlite::Row MdtSqlite::GetRow(sqlite3_stmt* Stmt) {
  Row R;
  R.IdAndDeleted = (SIZE_T)sqlite3_column_int64(Stmt, 0) * 2
                   + (sqlite3_column_int(Stmt, 2) != 0 ? 1 : 0);
  R.Gfs = (GPTYPE)sqlite3_column_int64(Stmt, 1);
  R.GStart = (GPTYPE)sqlite3_column_int64(Stmt, 3);
  R.GEnd = (GPTYPE)sqlite3_column_int64(Stmt, 4);
  R.File = 0;
  return R;
}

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
  Prepare(&StmtAllRows, "SELECT id,gfs,deleted,gstart,gend,path,filename FROM docs");
  AllRows.clear();
  AllRows.reserve(TotalEntries);
  // A document gets the file number of the one before it if it has the same
  // file name and file start. Numbers are not used again after DropCache().
  std::string FileName;
  long long Path = -1;
  while (HaveRow(StmtAllRows)) {
    Row R = GetRow(StmtAllRows);
    const long long NewPath = sqlite3_column_int64(StmtAllRows, 5);
    const char* Name = (const char*)sqlite3_column_text(StmtAllRows, 6);
    if (!Name) Name = "";
    if (AllRows.empty() || R.Gfs != AllRows.back().Gfs || NewPath != Path || FileName != Name) {
      LastFile++;
      Path = NewPath;
      FileName = Name;
    }
    R.File = LastFile;
    AllRows.push_back(R);
  }
  sqlite3_finalize(StmtAllRows);
  StmtAllRows = 0;
  const auto Before = [](const Row& a, const Row& b) {
    return a.GStart != b.GStart ? a.GStart < b.GStart : a.IdAndDeleted < b.IdAndDeleted;
  };
  // Documents are normally in this order already.
  if (!std::is_sorted(AllRows.begin(), AllRows.end(), Before)) {
    std::sort(AllRows.begin(), AllRows.end(), Before);
    for (Row& R : AllRows) R.File = 0;  // there may be others in between
  }
  LastRow = 0;
  SeenRows.clear();
  AllLoaded = true;
}

void MdtSqlite::ExpectLookups(const SIZE_T Count) {
  if (!AllLoaded && Lookups + Count > BulkAfter()) LoadAllRows();
}

// The document whose gstart is the greatest one <= Gp, as
// "WHERE gstart<=Gp ORDER BY gstart DESC LIMIT 1" finds it (on equal
// gstart, the highest id), or 0 if there is none. The caller checks gend.
const MdtSqlite::Row* MdtSqlite::FindRow(const GPTYPE Gp) {
  if (AllLoaded) {
    // A search asks for its hits in increasing order, so the answer is
    // usually the same row as last time, or the next one.
    for (SIZE_T i = LastRow; i < LastRow + 2 && i < AllRows.size(); i++) {
      if (AllRows[i].GStart > Gp) break;
      if (i + 1 == AllRows.size() || AllRows[i + 1].GStart > Gp) {
        LastRow = i;
        return &AllRows[i];
      }
    }
    auto It = std::upper_bound(AllRows.begin(), AllRows.end(), Gp,
                               [](const GPTYPE g, const Row& r) { return g < r.GStart; });
    if (It == AllRows.begin()) return 0;
    LastRow = (SIZE_T)(It - AllRows.begin()) - 1;
    return &AllRows[LastRow];
  }
  auto Seen = SeenRows.upper_bound(Gp);
  if (Seen != SeenRows.begin()) {
    --Seen;
    if (Gp <= Seen->second.GEnd) return &Seen->second;
  }
  if (++Lookups > BulkAfter()) {
    LoadAllRows();
    return FindRow(Gp);
  }
  sqlite3_reset(StmtRowByGp);
  sqlite3_bind_int64(StmtRowByGp, 1, (sqlite3_int64)Gp);
  const Row* Found = 0;
  if (HaveRow(StmtRowByGp)) {
    const Row R = GetRow(StmtRowByGp);
    Found = &(SeenRows[R.GStart] = R);
  }
  sqlite3_reset(StmtRowByGp);
  return Found;
}

SIZE_T MdtSqlite::LookupByGp(const GPTYPE Gp) {
  if (TotalEntries == 0) return 0;
  const Row* R = FindRow(Gp);
  return (R && Gp <= R->GEnd) ? R->Id() : 0;
}

SIZE_T MdtSqlite::GetSpan(const GPTYPE Gp, MDTSPAN* Span) {
  const Row* R = TotalEntries ? FindRow(Gp) : 0;
  if (R && Gp <= R->GEnd) {
    Span->Index = R->Id();
    Span->GlobalFileStart = R->Gfs;
    Span->LocalRecordStart = R->GStart - R->Gfs;
    Span->LocalRecordEnd = R->GEnd - R->Gfs;
    Span->Deleted = R->Deleted() ? GDT_TRUE : GDT_FALSE;
    Span->File = R->File;
  } else {
    Span->Index = 0;
    Span->GlobalFileStart = Span->LocalRecordStart = Span->LocalRecordEnd = 0;
    Span->Deleted = GDT_FALSE;
    Span->File = 0;
  }
  return Span->Index;
}

// Drops deleted documents and renumbers the rest 1..N in their old order.
SIZE_T MdtSqlite::RemoveDeleted() {
  DropCache();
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
  PrepareAll();
  Changed = GDT_TRUE;
  return Before - TotalEntries;
}

bool MdtSqlite::HaveTable(const char* Name) {
  sqlite3_stmt* Stmt = 0;
  Prepare(&Stmt, "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?1");
  sqlite3_bind_text(Stmt, 1, Name, -1, SQLITE_TRANSIENT);
  const bool Found = HaveRow(Stmt);
  sqlite3_finalize(Stmt);
  return Found;
}

template <class ACTION>
void MdtSqlite::ForEachFile(const char* Sql, ACTION Action) {
  sqlite3_stmt* Stmt = 0;
  Prepare(&Stmt, Sql);
  while (HaveRow(Stmt)) {
    STRING Path = FullPath(DbStem, STRING((const CHR*)sqlite3_column_text(Stmt, 1)));
    STRING File = (const CHR*)sqlite3_column_text(Stmt, 2);
    OriginalFile(&Path, &File);
    Path.Cat(File);
    Action(Stmt, std::string((const CHR*)Path, Path.GetLength()));
  }
  sqlite3_finalize(Stmt);
}

GDT_BOOLEAN MdtSqlite::GetFiles(INDEXEDFILES* Files) {
  Files->clear();
  ForEachFile("SELECT p.id,p.path,d.filename,max(d.doctype),count(*) "
	      "FROM docs d JOIN paths p ON p.id=d.path WHERE d.deleted=0 "
	      "GROUP BY d.path,d.filename",
	      [&](sqlite3_stmt* Stmt, const std::string& Name) {
    INDEXEDFILE& File = (*Files)[Name];
    File.DocType = (const char*)sqlite3_column_text(Stmt, 3);
    File.Documents += (SIZE_T)sqlite3_column_int64(Stmt, 4);
  });
  if (HaveTable("files")) {
    ForEachFile("SELECT p.id,p.path,f.filename,f.size,f.mtime "
		"FROM files f JOIN paths p ON p.id=f.path",
		[&](sqlite3_stmt* Stmt, const std::string& Name) {
      INDEXEDFILE& File = (*Files)[Name];
      File.Size = sqlite3_column_int64(Stmt, 3);
      File.Time = sqlite3_column_int64(Stmt, 4);
    });
  }
  return GDT_TRUE;
}

void MdtSqlite::GetFilesOfType(const STRING& DocType,
			       std::set<std::string>* Names) {
  const std::string Type((const CHR*)DocType, DocType.GetLength());
  char* Sql = sqlite3_mprintf("SELECT DISTINCT p.id,p.path,d.filename FROM docs d "
			      "JOIN paths p ON p.id=d.path WHERE d.deleted=0 "
			      "AND d.doctype=%Q COLLATE NOCASE", Type.c_str());
  if (!Sql) Fail("out of memory", Db);
  ForEachFile(Sql, [&](sqlite3_stmt*, const std::string& Name) {
    Names->insert(Name);
  });
  sqlite3_free(Sql);
}

void MdtSqlite::SetFiles(const INDEXEDFILES& Files) {
  if (Files.empty()) return;
  BeginIfNeeded();
  sqlite3_stmt* Stmt = 0;
  Prepare(&Stmt, "INSERT OR REPLACE INTO files(path,filename,size,mtime) "
	  "VALUES(?1,?2,?3,?4)");
  for (const auto& Entry : Files) {
    const size_t Name = Entry.first.rfind('/') + 1;	// 0 if there is none
    sqlite3_reset(Stmt);
    sqlite3_bind_int64(Stmt, 1, PathId(Entry.first.substr(0, Name).c_str()));
    sqlite3_bind_text(Stmt, 2, Entry.first.c_str() + Name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(Stmt, 3, Entry.second.Size);
    sqlite3_bind_int64(Stmt, 4, Entry.second.Time);
    if (sqlite3_step(Stmt) != SQLITE_DONE) Fail("insert file", Db);
  }
  sqlite3_finalize(Stmt);
  Changed = GDT_TRUE;
}

void MdtSqlite::ForgetFiles(const std::set<std::string>& Names) {
  if (Names.empty()) return;
  DropCache();
  BeginIfNeeded();
  Exec("CREATE TEMP TABLE gone(path INTEGER, filename TEXT, PRIMARY KEY(path, filename))");
  sqlite3_stmt* Add = 0;
  Prepare(&Add, "INSERT OR IGNORE INTO gone VALUES(?1,?2)");
  ForEachFile("SELECT p.id,p.path,x.filename FROM (SELECT path,filename FROM docs "
	      "UNION SELECT path,filename FROM files) x JOIN paths p ON p.id=x.path",
	      [&](sqlite3_stmt* Stmt, const std::string& Name) {
    if (Names.count(Name) == 0) return;
    sqlite3_reset(Add);
    sqlite3_bind_int64(Add, 1, sqlite3_column_int64(Stmt, 0));
    sqlite3_bind_text(Add, 2, (const char*)sqlite3_column_text(Stmt, 2), -1,
		      SQLITE_TRANSIENT);
    if (sqlite3_step(Add) != SQLITE_DONE) Fail("insert file", Db);
  });
  sqlite3_finalize(Add);
  Exec("UPDATE docs SET deleted=1 WHERE (path,filename) IN (SELECT path,filename FROM gone);"
       "DELETE FROM files WHERE (path,filename) IN (SELECT path,filename FROM gone);"
       "DROP TABLE gone;");
  Changed = GDT_TRUE;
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
  Close();
  // Opening a database that does not exist (a failed search, say) must not
  // leave an empty table behind.
  if (CreatedHere && TotalEntries == 0 && Changed == GDT_FALSE) {
    remove(FilePath.c_str());
  }
}
