#include "mdtconvert.hxx"
#include "mdt.hxx"
#include "mdtsqlite.hxx"

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <sys/stat.h>

namespace {

bool FileExists(const std::string& Fn) {
  struct stat st;
  return stat(Fn.c_str(), &st) == 0;
}

std::string Str(const STRING& S) {
  PCHR c = S.NewCString();
  std::string r(c ? c : "");
  delete[] c;
  return r;
}

const char* const FlatExts[] = {".mdt", ".mdk", ".mdg"};
const char* const SqliteExts[] = {".mdb", ".mdb-wal", ".mdb-shm"};

std::vector<std::string> Files(const std::string& Stem, MdtKind Kind) {
  std::vector<std::string> v;
  const char* const* e = (Kind == MdtKindFlat) ? FlatExts : SqliteExts;
  for (int i = 0; i < 3; i++) v.push_back(Stem + e[i]);
  return v;
}

void RemoveAll(const std::string& Stem) {
  for (MdtKind k : {MdtKindFlat, MdtKindSqlite})
    for (const std::string& f : Files(Stem, k)) remove(f.c_str());
}

bool Same(const MDTREC& a, const MDTREC& b) {
  STRING x, y;
  a.GetKey(&x);          b.GetKey(&y);          if (!(x == y)) return false;
  a.GetDocumentType(&x); b.GetDocumentType(&y); if (!(x == y)) return false;
  a.GetPathName(&x);     b.GetPathName(&y);     if (!(x == y)) return false;
  a.GetFileName(&x);     b.GetFileName(&y);     if (!(x == y)) return false;
  return a.GetGlobalFileStart() == b.GetGlobalFileStart() &&
         a.GetGlobalFileEnd() == b.GetGlobalFileEnd() &&
         a.GetLocalRecordStart() == b.GetLocalRecordStart() &&
         a.GetLocalRecordEnd() == b.GetLocalRecordEnd() &&
         a.GetDeleted() == b.GetDeleted();
}

MDT* OpenKind(MdtKind Kind, const STRING& Stem) {
  if (Kind == MdtKindSqlite) return new MdtSqlite(Stem);
  return new MdtFlat(Stem, GDT_FALSE);
}

}  // namespace

MdtKind MdtDetectKind(const STRING& DbFileStem) {
  const std::string s = Str(DbFileStem);
  if (FileExists(s + ".mdb")) return MdtKindSqlite;
  if (FileExists(s + ".mdt")) return MdtKindFlat;
  return MdtKindNone;
}

bool MdtConvert(const STRING& DbFileStem, MdtKind Target, STRING* Message) {
  const std::string stem = Str(DbFileStem);
  const MdtKind from = MdtDetectKind(DbFileStem);
  char buf[400];
  if (from == MdtKindNone) {
    *Message = "no document table found for this database";
    return false;
  }
  if (Target != MdtKindFlat && Target != MdtKindSqlite) {
    *Message = "target must be flat or sqlite";
    return false;
  }
  if (from == Target) {
    *Message = "document table is already of that kind; nothing to do";
    return true;
  }
  if (from == MdtKindFlat && FileExists(stem + ".mdb")) {
    *Message = "both .mdt and .mdb exist; refusing to guess";
    return false;
  }

  const std::string tmp = stem + ".cnv";
  RemoveAll(tmp);
  SIZE_T n = 0;
  {
    std::unique_ptr<MDT> src(OpenKind(from, DbFileStem));
    std::unique_ptr<MDT> dst(OpenKind(Target, STRING(tmp.c_str())));
    n = src->GetTotalEntries();
    MDTREC r;
    for (SIZE_T i = 1; i <= n; i++) {
      src->GetEntry(i, &r);
      dst->AddEntry(r);
    }
    dst->IndexSortByIndex();
    dst->FlushMDTIndexes();
    if (dst->GetTotalEntries() != n) {
      dst.reset();
      RemoveAll(tmp);
      *Message = "entry count differs after copy";
      return false;
    }
  }
  // Verify from disk with fresh objects: every record, plus lookups.
  {
    std::unique_ptr<MDT> src(OpenKind(from, DbFileStem));
    std::unique_ptr<MDT> dst(OpenKind(Target, STRING(tmp.c_str())));
    bool ok = dst->GetTotalEntries() == n;
    MDTREC a, b;
    for (SIZE_T i = 1; ok && i <= n; i++) {
      src->GetEntry(i, &a);
      dst->GetEntry(i, &b);
      if (!Same(a, b)) { ok = false; break; }
      STRING k;
      a.GetKey(&k);
      // Keys are unique in a healthy database, so lookups must agree.
      if (src->LookupByKey(k) != dst->LookupByKey(k)) { ok = false; break; }
      if (!a.GetDeleted() &&
          src->LookupByGp(a.GetGlobalFileStart() + a.GetLocalRecordStart()) !=
          dst->LookupByGp(a.GetGlobalFileStart() + a.GetLocalRecordStart())) {
        ok = false;
      }
    }
    if (!ok) {
      src.reset();
      dst.reset();
      RemoveAll(tmp);
      *Message = "verification failed; database left unchanged";
      return false;
    }
  }

  // Swap: old files aside (never deleted), new files into place.
  std::vector<std::string> oldf = Files(stem, from);
  for (const std::string& f : oldf)
    if (FileExists(f) && rename(f.c_str(), (f + ".pre-convert").c_str()) != 0) {
      *Message = "could not move old files aside; database may need attention";
      return false;
    }
  std::vector<std::string> newf = Files(tmp, Target);
  std::vector<std::string> dest = Files(stem, Target);
  for (size_t i = 0; i < newf.size(); i++)
    if (FileExists(newf[i]) && rename(newf[i].c_str(), dest[i].c_str()) != 0) {
      *Message = "could not move new files into place; old files are kept as .pre-convert";
      return false;
    }
  snprintf(buf, sizeof buf,
           "converted %lu entries from %s to %s; old files kept with suffix .pre-convert",
           (unsigned long)n, from == MdtKindFlat ? "flat" : "sqlite",
           Target == MdtKindFlat ? "flat" : "sqlite");
  *Message = buf;
  return true;
}
