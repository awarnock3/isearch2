/* $Id: idb.cxx,v 1.32 2001/03/26 20:55:00 cnidr Exp $ */
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery and
Retrieval, 1994. 

Permission to use, copy, modify, distribute, and sell this software and
its documentation, in whole or in part, for any purpose is hereby granted
without fee, provided that

1. The above copyright notice and this permission notice appear in all
copies of the software and related documentation. Notices of copyright
and/or attribution which appear at the beginning of any file included in
this distribution must remain intact. 

2. Users of this software agree to make their best efforts (a) to return
to MCNC any improvements or extensions that they make, so that these may
be included in future releases; and (b) to inform MCNC/CNIDR of noteworthy
uses of this software. 

3. The names of MCNC and Clearinghouse for Networked Information Discovery
and Retrieval may not be used in any advertising or publicity relating to
the software without the specific, prior written permission of MCNC/CNIDR. 

THE SOFTWARE IS PROVIDED "AS-IS" AND WITHOUT WARRANTY OF ANY KIND,
EXPRESS, IMPLIED OR OTHERWISE, INCLUDING WITHOUT LIMITATION, ANY WARRANTY
OF MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE. 

IN NO EVENT SHALL MCNC/CNIDR BE LIABLE FOR ANY SPECIAL, INCIDENTAL,
INDIRECT OR CONSEQUENTIAL DAMAGES OF ANY KIND, OR ANY DAMAGES WHATSOEVER
RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER OR NOT ADVISED OF THE
POSSIBILITY OF DAMAGE, AND ON ANY THEORY OF LIABILITY, ARISING OUT OF OR
IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
************************************************************************/

/*@@@
File:		idb.cxx
Version:	1.02
$Revision: 1.32 $
Description:	Class IDB
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-08
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifdef UNIX
#include <stdlib.h>
#endif

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ftsindex.hxx"
#include "idb.hxx"
#include "thesaurus.hxx"

static FILE* GlobalFcFp;
static GDT_BOOLEAN GlobalWrongEndian;

namespace {
struct FGDC_SNAPSHOT {
  int64_t Size, Seconds, Nanoseconds;
};
using FGDC_SNAPSHOTS = std::map<std::string, FGDC_SNAPSHOT>;

bool Snapshot(const std::string& Name, FGDC_SNAPSHOT* Result) {
  struct stat Info;
  if (stat(Name.c_str(), &Info) != 0 || !S_ISREG(Info.st_mode)) return false;
  const int Fd = open(Name.c_str(), O_RDONLY);
  if (Fd < 0) return false;
  close(Fd);
  Result->Size = Info.st_size;
#ifdef __APPLE__
  Result->Seconds = Info.st_mtimespec.tv_sec;
  Result->Nanoseconds = Info.st_mtimespec.tv_nsec;
#else
  Result->Seconds = Info.st_mtim.tv_sec;
  Result->Nanoseconds = Info.st_mtim.tv_nsec;
#endif
  return true;
}

bool SameSnapshot(const FGDC_SNAPSHOT& A, const FGDC_SNAPSHOT& B) {
  return A.Size == B.Size && A.Seconds == B.Seconds &&
    A.Nanoseconds == B.Nanoseconds;
}

bool ReadSnapshots(const STRING& FileName, FGDC_SNAPSHOTS* Values) {
  std::ifstream In((const CHR*)FileName, std::ios::binary);
  char Magic[8];
  uint64_t Count;
  if (!In.read(Magic, sizeof(Magic)) || memcmp(Magic, "FGDCSRC2", 8) ||
      !In.read((char*)&Count, sizeof(Count)) || Count > 10000000) return false;
  for (uint64_t i = 0; i < Count; ++i) {
    uint64_t Length;
    FGDC_SNAPSHOT Value;
    if (!In.read((char*)&Length, sizeof(Length)) || Length == 0 ||
        Length > 1048576) return false;
    std::string Name((size_t)Length, '\0');
    if (!In.read(&Name[0], Length) ||
        !In.read((char*)&Value.Size, sizeof(Value.Size)) ||
        !In.read((char*)&Value.Seconds, sizeof(Value.Seconds)) ||
        !In.read((char*)&Value.Nanoseconds, sizeof(Value.Nanoseconds)) ||
        !Values->emplace(Name, Value).second) return false;
  }
  return In.peek() == std::char_traits<char>::eof() && !In.bad();
}

bool WriteSnapshots(const STRING& FileName, const FGDC_SNAPSHOTS& Values) {
  std::string Pattern = std::string((const CHR*)FileName) + ".tmp.XXXXXX";
  std::vector<char> Temp(Pattern.begin(), Pattern.end());
  Temp.push_back('\0');
  int Fd = mkstemp(Temp.data());
  if (Fd < 0) return false;
  FILE* Out = fdopen(Fd, "wb");
  if (!Out) { close(Fd); unlink(Temp.data()); return false; }
  const uint64_t Count = Values.size();
  bool Good = fwrite("FGDCSRC2", 1, 8, Out) == 8 &&
    fwrite(&Count, sizeof(Count), 1, Out) == 1;
  for (const auto& Entry : Values) {
    const uint64_t Length = Entry.first.size();
    Good = Good && fwrite(&Length, sizeof(Length), 1, Out) == 1 &&
      fwrite(Entry.first.data(), 1, Length, Out) == Length &&
      fwrite(&Entry.second.Size, sizeof(Entry.second.Size), 1, Out) == 1 &&
      fwrite(&Entry.second.Seconds, sizeof(Entry.second.Seconds), 1, Out) == 1 &&
      fwrite(&Entry.second.Nanoseconds, sizeof(Entry.second.Nanoseconds), 1, Out) == 1;
  }
  Good = fflush(Out) == 0 && Good;
  Good = fsync(Fd) == 0 && Good;
  Good = fclose(Out) == 0 && Good;
  if (Good) Good = rename(Temp.data(), (const CHR*)FileName) == 0;
  if (!Good) unlink(Temp.data());
  return Good;
}

bool CheckSnapshots(const std::set<std::string>& Files, const STRING& Manifest,
                    std::string* Problem) {
  if (Files.empty()) return true;
  FGDC_SNAPSHOTS Stored;
  if (!ReadSnapshots(Manifest, &Stored)) {
    *Problem = "FGDC source metadata is missing or unreadable";
    return false;
  }
  for (const std::string& Name : Files) {
    const auto Found = Stored.find(Name);
    FGDC_SNAPSHOT Current;
    if (Found == Stored.end() || !Snapshot(Name, &Current) ||
        !SameSnapshot(Found->second, Current)) {
      *Problem = "FGDC source has changed or is unreadable: " + Name;
      return false;
    }
  }
  return true;
}
} // namespace


IDB::IDB(const STRING& NewPathName, const STRING& NewFileName) 
{
	STRLIST EmptyList;
	Initialize(NewPathName, NewFileName, EmptyList);
}


IDB::IDB(const STRING& NewPathName, const STRING& NewFileName, 
	 const STRLIST& NewDocTypeOptions) 
{
  Initialize(NewPathName, NewFileName, NewDocTypeOptions);
}


// Opens (creating on first use) the on-disk database rooted at
// NewPathName/NewFileName: loads DbInfo (MainRegistry), constructs
// MainIndex/MainMdt/MainDfdt against that stem, builds the FieldTypes
// lookup from the DFDT, and merges NewDocTypeOptions into whatever
// DocTypeOptions were already persisted. Called by both constructors;
// every member is set here, none rely on default-initialization.
void
IDB::Initialize(const STRING& NewPathName, const STRING& NewFileName,
		const STRLIST& NewDocTypeOptions) {
  DebugMode = 0;
  DebugSkip = 0;
  QueueFp = nullptr;
  TotalRecordsQueued = 0;
  DbPathName = NewPathName;
  AddTrailingSlash(&DbPathName);
  ExpandFileSpec(&DbPathName);
  DbFileName = NewFileName;
  RemovePath(&DbFileName);

  STRING ReaderStem;
  GetDbFileStem(&ReaderStem);
  Reader.Take(ReaderStem);

  // Load DbInfo file
  STRING DbInfoFn;
  ComposeDbFn(&DbInfoFn, DbExtDbInfo);
  MainRegistry = new REGISTRY("Isearch");
  DbInfoChanged = GDT_FALSE;

  STRLIST Position;
  MainRegistry->LoadFromFile(DbInfoFn, Position);
  SetWrongEndian();

  // Only a damaged database has words and no documents. Opening the list of
  // documents makes a new one.
  // BUGFIX #20 (docs/BUG_CATALOG.md#srcidbhxx): SQLite takes an .mdb file of 0
  // or 1 bytes for a list without documents, so every search found nothing.
  // The header of such a file alone has 100 bytes.
  STRING PartsFn, FtsFn, ListFn;
  ComposeDbFn(&PartsFn, ".num");
  ComposeDbFn(&FtsFn, DbExtFts);
  ListFn = ReaderStem;
  ListFn += DbExtMdtSqlite;
  OpenError = "";
  if ((!MDT::Exists(ReaderStem) ||
       (IsFile(ListFn) && GetFileSize(ListFn) < 100)) &&
      (IsFile(PartsFn) || IsFile(FtsFn)))
    OpenError = "The database is damaged: the list of documents is missing. "
      "Index the documents again.";

  // Create INDEX
  OpenIndex();

  // Create and load MDT
  STRING MDTFN;
  ComposeDbFn(&MDTFN, DbExtMdt);
  STRING FileStem;
  GetDbFileStem(&FileStem);
  MainMdt = MDT::Open(FileStem, IsWrongEndian());
  //	MainMdt->LoadTable(MDTFN);
  //	if (IsWrongEndian()) {
  //		MainMdt->FlipBytes();
  //	}

  STRING DFDTFN;
  ComposeDbFn(&DFDTFN, DbExtDfd);
  MainDfdt = new DFDT();
  // Without any fields there is no such file.
  STRING FirstFieldFn;
  ComposeDbFn(&FirstFieldFn, ".001");
  if (!MainDfdt->LoadTable(DFDTFN) && (IsFile(DFDTFN) || IsFile(FirstFieldFn)))
    OpenError = "The database is damaged: the list of fields cannot be read. "
      "Index the documents again.";
  if (OpenError.GetLength() == 0) OpenError = CheckFileSizes().c_str();

  // Now, load up the field type STRLIST
  INT j, i, n;
  DFD DfdRecord;
  ATTRLIST AttrList;
  STRING FieldType,FieldName,S;
  n=MainDfdt->GetTotalEntries();

  for (i=1;i<=n;i++) {
    MainDfdt->GetEntry(i,&DfdRecord);
    DfdRecord.GetAttributes(&AttrList);
    AttrList.AttrGetFieldType(&FieldType);
    AttrList.AttrGetFieldName(&FieldName);
    S = FieldName;
    S.Cat("=");
    S.Cat(FieldType);
//    Parent->FieldTypes.AddEntry(S);
    FieldTypes.AddEntry(S);
  }

#if defined(_MSDOS) && !defined(_WIN32)
  UINT4 DefaultMemSize = 16;
#else
  UINT4 DefaultMemSize = 1024;
#endif
  DefaultMemSize *= 1024;
  IndexingMemory = DefaultMemSize;

  STRLIST Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("DocTypeOptions");
  MainRegistry->GetData(Position, &Value);
  DocTypeOptions = Value;

  n = NewDocTypeOptions.GetTotalEntries();
  if (n > 0) {
    for (i=1;i<=n;i++) {
      NewDocTypeOptions.GetEntry(i,&S);
      DocTypeOptions.AddEntry(S);
    }
  }

  DocTypeReg = new DTREG(this);
}


// The version of the rules in stem.cxx and of the Snowball stemmers.
static const CHR* const StemRules = "1";

// Makes MainIndex for the search engine that this database was made with.
void
IDB::OpenIndex() {
  STRING Engine, Fn;
  GetEngine(&Engine);
  if (Engine == EngineFts5) {
    ComposeDbFn(&Fn, DbExtFts);
    STRING StemLanguages;
    if (GetStemming())
      GetLanguage(&StemLanguages);
    MainIndex = new FTSINDEX(this, Fn, GetFolding(), StemLanguages);
  } else if (Engine == EngineIsearch) {
    ComposeDbFn(&Fn, DbExtIndex);
    MainIndex = new INDEX(this, Fn);
    STRLIST Position, Value;
    STRING Entry;
    Position.AddEntry("DbInfo");
    Position.AddEntry("BlankMarks");
    MainRegistry->GetData(Position, &Value);
    Value.GetEntry(1, &Entry);
    MainIndex->SetBlankMarks((Entry == "1") ? GDT_TRUE : GDT_FALSE);
    MainIndex->SetFolding(GetFolding());
  } else {
    fprintf(stderr, "The database ");
    DbFileName.Print(stderr);
    fprintf(stderr, " was made with the search engine ");
    Engine.Print(stderr);
    fprintf(stderr, ", which this version of Isearch does not have.\n");
    exit(1);
  }
  STRING Languages;
  GetLanguage(&Languages);
  if (!MainIndex->SetLanguage(Languages,
			      GetDiacritics() ? GDT_FALSE : GDT_TRUE)) {
    fprintf(stderr, "The database ");
    DbFileName.Print(stderr);
    fprintf(stderr, " was made for the language ");
    Languages.Print(stderr);
    fprintf(stderr, ", which this version of Isearch does not have.\n");
    exit(1);
  }
}


void
IDB::GetLanguage(STRING *StringBuffer) const {
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("Language");
  MainRegistry->GetData(Position, &Value);
  *StringBuffer = "";
  Value.GetEntry(1, StringBuffer);
  if (*StringBuffer == "")
    *StringBuffer = "en";
}


GDT_BOOLEAN
IDB::SetLanguage(const STRING& Languages) {
  if (MainMdt->GetTotalEntries() > 0 || GetStemming() ||
      !MainIndex->SetLanguage(Languages,
			      GetDiacritics() ? GDT_FALSE : GDT_TRUE))
    return GDT_FALSE;
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("Language");
  Value.AddEntry(Languages);
  MainRegistry->SetData(Position, Value);
  DbInfoChanged = GDT_TRUE;
  return GDT_TRUE;
}


void
IDB::GetEngine(STRING *StringBuffer) const {
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("Engine");
  MainRegistry->GetData(Position, &Value);
  *StringBuffer = "";
  Value.GetEntry(1, StringBuffer);
  if (*StringBuffer == "")
    *StringBuffer = EngineIsearch;
}


GDT_BOOLEAN
IDB::GetDiacritics() const {
  STRING Engine, Entry;
  GetEngine(&Engine);
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("Diacritics");
  MainRegistry->GetData(Position, &Value);
  Value.GetEntry(1, &Entry);
  // Databases of the original engine that do not say it are older.
  if (Entry == "")
    return (Engine == EngineIsearch) ? GDT_TRUE : GDT_FALSE;
  return (Entry == "1") ? GDT_TRUE : GDT_FALSE;
}


LETTERFOLD
IDB::GetFolding() const {
  if (GetDiacritics()) return FOLD_NOTHING;
  STRLIST Position, Value;
  STRING Entry;
  Position.AddEntry("DbInfo");
  Position.AddEntry("Strokes");
  MainRegistry->GetData(Position, &Value);
  Value.GetEntry(1, &Entry);
  return (Entry == "1") ? FOLD_STROKES : FOLD_ACCENTS;
}


GDT_BOOLEAN
IDB::GetStemming() const {
  STRLIST Position, Value;
  STRING Entry;
  Position.AddEntry("DbInfo");
  Position.AddEntry("Stemming");
  MainRegistry->GetData(Position, &Value);
  Value.GetEntry(1, &Entry);
  if (Entry == "")
    return GDT_FALSE;
  if (!(Entry == StemRules)) {
    fprintf(stderr, "The database ");
    DbFileName.Print(stderr);
    fprintf(stderr, " was made with other rules for -stem than this version of Isearch has.\n"
	    "Index the documents again.\n");
    exit(1);
  }
  return GDT_TRUE;
}


GDT_BOOLEAN
IDB::SetEngine(const STRING& Name, const GDT_BOOLEAN Diacritics,
	       const GDT_BOOLEAN Stemming) {
  if (!Name.Equals(EngineIsearch) && !Name.Equals(EngineFts5))
    return GDT_FALSE;
  if (MainMdt->GetTotalEntries() > 0)
    return GDT_FALSE;
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("Engine");
  Value.AddEntry(Name);
  MainRegistry->SetData(Position, Value);
  Position.SetEntry(2, "Diacritics");
  Value.SetEntry(1, Diacritics ? "1" : "0");
  MainRegistry->SetData(Position, Value);
  Position.SetEntry(2, "Strokes");
  Value.SetEntry(1, "1");
  MainRegistry->SetData(Position, Value);
  if (Stemming && Name.Equals(EngineFts5)) {
    Position.SetEntry(2, "Stemming");
    Value.SetEntry(1, StemRules);
    MainRegistry->SetData(Position, Value);
  }
  DbInfoChanged = GDT_TRUE;
  delete MainIndex;
  OpenIndex();
  return GDT_TRUE;
}


GDT_BOOLEAN
IDB::CheckQuery(const SQUERY& Query, STRING *Error) const {
  OPSTACK Stack;
  Query.GetOpstack(&Stack);
  Stack.Reverse();

  // BUGFIX #6 (docs/BUG_CATALOG.md#srcidbhxx): "Isearch -rpn patent or" and
  // "-rpn patent office" gave some result, without an error.
  OPSTACK Copy;
  Copy = Stack;
  POPOBJ Op;
  INT Results = 0;
  GDT_BOOLEAN Ok = GDT_TRUE;
  while (Copy >> Op) {
    if (Op->GetOpType() != TypeOperator)
      Results++;
    else if (Results-- < 2)
      Ok = GDT_FALSE;
    delete Op;
  }
  if (!Ok || Results > 1) {
    *Error = !Ok ? "An operator needs two words before it."
      : "There are not enough operators for the words.";
    return GDT_FALSE;
  }
  return MainIndex->PrepareQuery(&Stack, Error);
}


void 
IDB::SetWrongEndian() {
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("BigEndian");
  MainRegistry->GetData(Position, &Value);
  STRING S;
  Value.GetEntry(1, &S);
  if (S.GetLength() > 0)
    WrongEndian = (S.GetInt() != IsBigEndian()) ? GDT_TRUE : GDT_FALSE;
  else
    WrongEndian = IsBigEndian();
}


#ifdef DICTIONARY
void 
IDB::CreateDictionary(void) {
  MainIndex->CreateDictionary();
}


void 
IDB::CreateCentroid(void) {
  MainIndex->CreateCentroid();
}
#endif
 

SIZE_T 
IDB::GpFwrite(GPTYPE* Ptr, SIZE_T Size, SIZE_T NumElements, 
	      FILE* Stream) const {
  if (IsWrongEndian()) {
    SIZE_T y;
    for (y=0; y<((Size*NumElements)/sizeof(GPTYPE)); y++) {
      GpSwab(Ptr + y);
    }
  }
  SIZE_T val;
  val = fwrite((char*)Ptr, Size, NumElements, Stream);
  if (val < NumElements) {
    fprintf(stderr,"ERROR: Can't Complete Write!\n");
//      strerror(errnum) << endl;
  }
  return val;
}


SIZE_T 
IDB::GpFread(GPTYPE* Ptr, SIZE_T Size, SIZE_T NumElements, 
	     FILE* Stream) const {
  SIZE_T x = fread((char*)Ptr, Size, NumElements, Stream);
  if ( (x) && (IsWrongEndian()) ) {
    SIZE_T y;
    for (y=0; y<((Size *x)/sizeof(GPTYPE)); y++) {
      GpSwab(Ptr + y);
    }
  }
  return x;
}


GDT_BOOLEAN 
IDB::IsDbCompatible() const {
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("MagicNumber");
  MainRegistry->GetData(Position, &Value);
  STRING S;
  Value.GetEntry(1, &S);
  return (S.GetInt() == IsearchMagicNumber) ? GDT_TRUE : GDT_FALSE;
}

// BUGFIX #12 (docs/BUG_CATALOG.md#srcidbhxx): this read every document of the
// database, before and after each search, also where there is no FGDC at all.
std::set<std::string>
IDB::FgdcFiles() const {
  std::set<std::string> Files;
  STRLIST Position, Value;
  STRING Entry;
  Position.AddEntry("DbInfo");
  Position.AddEntry("Fgdc");
  MainRegistry->GetData(Position, &Value);
  Value.GetEntry(1, &Entry);
  if (!(Entry == "1")) {
    // The first databases with FGDC do not have this entry.
    GetGlobalDocType(&Entry);
    STRING Manifest, Marker;
    ComposeDbFn(&Manifest, ".fgdc-sources");
    ComposeDbFn(&Marker, ".fgdc-pending");
    if (!Entry.CaseEquals("FGDC") && access(Manifest, F_OK) != 0 &&
        access(Marker, F_OK) != 0)
      return Files;
  }
  MainMdt->GetFilesOfType("FGDC", &Files);
  return Files;
}

GDT_BOOLEAN
IDB::ValidateFgdcSources(STRING* Error) const {
  const std::set<std::string> Files = FgdcFiles();
  if (Files.empty()) return GDT_TRUE;
  STRING Marker, Manifest;
  ComposeDbFn(&Marker, ".fgdc-pending");
  struct stat MarkerInfo;
  if (lstat(Marker, &MarkerInfo) == 0 || errno != ENOENT) {
    *Error = "FGDC indexing was interrupted; rebuild the index";
    return GDT_FALSE;
  }
  ComposeDbFn(&Manifest, ".fgdc-sources");
  std::string Problem;
  if (!CheckSnapshots(Files, Manifest, &Problem)) {
    *Error = (Problem + "; bring the database up to date "
              "with Iindex -update, or rebuild it").c_str();
    return GDT_FALSE;
  }
  return GDT_TRUE;
}


void 
IDB::KeyLookup(const STRING& Key, RESULT *ResultBuffer) const {
  MDTREC Mdtrec;
  MainMdt->GetMdtRecord(Key, &Mdtrec);
  STRING S;
  Mdtrec.GetKey(&S);
  ResultBuffer->SetKey(S);
  Mdtrec.GetDocumentType(&S);
  ResultBuffer->SetDocumentType(S);
  Mdtrec.GetPathName(&S);
  ResultBuffer->SetPathName(S);
  Mdtrec.GetFileName(&S);
  ResultBuffer->SetFileName(S);
  ResultBuffer->SetRecordStart(Mdtrec.GetLocalRecordStart());
  ResultBuffer->SetRecordEnd(Mdtrec.GetLocalRecordEnd());
}


void 
IDB::GetRecordDfdt(const STRING& Key, DFDT *DfdtBuffer) const {
  DFDT EmptyDfdt;
  *DfdtBuffer = EmptyDfdt;
  MDTREC Mdtrec;
  MainMdt->GetMdtRecord(Key, &Mdtrec);
  GPTYPE MdtS = Mdtrec.GetGlobalFileStart() + Mdtrec.GetLocalRecordStart();
  GPTYPE MdtE = Mdtrec.GetGlobalFileStart() + Mdtrec.GetLocalRecordEnd();
  INT c = MainDfdt->GetTotalEntries();
  INT x;
  DFD dfd;
  STRING FieldName, FieldType, Fn;
  PFILE Fp;
  INT Done;
  for (x=1; x<=c; x++) {
    MainDfdt->GetEntry(x, &dfd);
    dfd.GetFieldName(&FieldName);
    DfdtGetFileName(FieldName, &Fn);
    FieldTypes.GetValue(FieldName, &FieldType);
    if (FIELDVALUE::GetKind(FieldType) != FIELDVALUE::WORDS) {
      std::vector<FIELDVALUE> Values;
      FIELDVALUE::ReadAll(Fn, FieldType, &Values, MdtS, MdtE);
      if (!Values.empty())
	DfdtBuffer->AddEntry(dfd);
      continue;
    }
    Fp = fopen(Fn, "rb");
    if (!Fp) {
      perror(Fn);
      //      EXIT_ERROR;
      exit(1);
    }
    else {
      Done = 0;
      //     fseek(Fp, 0, 2);
      Fseek64(Fp, 0L, SEEK_END);
      GPSIGNED Total = Ftell64(Fp) / ( sizeof(GPTYPE) * 2 );
      GPSIGNED Low = 0;
      GPSIGNED High = Total - 1;
      GPSIGNED X = High / 2;
      GPSIGNED OX;
      GPTYPE GpS, GpE;
      do {
	OX = X;
	//fseek(Fp, X * sizeof(GPTYPE) * 2, 0);
	Fseek64(Fp, (FOFF)(X * sizeof(GPTYPE) * 2), SEEK_SET);
	GpFread(&GpS, 1, sizeof(GPTYPE), Fp);
	GpFread(&GpE, 1, sizeof(GPTYPE), Fp);
	if ( (MdtS <= GpS) && (MdtE >= GpE) ) {
	  fclose(Fp);
	  Done = 1;
	  DfdtBuffer->AddEntry(dfd);
	}
	if (MdtE < GpS) {
	  High = X;
	} else {
	  Low = X + 1;
	}
	X = (Low + High) / 2;
	if (X < 0) {
	  X = 0;
	} else {
	  if (X >= Total) {
	    X = Total - 1;
	  }
	}
      } while ( (X != OX) && (!Done) );
      if (!Done) {
        fclose(Fp);
      }
//      fclose(Fp);
    }
  }
}


void 
IDB::ComposeDbFn(STRING *StringBuffer, const CHR *Suffix) const {
  GetDbFileStem(StringBuffer);
  StringBuffer->Cat(Suffix);
}


void 
IDB::GetDbFileStem(STRING *StringBuffer) const {
  *StringBuffer = DbPathName;
  StringBuffer->Cat(DbFileName);
}




DOCTYPE*
IDB::GetDocTypePtr(const STRING& DocType) const {
  DOCTYPE *DoctypePtr = DocTypeReg->GetDocTypePtr(DocType);
  if (DoctypePtr) {
    return DoctypePtr;
  } else {
    return DocTypeReg->GetDocTypePtr("");
  }
}


GDT_BOOLEAN 
IDB::ValidateDocType(const STRING& DocType) const {
  // GetDocTypePtr() cannot answer this: it falls back to the plain-text
  // doctype for any name it does not know, which searching an existing
  // database relies on. Check the list of compiled-in names instead.
  if (DocType.Equals("")) {
    return GDT_TRUE;
  }
  STRING Wanted = DocType;
  Wanted.UpperCase();
  STRLIST Names;
  DocTypeReg->GetDocTypeList(&Names);
  const INT Total = Names.GetTotalEntries();
  for (INT x = 1; x <= Total; x++) {
    STRING Name;
    Names.GetEntry(x, &Name);
    Name.UpperCase();
    if (Name == Wanted) {
      return GDT_TRUE;
    }
  }
  return GDT_FALSE;
}


void 
IDB::SetIndexingMemory(const UINT4 MemorySize) {
#if defined(_MSDOS) && !defined(_WIN32)
  UINT4 DefaultMemSize = 16;
#elif defined(MEMTEST)
  UINT4 DefaultMemSize = 32;
#else
  UINT4 DefaultMemSize = 1024;
#endif
  DefaultMemSize *= 1024;
  if (MemorySize < DefaultMemSize) {
    IndexingMemory = DefaultMemSize;
    // ER
    return;
  }
  IndexingMemory = MemorySize;
}


static const CHR* const FgdcError =
  "FGDC sources changed or are unavailable; rebuild the index.";

// BUGFIX #14 (docs/BUG_CATALOG.md#srcidbhxx): a search in a database with a
// missing or damaged file gave no results, or not all, and no error.
IRSET*
IDB::RunSearch(const SQUERY& SearchQuery, const GDT_BOOLEAN And) {
  LastSearchError = "";
  STRING SourceError;
  if (!ValidateFgdcSources(&SourceError)) {
    fprintf(stderr, "ERROR: %s\n", (const CHR*)SourceError);
    LastSearchError = FgdcError;
    return nullptr;
  }
  if (!IsDbCompatible()) {
    return (new IRSET(this));
  }
  if (OpenError.GetLength() > 0) {
    LastSearchError = OpenError;
    fprintf(stderr, "ERROR: %s\n", (const CHR*)LastSearchError);
    return nullptr;
  }

  STRING GlobalDoctype;
  GetGlobalDocType(&GlobalDoctype);
  DOCTYPE *DoctypePtr = DocTypeReg->GetDocTypePtr(GlobalDoctype);
  SQUERY Query;
  Query = SearchQuery;
  DoctypePtr->BeforeSearching(&Query);
  IRSET *RsetPtr = And ? MainIndex->AndSearch(Query) :
    MainIndex->Search(Query);
  const std::string& Damage = MainIndex->GetSearchError();
  if (!Damage.empty()) {
    LastSearchError = Damage.c_str();
    fprintf(stderr, "ERROR: %s\n", Damage.c_str());
    delete RsetPtr;
    return nullptr;
  }
  RsetPtr = DoctypePtr->AfterSearching(RsetPtr);
  if (!ValidateFgdcSources(&SourceError)) {
    fprintf(stderr, "ERROR: %s\n", (const CHR*)SourceError);
    LastSearchError = FgdcError;
    delete RsetPtr;
    return nullptr;
  }
  return RsetPtr;
}


const std::vector<std::string>&
IDB::GetRemarks() const {
  static const std::vector<std::string> None;
  return MainIndex ? MainIndex->GetRemarks() : None;
}


IRSET*
IDB::AndSearch(const SQUERY& SearchQuery) {
  return RunSearch(SearchQuery, GDT_TRUE);
}


IRSET*
IDB::Search(const SQUERY& SearchQuery) {
  return RunSearch(SearchQuery, GDT_FALSE);
}


void 
IDB::BeginRsetPresent(const STRING& RecordSyntax) {
  STRING GlobalDoctype;
  GetGlobalDocType(&GlobalDoctype);
  PDOCTYPE DoctypePtr;
  DoctypePtr = DocTypeReg->GetDocTypePtr(GlobalDoctype);
  DoctypePtr->BeforeRset(RecordSyntax);
}


void 
IDB::EndRsetPresent(const STRING& RecordSyntax) {
  STRING GlobalDoctype;
  GetGlobalDocType(&GlobalDoctype);
  PDOCTYPE DoctypePtr;
  DoctypePtr = DocTypeReg->GetDocTypePtr(GlobalDoctype);
  DoctypePtr->AfterRset(RecordSyntax);
}


void
IDB::DfdtAddEntry(const DFD& NewDfd) {
  const INT Before = MainDfdt->GetTotalEntries();
  MainDfdt->AddEntry(NewDfd);
  if (MainDfdt->GetTotalEntries() == Before) return;
  // BUGFIX #18 (docs/BUG_CATALOG.md#srcidbhxx): the file of a field was made
  // with its first text. If it never had any, the database seemed damaged.
  STRING Name, Fn;
  NewDfd.GetFieldName(&Name);
  DfdtGetFileName(Name, &Fn);
  PFILE Fp = fopen(Fn, "ab");
  if (!Fp || fclose(Fp) != 0) {
    perror(Fn);
    EXIT_ERROR;
  }
}


void 
IDB::DfdtGetFileName(const STRING& FieldName, STRING *StringBuffer) const 
{
  DFD Dfd;
  STRING f,g,h,FN;
	
  FN=FieldName;
  FileNames.GetValue(FN,&f);
  if(f==""){
    MainDfdt->GetDfdRecord(FieldName, &Dfd);
    INT FileNumber = Dfd.GetFileNumber();
    CHR s[16];
    INT x, y;
    ComposeDbFn(StringBuffer, ".");
    if (FileNumber > 999) {
      FileNumber = 0;
    }
    snprintf(s, sizeof(s), "%d", FileNumber);
    y = 3 - strlen(s);
    for (x=1; x<=y; x++) {
      StringBuffer->Cat("0");
    }
    StringBuffer->Cat(s);
    g=FN;
    g.Cat("=");
    h=*StringBuffer;
    g.Cat(h);
  //  printf("Adding %s\n",g.NewCString());
    FileNames.AddEntry(g);
  }else{
    *StringBuffer=f;
  }
}


/// For bsearch(): compares a place with one in the file GlobalFcFp, whose
/// number is given as a pointer. 0 if the place in the file contains it, or
/// if the file cannot be read.
static int 
IdbCompareFcsOnDisk(const void* FcPtr1, const void* FcPtr2) {
  Fseek64(GlobalFcFp, (((LONG)FcPtr2) - 1) * sizeof(FC), SEEK_SET);
  static FC Fc;
  if (fread((char*)&Fc, 1, sizeof(Fc), GlobalFcFp) != sizeof(Fc)) {
    return 0;
  }
  if (GlobalWrongEndian) {
    Fc.FlipBytes();
  }
  if ( ( ((FC*)FcPtr1)->GetFieldStart() <= Fc.GetFieldStart() ) &&
      ( ((FC*)FcPtr1)->GetFieldEnd() >= Fc.GetFieldEnd() ) ) {
    return 0;
  } else {
    if ( ((FC*)FcPtr1)->GetFieldStart() < Fc.GetFieldStart() ) {
      return -1;
    } else {
      return 1;
    }
  }
}


// The database knows the type of the field.
GDT_BOOLEAN
IDB::GetFieldData(const RESULT& ResultRecord, const STRING& FieldName,
		  const STRING&, STRING* StringBuffer) const {
  *StringBuffer = "";
  return GetFieldData(ResultRecord, FieldName, StringBuffer);
}


std::vector<FIELDVALUE>
IDB::GetValues(const RESULT& ResultRecord, const STRING& FieldName,
	       STRING* FieldType) const {
  FieldTypes.GetValue(FieldName, FieldType);
  if (FIELDVALUE::GetKind(*FieldType) == FIELDVALUE::WORDS) return {};
  STRING FileName, Key;
  DfdtGetFileName(FieldName, &FileName);
  MDTREC Record;
  ResultRecord.GetKey(&Key);
  if (!MainMdt->GetMdtRecord(Key, &Record)) return {};
  std::vector<FIELDVALUE> Values;
  FIELDVALUE::ReadAll(FileName, *FieldType, &Values,
		      Record.GetGlobalFileStart() +
		      Record.GetLocalRecordStart(),
		      Record.GetGlobalFileStart() + Record.GetLocalRecordEnd());
  return Values;
}


GDT_BOOLEAN 
IDB::GetFieldData(const RESULT& ResultRecord, 
		  const STRING& FieldName,
		  STRING* StringBuffer) const {
  STRLIST Strlist;
  GDT_BOOLEAN Status;
  Status = GetFieldData(ResultRecord, FieldName, &Strlist);
  if (Status)
    Strlist.Join("|", StringBuffer);
  //    Strlist.Join(",", StringBuffer);
  return(Status);
}


GDT_BOOLEAN 
IDB::GetFieldData(const RESULT& ResultRecord, 
		  const STRING& FieldName,
		  STRLIST* StrlistBuffer) const {
  StrlistBuffer->Clear();
  STRING DfFileName, FieldType;
  // BUGFIX #9 (docs/BUG_CATALOG.md#srcidbhxx): the values of a number were
  // taken for places in the document.
  const std::vector<FIELDVALUE> Values =
    GetValues(ResultRecord, FieldName, &FieldType);
  for (const FIELDVALUE& Value : Values)
    StrlistBuffer->AddEntry(Value.GetText(FieldType).c_str());
  if (FIELDVALUE::GetKind(FieldType) != FIELDVALUE::WORDS)
    return Values.empty() ? GDT_FALSE : GDT_TRUE;
  
  DfdtGetFileName(FieldName, &DfFileName);
  PFILE fp = fopen(DfFileName, "rb");
  if (!fp) {
    //perror(DfFileName);
    return(GDT_FALSE);
  }
  else {
    STRING ResultKey;
    MDTREC MdtRecord;
    ResultRecord.GetKey(&ResultKey);
    MainMdt->GetMdtRecord(ResultKey, &MdtRecord);
    GPTYPE GpStart = MdtRecord.GetGlobalFileStart() 
      + MdtRecord.GetLocalRecordStart();
    GPTYPE GpEnd = MdtRecord.GetGlobalFileStart() 
      + MdtRecord.GetLocalRecordEnd();
    // Opened once: some documents have thousands of values.
    PFILE fpd = nullptr;
    CHR *p;
    INT x, y;
    STRING Fn;
    // binary search to find matching FC pair
	 //    fseek(fp, 0, 2);
    Fseek64(fp, 0L, SEEK_END);
    LONG Size = Ftell64(fp);
    FC Fc;
    Fc.SetFieldStart(GpStart);
    Fc.SetFieldEnd(GpEnd);
    FC* FcPtr;
    GlobalFcFp = fp;
    GlobalWrongEndian = IsWrongEndian();
    /*
      #ifndef __SUNPRO_CC
      FcPtr = (FC*)bsearch(&Fc, 
      (void*)1, 
      Size / sizeof(FC), 1, 
      IdbCompareFcsOnDisk);
      #else
    */
    
    FcPtr = (FC*)bsearch((char*)&Fc, (char*)1, Size / sizeof(FC), 1, 
			 IdbCompareFcsOnDisk);
    //#endif
	  
	  if (FcPtr) {
	    LONG Pos, InitPos;
	    GPTYPE OldStart=0, OldEnd=0;
	    Pos = (((LONG)FcPtr) - 1);
	    Fseek64(fp, Pos * sizeof(FC), SEEK_SET);
	    GPTYPE GpPair[2];
	    GpFread(GpPair, 1, sizeof(FC), fp);
	    InitPos = Pos;
	    // work backwards to find first pair
		 while ( (Pos >= 0) 
			 && (GpPair[0] >= Fc.GetFieldStart()) 
			 && (GpPair[1] <= Fc.GetFieldEnd()) ) {
		   
		   OldStart = GpPair[0];
		   OldEnd = GpPair[1];
		   
		   // extract field from document
			MdtRecord.GetFullFileName(&Fn);
		   if (!fpd) fpd = fopen(Fn, "rb");
		   if (!fpd) {
		     perror(Fn);
		     fclose(fp);
		     return(GDT_FALSE);
		   } else {
		     x = GpPair[1] - GpPair[0] + 1;
		     p = new CHR[x+1];
		     //	  fseek(fpd, (long)(GpPair[0] - MdtRecord.GetGlobalFileStart()), 0);
		     Fseek64(fpd, (FOFF)(GpPair[0] - MdtRecord.GetGlobalFileStart()), SEEK_SET);
		     y = fread(p, 1, x, fpd);
		     p[y] = '\0';
		     StrlistBuffer->AddEntry(p);
		     delete [] p;
		   }
		   
		   Pos--;
		   Fseek64(fp, Pos * sizeof(FC), SEEK_SET);
		   GpFread(GpPair, 1, sizeof(FC), fp);
		 }
	    StrlistBuffer->Reverse();
	    
	    // OldStart and OldEnd will be undefined if FcPtr doesnt exist!
	    GpPair[0] = OldStart;
	    GpPair[1] = OldEnd;
	    // work forwards to find last pair
		 Pos = InitPos + 1;
	    SIZE_T BytesRead = sizeof(FC);
	    while ( (BytesRead == sizeof(FC)) 
		    && (GpPair[0] >= Fc.GetFieldStart()) 
		    && (GpPair[1] <= Fc.GetFieldEnd()) ) {
	      Fseek64(fp, Pos * sizeof(FC), SEEK_SET);
	      BytesRead = GpFread(GpPair, 1, sizeof(FC), fp);
	      if ( (BytesRead == sizeof(FC)) 
		   && (GpPair[0] >= Fc.GetFieldStart()) 
		   && (GpPair[1] <= Fc.GetFieldEnd()) ) { // I know this is ugly
		   // extract field from document
		   MdtRecord.GetFullFileName(&Fn);
		   if (!fpd) fpd = fopen(Fn, "rb");
		   if (!fpd) {
		     perror(Fn);
		     fclose(fp);
		     return(GDT_FALSE);
		   } else {
		     x = GpPair[1] - GpPair[0] + 1;
		     p = new CHR[x+1];
		     Fseek64(fpd, (FOFF)(GpPair[0] - MdtRecord.GetGlobalFileStart()), 
			   SEEK_SET);
		     y = fread(p, 1, x, fpd);
		     p[y] = '\0';
		     StrlistBuffer->AddEntry(p);
		     delete [] p;
		   }
	      }
	      Pos++;
	    }
	  } else {
	    fclose(fp);
	    return(GDT_FALSE);
	  }
    if (fpd) fclose(fpd);
    fclose(fp);
    return(GDT_TRUE);
  }
}


GDT_BOOLEAN
IDB::GetFieldData(const RESULT& ResultRecord, const STRING& FieldName,
		  DOUBLE* Buffer) const {
  STRING FieldType;
  const std::vector<FIELDVALUE> Values =
    GetValues(ResultRecord, FieldName, &FieldType);
  if (Values.empty()) return GDT_FALSE;
  *Buffer = Values[0].Numbers[0];
  return GDT_TRUE;
}


GDT_BOOLEAN
IDB::GetFieldData(const RESULT& ResultRecord, const STRING& FieldName,
		  DATERANGE* Buffer) const {
  STRING FieldType;
  const std::vector<FIELDVALUE> Values =
    GetValues(ResultRecord, FieldName, &FieldType);
  if (Values.empty()) return GDT_FALSE;
  Buffer->SetStart(Values[0].Numbers[0]);
  Buffer->SetEnd(Values[0].Numbers[1]);
  return GDT_TRUE;
}


GDT_BOOLEAN
IDB::GetFieldData(const RESULT& ResultRecord, const STRING& FieldName,
		  SRCH_DATE* Buffer) const {
  DOUBLE Date;
  if (!GetFieldData(ResultRecord, FieldName, &Date)) return GDT_FALSE;
  *Buffer = Date;
  return GDT_TRUE;
}


void
IDB::Present(const RESULT& ResultRecord, const STRING& ElementSet,
             const STRING& RecordSyntax, GDT_BOOLEAN HighlightTerms,
             STRING *StringBuffer) const 
{
	STRING ESet;
	ESet = ElementSet;
	ESet.UpperCase();
	STRING DocType;
	ResultRecord.GetDocumentType(&DocType);
	PDOCTYPE DocTypePtr = DocTypeReg->GetDocTypePtr(DocType);
	DocTypePtr->Present(ResultRecord, ESet, RecordSyntax,
			    HighlightTerms, StringBuffer);
	if (StringBuffer->GetLength() == 0) {
		DocTypePtr->FillMissingElement(ResultRecord, ESet, StringBuffer);
		if (RecordSyntax.Equals(HtmlRecordSyntax) &&
		    !DocTypePtr->HasMarkup())
			*StringBuffer = HtmlText(*StringBuffer);
	}
}


void 
IDB::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		  const STRING& RecordSyntax, STRING *StringBuffer) const 
{
  Present(ResultRecord, ElementSet, RecordSyntax, 
	  GDT_FALSE, StringBuffer);
}


void 
IDB::Present(const RESULT& ResultRecord, const STRING& ElementSet,
	     STRING *StringBuffer) const 
{
  STRING RecordSyntax;
  Present(ResultRecord, ElementSet, RecordSyntax, StringBuffer);
}


void 
IDB::GetDbVersionNumber(STRING *StringBuffer) const {
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("VersionNumber");
  MainRegistry->GetData(Position, &Value);
  Value.GetEntry(1, StringBuffer);
}


/// Puts the size and the time of a file in File. False if it is not there.
/// If there is no way to tell, it stays as it is, and the result is true.
static GDT_BOOLEAN
LookAtFile(const std::string& Name, INDEXEDFILE* File) {
  std::error_code Problem;
  const std::filesystem::file_status Status = std::filesystem::status(Name, Problem);
  if (Status.type() == std::filesystem::file_type::not_found) return GDT_FALSE;
  const auto Size = std::filesystem::file_size(Name, Problem);
  if (Problem) return GDT_TRUE;
  const auto Time = std::filesystem::last_write_time(Name, Problem);
  if (Problem) return GDT_TRUE;
  File->Size = (long long)Size;
  File->Time = std::chrono::duration_cast<std::chrono::nanoseconds>
    (Time.time_since_epoch()).count();
  return GDT_TRUE;
}


void
IDB::RememberFile(const STRING& FullName) {
  // One that cannot be read now may be readable the next time, without a change.
  FILE* const Fp = fopen(FullName, "rb");
  if (!Fp) return;
  fclose(Fp);
  INDEXEDFILE File;
  const std::string Name((const CHR*)FullName, FullName.GetLength());
  if (LookAtFile(Name, &File) && File.Time != -1) FilesQueued[Name] = File;
}


GDT_BOOLEAN
IDB::CompareFiles(const std::vector<std::string>& Names,
		  std::vector<std::string>* New, INDEXEDFILES* Changed,
		  INDEXEDFILES* Gone, SIZE_T* Kept) {
  INDEXEDFILES Known;
  *Kept = 0;
  if (!MainMdt->GetFiles(&Known)) return GDT_FALSE;
  std::set<std::string> Seen;
  for (const std::string& Name : Names) {
    if (!Seen.insert(Name).second) continue;	// it is there twice
    INDEXEDFILE Now;
    if (!LookAtFile(Name, &Now)) continue;
    const auto Old = Known.find(Name);
    if (Old == Known.end())
      New->push_back(Name);
    else if (Old->second.Size != Now.Size || Old->second.Time != Now.Time)
      (*Changed)[Name] = Old->second;
  }
  for (const auto& Entry : Known) {
    INDEXEDFILE Now;
    if (!LookAtFile(Entry.first, &Now)) Gone->insert(Entry);
    else if (Entry.second.Documents > 0) (*Kept)++;
  }
  return GDT_TRUE;
}


SIZE_T
IDB::RemoveFiles(const std::set<std::string>& Names) {
  MainMdt->ForgetFiles(Names);
  return CleanupDb();
}


void 
IDB::AddRecord(const RECORD& NewRecord) {
  // BUGFIX #17 (docs/BUG_CATALOG.md#srcidbhxx): the list has a line for each
  // name. A line break in one, or a very long one, ended the list there, and
  // the files after it were left out without a word.
  STRING PathName, FileName;
  NewRecord.GetPathName(&PathName);
  NewRecord.GetFileName(&FileName);
  if (strpbrk(PathName, "\r\n") || strpbrk(FileName, "\r\n") ||
      PathName.GetLength() >= (STRINGINDEX)DocPathNameSize ||
      FileName.GetLength() >= (STRINGINDEX)DocFileNameSize) {
    fprintf(stderr, "Not indexed: the name of this file %s:\n   ",
	    strpbrk(PathName, "\r\n") || strpbrk(FileName, "\r\n")
	    ? "has a line break in it" : "is too long");
    PathName.Print(stderr);
    FileName.Print(stderr);
    fprintf(stderr, "\n");
    return;
  }
  STRING IndexingQueueFn;
  ComposeDbFn(&IndexingQueueFn, DbExtIndexQueue1);
  PFILE fp;
  // BUGFIX #11 (docs/BUG_CATALOG.md#srcidbhxx): the list of a run that was
  // interrupted was still there, and its files were indexed as well.
  fp = IDB::ffopen(IndexingQueueFn, QueueStarted ? "a" : "w");
  QueueStarted = GDT_TRUE;
  if (!fp) {
    perror(IndexingQueueFn);
    //    EXIT_ERROR;
    exit(1);
  }
  fprintf(fp, "#\n");
  NewRecord.Write(fp);
  const bool Failed = ferror(fp) != 0;
  if (IDB::ffclose(fp) != 0 || Failed) {	// see BUGFIX #16
    perror(IndexingQueueFn);
    exit(1);
  }
}


void 
IDB::DocTypeAddRecord(const RECORD& NewRecord) {
  // Stays open until Index() reads the queue back: one file can hold
  // hundreds of thousands of records.
  if (!QueueFp) {
    STRING IndexingQueueFn;
    ComposeDbFn(&IndexingQueueFn, DbExtIndexQueue2);
    QueueFp = fopen(IndexingQueueFn, "w");	// see BUGFIX #11
    if (!QueueFp) {
      perror(IndexingQueueFn);
      //    EXIT_ERROR;
      exit(1);
    }
  }
  fprintf(QueueFp, "#\n");
  NewRecord.Write(QueueFp);
  TotalRecordsQueued++;
}


void 
IDB::SetDbState(const INT4 DbState) {
  STRING DbStateFn;
  ComposeDbFn(&DbStateFn, DbExtDbState);
  FILE* fp = fopen(DbStateFn, "wb");
  if (fp) {
    fwrite(&DbState, 1, sizeof(DbState), fp);
    fclose(fp);
  }
}


std::vector<std::string>
IDB::IndexFiles() const {
  STRING Stem;
  GetDbFileStem(&Stem);
  const std::string Database = (const CHR*)Stem;
  std::vector<std::string> Files = {DbExtIndex, ".num"};
  for (INT Part = 1; ; Part++) {
    const std::string File = DbExtIndex + ("." + std::to_string(Part));
    if (!IsFile((Database + File).c_str())) break;
    Files.push_back(File);
  }
  for (INT x = 1; x <= MainDfdt->GetTotalEntries(); x++) {
    DFD Field;
    STRING Name, File;
    MainDfdt->GetEntry(x, &Field);
    Field.GetFieldName(&Name);
    DfdtGetFileName(Name, &File);
    Files.push_back(std::string((const CHR*)File).substr(Database.size()));
  }
  return Files;
}


// The .sta file begins with the state, in 4 bytes. After it come a line break, a
// line for each file, such as ".inx 11679400", and at the end "end". Versions
// before January 2027 read only the state.
void
IDB::SaveFileSizes() const {
  STRING Stem, StateFn;
  GetDbFileStem(&Stem);
  ComposeDbFn(&StateFn, DbExtDbState);
  FILE* Fp = fopen(StateFn, "rb");
  INT4 State = IsearchDbStateReady;
  if (Fp) {
    if (fread(&State, 1, sizeof(State), Fp) != sizeof(State))
      State = IsearchDbStateReady;
    fclose(Fp);
  }
  Fp = fopen(StateFn, "wb");
  if (!Fp) {
    perror(StateFn);
    return;
  }
  fwrite(&State, 1, sizeof(State), Fp);
  fputc('\n', Fp);
  for (const std::string& File : IndexFiles()) {
    std::error_code Missing;	// a field without any places has no file
    const std::uintmax_t Size =
      std::filesystem::file_size((const CHR*)Stem + File, Missing);
    if (!Missing) fprintf(Fp, "%s %ju\n", File.c_str(), Size);
  }
  fputs("end\n", Fp);
  if (fclose(Fp) != 0) perror(StateFn);
}


// BUGFIX #21 (docs/BUG_CATALOG.md#srcidbhxx): a file that was cut off between two
// entries looked whole. The words at its end were in no document any more.
std::string
IDB::CheckFileSizes() const {
  STRING Stem, StateFn;
  GetDbFileStem(&Stem);
  ComposeDbFn(&StateFn, DbExtDbState);
  std::ifstream Lines((const CHR*)StateFn, std::ios::binary);
  std::map<std::string, std::uintmax_t> Sizes;
  std::string File;
  std::uintmax_t Size;
  Lines.ignore(sizeof(INT4) + 1);
  while (Lines >> File && File != "end" && Lines >> Size) Sizes[File] = Size;
  if (File != "end") return "";		// an older database, or half a list
  for (const auto& Entry : Sizes) {
    std::error_code Missing;
    Size = std::filesystem::file_size((const CHR*)Stem + Entry.first, Missing);
    if (!Missing && Size == Entry.second) continue;
    return "The database is damaged: " +
      std::string((const CHR*)DbFileName) + Entry.first + (Missing ?
      " is missing" : " has " + std::to_string(Size) + " bytes instead of " +
      std::to_string(Entry.second)) +
      ". If this is a copy, copy it again. Otherwise index the documents again.";
  }
  return "";
}


void
IDB::StartChange() {
  if (FilesChanged) return;
  if (OpenError.GetLength() > 0) {
    fprintf(stderr, "ERROR: %s\n", (const CHR*)OpenError);
    exit(1);
  }
  FilesChanged = true;
  // If the program is stopped half-way, there are no sizes, rather than wrong
  // ones.
  SetDbState(GetDbState());
}


INT4 
IDB::GetDbState() {
  INT4 DbState;
  STRING DbStateFn;
  ComposeDbFn(&DbStateFn, DbExtDbState);
  FILE* fp = fopen(DbStateFn, "rb");
  if (fp) {
    if (fread(&DbState, 1, sizeof(DbState), fp) != sizeof(DbState)) {
      fclose(fp);
      return IsearchDbStateReady;
    }
    fclose(fp);
    return DbState;
  } else {
    return IsearchDbStateReady;
  }
}


// Drains the two indexing queues written by AddRecord()/
// DocTypeAddRecord(): queue 1 (DbExtIndexQueue1) holds records that
// still need ParseRecords()/ParseFields() to break them into MDT
// entries + field data; queue 2 (DbExtIndexQueue2) holds the resulting
// GP stream that MainIndex::AddRecordList() tokenizes into the actual
// inverted index. Establishes the database's GlobalDocType from the
// first queued record if one hasn't been set yet.
GDT_BOOLEAN
IDB::Index() {
  if (!IsDbCompatible()) {
    return GDT_FALSE;
  }
  StartChange();
  STRING SourceError, Manifest, Marker;
  if (!ValidateFgdcSources(&SourceError)) {
    fprintf(stderr, "ERROR: %s\n", (const CHR*)SourceError);
    exit(1);
  }
  ComposeDbFn(&Manifest, ".fgdc-sources");
  ComposeDbFn(&Marker, ".fgdc-pending");
  const std::set<std::string> ExistingSources = FgdcFiles();
  FGDC_SNAPSHOTS Sources;
  if (!ExistingSources.empty() && !ReadSnapshots(Manifest, &Sources)) {
    fprintf(stderr, "ERROR: Cannot read FGDC source metadata; rebuild the index.\n");
    exit(1);
  }
  std::set<std::string> QueuedSources;
  STRING Engine;
  GetEngine(&Engine);
  if (MainMdt->GetTotalEntries() == 0 && Engine == EngineIsearch) {
    // An older database stays as it is, also if documents are added.
    STRLIST Position, Value;
    Position.AddEntry("DbInfo");
    Position.AddEntry("BlankMarks");
    Value.AddEntry("1");
    MainRegistry->SetData(Position, Value);
    MainIndex->SetBlankMarks(GDT_TRUE);
    // The same with accents, unless SetEngine() has said something else.
    Position.SetEntry(2, "Diacritics");
    STRLIST Old;
    STRING Entry;
    MainRegistry->GetData(Position, &Old);
    Old.GetEntry(1, &Entry);
    if (Entry == "") {
      Value.SetEntry(1, "0");
      MainRegistry->SetData(Position, Value);
      Position.SetEntry(2, "Strokes");
      Value.SetEntry(1, "1");
      MainRegistry->SetData(Position, Value);
      STRING Languages;
      GetLanguage(&Languages);
      MainIndex->SetFolding(GetFolding());
      MainIndex->SetLanguage(Languages, GDT_TRUE);
    }
    DbInfoChanged = GDT_TRUE;
  }
  STRING GlobalDoctype;
  GetGlobalDocType(&GlobalDoctype);
  PDOCTYPE DoctypePtr;
  DoctypePtr = DocTypeReg->GetDocTypePtr(GlobalDoctype);
  DoctypePtr->BeforeIndexing();
  IndexingStatus(IndexingStatusParsingFiles, 0, 0);
  STRING IqFn;
  ComposeDbFn(&IqFn, DbExtIndexQueue1);
  PFILE fp;
  fp = IDB::ffopen(IqFn, "r");
  if (!fp) {
    SetDbState(IsearchDbStateInvalid);
    return GDT_FALSE;
  }
  STRING s;
  RECORD Record;
  STRING DocType;
  PDOCTYPE DocTypePtr;
  // Check whether we need to set the Global DocType
  STRING GDocType;
  PDOCTYPE GDocTypePtr;
  GDT_BOOLEAN SetGDocType;
  GetGlobalDocType(&GDocType);
  if (GDocType == "") {
    SetGDocType = GDT_TRUE;
  } else {
    SetGDocType = GDT_FALSE;
  }
  
  GDocTypePtr = DocTypeReg->GetDocTypePtr(GDocType);
  GDocTypePtr->LoadFieldTable();
  
  std::set<PDOCTYPE> Used;
  do {
    s.FGet(fp, 3);
    if (s == "#") {
      Record.Read(fp); // Read a record from file queue
      Record.GetDocumentType(&DocType);
      if (SetGDocType == GDT_TRUE) { // Set Global DocType
	SetGlobalDocType(DocType);
	SetGDocType = GDT_FALSE;
      }
      DocTypePtr = DocTypeReg->GetDocTypePtr(DocType);
      Used.insert(DocTypePtr);
      DocTypePtr->AddFieldDefs();
      std::string Source;
      FGDC_SNAPSHOT Before;
      if (DocType.CaseEquals("FGDC")) {
        STRING FullName;
        Record.GetFullFileName(&FullName);
        Source = (const CHR*)FullName;
        if (ExistingSources.count(Source) || !QueuedSources.insert(Source).second) {
          fprintf(stderr, "Not indexed: '%s' is already indexed; use -update if it has changed.\n",
                  Source.c_str());
          continue;
        }
        if (!Snapshot(Source, &Before)) {
          fprintf(stderr, "Not indexed: cannot read '%s'.\n", Source.c_str());
          continue;
        }
      }
      if (Record.GetRecordEnd() == 0) {
	DocTypePtr->ParseRecords(Record);
      } else {
	DocTypeAddRecord(Record);
      }
      if (!Source.empty()) {
        FGDC_SNAPSHOT After;
        if (!Snapshot(Source, &After) || !SameSnapshot(Before, After)) {
          fprintf(stderr, "ERROR: FGDC source changed while indexing: %s; rebuild the index.\n",
                  Source.c_str());
          exit(1);
        }
        Sources[Source] = Before;
      }
    }
  } while (s == "#");
  IDB::ffclose(fp);
  StrUnlink(IqFn);
  QueueStarted = GDT_FALSE;
  MainMdt->Resize(MainMdt->GetTotalEntries() + TotalRecordsQueued);
  ComposeDbFn(&IqFn, DbExtIndexQueue2);
  if (QueueFp) {
    const bool Failed = ferror(QueueFp) != 0;
    if (fclose(QueueFp) != 0 || Failed) {
      perror(IqFn);
      exit(1);
    }
    QueueFp = nullptr;
  }
  fp = IDB::ffopen(IqFn, "r");
  if (!fp) {
    SetDbState(IsearchDbStateReady);
    // "Iindex -update" tries them again when they have changed.
    MainMdt->SetFiles(FilesQueued);
    MainMdt->FlushMDTIndexes();
    fprintf(stderr,"No valid files found for indexing...\n");
    return GDT_FALSE;
  }
  if (!Sources.empty()) {
    STRLIST Position, Value;
    Position.AddEntry("DbInfo");
    Position.AddEntry("Fgdc");
    Value.AddEntry("1");
    MainRegistry->SetData(Position, Value);
    DbInfoChanged = GDT_TRUE;
    FILE* Pending = fopen(Marker, "wb");
    if (!Pending || fclose(Pending) != 0) {
      fprintf(stderr, "ERROR: Cannot mark FGDC index as in progress.\n");
      exit(1);
    }
  }
  // Before the documents: if the run stops half-way, neither is kept.
  MainMdt->SetFiles(FilesQueued);
  FilesQueued.clear();
  MainIndex->AddRecordList(fp);
  IDB::ffclose(fp);
  StrUnlink(IqFn);
  TotalRecordsQueued = 0;
  MainFpt.CloseAll();
  // Each doctype used during indexing needs to finish its own work.
  for (const PDOCTYPE Type : Used) Type->AfterIndexing();
  if (!Sources.empty()) {
    FGDC_SNAPSHOTS Indexed;
    for (const std::string& Name : FgdcFiles()) {
      const auto Found = Sources.find(Name);
      FGDC_SNAPSHOT Current;
      if (Found == Sources.end() || !Snapshot(Name, &Current) ||
          !SameSnapshot(Found->second, Current)) {
        fprintf(stderr, "ERROR: FGDC source changed while indexing: %s; rebuild the index.\n",
                Name.c_str());
        exit(1);
      }
      Indexed.emplace(Name, Current);
    }
    if (!WriteSnapshots(Manifest, Indexed)) {
      fprintf(stderr, "ERROR: Cannot save FGDC source metadata; rebuild the index.\n");
      exit(1);
    }
    FgdcSnapshotPending = true;
  }
  SetDbState(IsearchDbStateReady);
  return GDT_TRUE;
}


void 
IDB::ParseFields(RECORD *Record) {
  PDOCTYPE DocTypePtr;
  STRING DocType;
/*
  STRLIST StrList;
  STRING S;
  GetDocTypeOptions(&StrList);
  StrList.GetValue("fieldtype", &S);
*/
  Record->GetDocumentType(&DocType);
  DocTypePtr = GetDocTypePtr(DocType);
  DocTypePtr->ParseFields(Record);
}


void
IDB::ReplaceWithSpace(RECORD *Record, PCHR data, INT length)
{
  PDOCTYPE DocTypePtr;
  STRING DocType;
  
  Record->GetDocumentType(&DocType);
  DocTypePtr = GetDocTypePtr(DocType);
  DocTypePtr->ReplaceWithSpace(data, length);
}


void
IDB::FindEscapes(const RECORD& Record, const CHR* Text, const INT Length,
		 std::vector<TEXTESCAPE>* Escapes)
{
  STRING DocType;
  Record.GetDocumentType(&DocType);
  GetDocTypePtr(DocType)->FindEscapes(Text, Length, Escapes);
}


INT 
IDB::IsStopWord(CHR* WordStart, INT WordMaximum) const {
  return ( MainIndex->IsStopWord(WordStart, WordMaximum) );
}
   

GPTYPE 
IDB::ParseWords(const STRING& Doctype, CHR* DataBuffer, INT DataLength,
		INT DataOffset, GPTYPE* GpBuffer, INT GpLength) {
  // Redirect the call to this method to the appropriate doctype.
  PDOCTYPE DocTypePtr;

  DocTypePtr = GetDocTypePtr(Doctype);
  return ( DocTypePtr->ParseWords(DataBuffer, DataLength, DataOffset, 
				  GpBuffer, GpLength) );
}
 
/*
INT 
IDB::IsSystemFile(const STRING& FileName) {
  STRING s;
  ComposeDbFn(&s, DbExtIndex);
  if (s.Equals(FileName)) {
    return 1;
  }
  ComposeDbFn(&s, DbExtMdt);
  if (s.Equals(FileName)) {
    return 1;
  }
  ComposeDbFn(&s, DbExtMdtKeyIndex);
  if (s.Equals(FileName)) {
    return 1;
  }
  ComposeDbFn(&s, DbExtMdtGpIndex);
  if (s.Equals(FileName)) {
    return 1;
  }
  ComposeDbFn(&s, DbExtDfd);
  if (s.Equals(FileName)) {
    return 1;
  }
  ComposeDbFn(&s, DbExtTemp);
  if (s.Equals(FileName)) {
    return 1;
  }
  ComposeDbFn(&s, DbExtIndexQueue1);
  if (s.Equals(FileName)) {
    return 1;
  }
  ComposeDbFn(&s, DbExtIndexQueue2);
  if (s.Equals(FileName)) {
    return 1;
  }
  ComposeDbFn(&s, DbExtDbInfo);
  if (s.Equals(FileName)) {
    return 1;
  }
  ComposeDbFn(&s, ".");
  STRING t;
  CHR b[10];
  INT x = 1;
  INT y, z;
  do {
    t = s;
    sprintf(b, "%d", x);
    y = 3 - strlen(b);
    for (z=1; z<=y; z++) {
      t.Cat("0");
    }
    t.Cat(b);
    if (t.Equals(FileName)) {
      return 1;
    }
    x++;
  } while (x < 1000);
  return 0;
}
*/

GDT_BOOLEAN
IsDatabaseFile(const STRING& DbFileName, const STRING& FileName) {
  STRINGINDEX i = FileName.SearchReverse('.');
  if (!i)
    return GDT_FALSE;

  STRING ext = FileName;
  STRING base = FileName;
  ext.EraseBefore(i);
  base.EraseAfter(i-1);

  // Does the file, without extension, match the database name?
  // The index can also be in numbered parts: <name>.inx.1, <name>.inx.2 ...
  STRING part = DbFileName;
  part.Cat(DbExtIndex);
  if (base == part && ext.GetLength() > 1) {
    for (STRINGINDEX j = 2; j <= ext.GetLength(); j++)
      if (!isdigit((unsigned char)ext.GetChr(j)))
	return GDT_FALSE;
    return GDT_TRUE;
  }

  if (base != DbFileName)
    return GDT_FALSE;

  // BUGFIX #3 (docs/BUG_CATALOG.md#srcidbhxx): the SQLite document table,
  // .num and the numbered index parts (above) were missing, so "Iindex *"
  // indexed them as if they were documents.
  STRING sqlite = DbExtMdtSqlite;
  sqlite.Cat("-");
  STRING fts = DbExtFts;
  fts.Cat("-");
  if (ext == DbExtFts || ext.Search(fts) == 1)
    return GDT_TRUE;

  if (ext == DbExtMdtSqlite
      || ext.Search(sqlite) == 1	// .mdb-wal, .mdb-shm, .mdb-journal
      || ext == ".num")
    return GDT_TRUE;

  // If so, does it have one of the database file extensions?
  if (ext == DbExtIndex
      || ext == DbExtMdt
      || ext == DbExtMdtKeyIndex
      || ext == DbExtMdtGpIndex
      || ext == DbExtDfd
      || ext == DbExtTemp
      || ext == DbExtLock
      || ext == DbExtUse
      || ext == DbExtDbSynonyms
      || ext == DbExtDbSynParents
      || ext == DbExtDbSynChildren
      || ext == ".fgdc-sources"
      || ext == ".fgdc-pending"
      || ext == DbExtIndexQueue1
      || ext == DbExtIndexQueue2
      || ext == DbExtDbInfo
      || ext == DbExtDbState
      || ext == DbExtCentroid
      || ext == DbExtDict
      || ext == DbExtSparse)
    return GDT_TRUE;

  // Finally, is it one of the data field tables (i.e. has a 3-digit
  // numerical extension)
  if (ext.GetLength() == 4) {
    for (int i = 2; i <= 4; i++)
      if (!isdigit(ext.GetChr(i)))
	return GDT_FALSE;
    return GDT_TRUE;
  }
      
  return GDT_FALSE;
}


int
IDB::IsSystemFile(const STRING& FileName) {
  return IsDatabaseFile(DbFileName, FileName);
}

// Unlinks every on-disk file belonging to this database (index, MDT,
// DFDT, field data files, temp/queue files, DbInfo) and re-initializes
// MainIndex/MainMdt/MainDfdt/DocTypeReg/MainRegistry from scratch --
// leaves the IDB usable afterward (e.g. to start reindexing), unlike
// simply deleting the files out from under a live IDB.
void
IDB::KillAll() {
  // BUGFIX #2 (docs/BUG_CATALOG.md#srcidbhxx): the SQLite document table
  // was not deleted here, so indexing over an existing database kept all
  // its old documents. The table is also closed first now, because closing
  // it writes to it.
  delete MainIndex;
  MainIndex = nullptr;
  delete MainMdt;
  MainMdt = nullptr;
  STRING FileStem;
  GetDbFileStem(&FileStem);
  MDT::DeleteFiles(FileStem);
  // Delete files
  STRING s;
  ComposeDbFn(&s, DbExtIndex);
  StrUnlink(s);
  // An index built in several parts: .inx.1, .inx.2, ...
  for (INT part = 1; ; part++) {
    CHR suffix[32];
    snprintf(suffix, sizeof(suffix), "%s.%d", DbExtIndex, part);
    ComposeDbFn(&s, suffix);
    if (remove(s) != 0)
      break;
  }
  ComposeDbFn(&s, DbExtFts);
  StrUnlink(s);
  s.Cat("-journal");
  StrUnlink(s);
  ComposeDbFn(&s, DbExtDfd);
  StrUnlink(s);
  ComposeDbFn(&s, DbExtTemp);
  StrUnlink(s);
  ComposeDbFn(&s, DbExtIndexQueue1);
  StrUnlink(s);
  ComposeDbFn(&s, DbExtIndexQueue2);
  StrUnlink(s);
  ComposeDbFn(&s, DbExtDbInfo);
  StrUnlink(s);
  ComposeDbFn(&s, ".fgdc-sources");
  StrUnlink(s);
  ComposeDbFn(&s, ".fgdc-pending");
  StrUnlink(s);
  FgdcSnapshotPending = false;
  RemoveUnpacked(FileStem);
  ComposeDbFn(&s, ".mno"); // temporary
  StrUnlink(s);
  ComposeDbFn(&s, DbExtDbState);
  StrUnlink(s);
  INT t = MainDfdt->GetTotalEntries();
  INT x;
  DFD Dfd;
  STRING f;
  for (x=1; x<=t; x++) {
    MainDfdt->GetEntry(x, &Dfd);
    Dfd.GetFieldName(&f);
    DfdtGetFileName(f, &s);
    StrUnlink(s);
  }
  // Delete objects
  if (MainDfdt) {
    delete MainDfdt;
  }
  delete DocTypeReg;
  OpenError = "";
  FilesChanged = false;
  // Re-init objects
  OpenIndex();
  MainMdt = MDT::Open(FileStem, GDT_FALSE);
  STRING DFDTFN;
  ComposeDbFn(&DFDTFN, DbExtDfd);
  MainDfdt = new DFDT();
  DocTypeReg = new DTREG(this);
  // Recycle Main Registry
  delete MainRegistry;
  MainRegistry = new REGISTRY("Isearch");
  DbInfoChanged = GDT_FALSE;
  // Register Isearch Version Number
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("VersionNumber");
  STRING S;
  S = IsearchVersion;
  Value.AddEntry(S);
  MainRegistry->SetData(Position, Value);
  // Register Magic Number
  Position.SetEntry(2, "MagicNumber");
  S = IsearchMagicNumber;
  Value.SetEntry(1, S);
  MainRegistry->SetData(Position, Value);
  // Register Doctype
  Position.SetEntry(2, "DocType");
  Value.SetEntry(1, "");
  MainRegistry->SetData(Position, Value);
  // Register Doctype options
  Position.SetEntry(2, "DocTypeOptions");
  Value.SetEntry(1, "");
  MainRegistry->SetData(Position, Value);
  // Register Endianness
  Position.SetEntry(2, "BigEndian");
  S = IsBigEndian();
  Value.SetEntry(1, S);
  MainRegistry->SetData(Position, Value);
  SetWrongEndian();
}


void 
IDB::SetDocumentInfo(const INT Index, const RECORD& Record) {
  MDTREC Mdtrec;
  MainMdt->GetEntry(Index, &Mdtrec);
  STRING S;
  Record.GetKey(&S);
  Mdtrec.SetKey(S);
  Record.GetFileName(&S);
  Mdtrec.SetFileName(S);
  Record.GetPathName(&S);
  Mdtrec.SetPathName(S);
  Mdtrec.SetLocalRecordStart(Record.GetRecordStart());
  Mdtrec.SetLocalRecordEnd(Record.GetRecordEnd());
  Record.GetDocumentType(&S);
  Mdtrec.SetDocumentType(S);
  // Do we just ignore the DFT???
  MainMdt->SetEntry(Index, Mdtrec);
}


void 
IDB::GetDocumentInfo(const INT Index, RECORD *RecordBuffer) const {
  MDTREC Mdtrec;
  MainMdt->GetEntry(Index, &Mdtrec);
  RECORD Record;
  STRING S;
  Mdtrec.GetKey(&S);
  Record.SetKey(S);
  Mdtrec.GetFileName(&S);
  Record.SetFileName(S);
  Mdtrec.GetPathName(&S);
  Record.SetPathName(S);
  Record.SetRecordStart(Mdtrec.GetLocalRecordStart());
  Record.SetRecordEnd(Mdtrec.GetLocalRecordEnd());
  Mdtrec.GetDocumentType(&S);
  Record.SetDocumentType(S);
  // Here needs to go a call to a function that builds the DFT.
  *RecordBuffer = Record;
}


GDT_BOOLEAN 
IDB::GetDocumentDeleted(const INT Index) const {
  MDTREC Mdtrec;
  MainMdt->GetEntry(Index, &Mdtrec);
  return Mdtrec.GetDeleted();
}


INT 
IDB::DeleteByKey(const STRING& Key) {
  INT x = MainMdt->LookupByKey(Key);
  if (x) {
    MDTREC Mdtrec;
    MainMdt->GetEntry(x, &Mdtrec);
    Mdtrec.SetDeleted(GDT_TRUE);
    MainMdt->SetEntry(x, Mdtrec);
    return 1;
  } else {
    return 0;
  }
}


INT 
IDB::UndeleteByKey(const STRING& Key) {
  INT x = MainMdt->LookupByKey(Key);
  if (x) {
    MDTREC Mdtrec;
    MainMdt->GetEntry(x, &Mdtrec);
    Mdtrec.SetDeleted(GDT_FALSE);
    MainMdt->SetEntry(x, Mdtrec);
    return 1;
  } else {
    return 0;
  }
}


/// The file with the unpacked text of a record, or "" if it has none.
static std::string
UnpackedFile(const STRING& DbStem, const MDTREC& Mdtrec) {
  STRING Name;
  Mdtrec.GetPathName(&Name);
  if (StoredPath(DbStem, Name) == Name) return "";
  Mdtrec.GetFullFileName(&Name);
  return (const CHR*)Name;
}


// Reclaims space from records deleted via DeleteByKey(): computes each
// remaining record's GP offset shift, rewrites the index and every
// field-data file with deleted records' GPs dropped and survivors'
// GPs shifted down to close the gaps, then updates the MDT's own GP
// bookkeeping and drops the deleted MDT entries via
// MDT::RemoveDeleted(). Returns whatever RemoveDeleted() returns.
SIZE_T
IDB::CleanupDb() {
  StartChange();
  // Compute offset GP changes for each MDTREC
  INT MdtTotalEntries = MainMdt->GetTotalEntries();
  PGPTYPE GpList;
  GpList = new GPTYPE[MdtTotalEntries];
  GPTYPE Offset = 0;
  std::vector<GPTYPE> Removed;
  // BUGFIX #7 (docs/BUG_CATALOG.md#srcidbhxx): the unpacked text of the
  // documents removed here stayed on the disk.
  STRING Stem;
  GetDbFileStem(&Stem);
  std::set<std::string> Unpacked;
  INT x;
  MDTREC Mdtrec;
  for (x=1; x<=MdtTotalEntries; x++) {
    MainMdt->GetEntry(x, &Mdtrec);
    if (Mdtrec.GetDeleted() == GDT_TRUE) {
      Removed.push_back(Mdtrec.GetGlobalFileStart() +
			Mdtrec.GetLocalRecordStart());
      const std::string Name = UnpackedFile(Stem, Mdtrec);
      if (!Name.empty()) Unpacked.insert(Name);
      if (!MainIndex->KeepsPositions())
	Offset += Mdtrec.GetLocalRecordEnd() - Mdtrec.GetLocalRecordStart() + 1;
    } else {
      GpList[x-1] = Offset;
    }
  }
  MainIndex->RemoveRecords(Removed);
  // Remove deleted GPs from index and field files, also collapsing GP space
  //
  // BUGFIX #5 (docs/BUG_CATALOG.md#srcidbhxx): only .inx was rewritten, and
  // skipped if there was none. An index in several parts (.inx.1, .inx.2,
  // ...) kept the old GPs, so words were found in the wrong document or not
  // at all.
  INT FileNum;
  INT DfdtTotalEntries = MainDfdt->GetTotalEntries();
  DFD Dfd;
  STRING S, Fn, TempFn, IndexFn;
  ComposeDbFn(&IndexFn, DbExtIndex);
  INT Parts = 0;
  for (;;) {
    Fn = IndexFn;
    Fn += ".";
    Fn += STRING(Parts + 1);
    if (!IsFile(Fn))
      break;
    Parts++;
  }
  ComposeDbFn(&TempFn, DbExtTemp);
  PFILE Fpo, Fpn;
  MainMdt->ExpectLookups(MdtTotalEntries);
  // The parts have the numbers from -Parts to -1.
  for (FileNum=-Parts; FileNum<=DfdtTotalEntries; FileNum++) {
    STRING FieldType;
    if (FileNum < 0) {
      Fn = IndexFn;
      Fn += ".";
      Fn += STRING(-FileNum);
    } else if (FileNum == 0) {
      Fn = IndexFn;
    } else {
      MainDfdt->GetEntry(FileNum, &Dfd);
      Dfd.GetFieldName(&S);
      DfdtGetFileName(S, &Fn);
      FieldTypes.GetValue(S, &FieldType);
    }
    if ( (Fpo = fopen(Fn, "rb")) == nullptr) {
      if (FileNum == 0) // *.inx may or may not exist...
	{ continue; } 
      perror(Fn);
      //      EXIT_ERROR;
      exit(1);
    }
    // BUGFIX #13 (docs/BUG_CATALOG.md#srcidbhxx): a damaged file was made an
    // empty one, and nobody was told that all values in it were lost.
    const GDT_BOOLEAN HasValues =
      FIELDVALUE::GetKind(FieldType) != FIELDVALUE::WORDS;
    std::vector<FIELDVALUE> Values;
    Fseek64(Fpo, 0, SEEK_END);
    const FOFF Entry = (FOFF)(sizeof(GPTYPE) * (FileNum > 0 ? 2 : 1));
    if (HasValues ? !FIELDVALUE::ReadAll(Fn, FieldType, &Values) :
	Ftell64(Fpo) % Entry != 0) {
      fprintf(stderr, "ERROR: %s is damaged. Index the documents again.\n",
	      (const CHR*)Fn);
      exit(1);
    }
    Fseek64(Fpo, 0, SEEK_SET);
    if ( (Fpn = fopen(TempFn, "wb")) == nullptr) {
      perror(TempFn);
      //      EXIT_ERROR;
      exit(1);
    }
    // BUGFIX #8 (docs/BUG_CATALOG.md#srcidbhxx): the numbers in the file of a
    // field were also taken for positions, and most of them were left out.
    if (HasValues) {
      for (FIELDVALUE& Value : Values) {
	MDTSPAN Span;
	if (MainMdt->GetSpan(Value.Gp, &Span) == 0 || Span.Deleted) continue;
	Value.Gp -= GpList[Span.Index-1];
	Value.Write(Fpn, FieldType);
      }
      Fseek64(Fpo, 0, SEEK_END);
    }
    // BUGFIX #15 (docs/BUG_CATALOG.md#srcidbhxx): the first and the last
    // position of a place in a field were looked up each for itself. The last one
    // of an empty place is before the first, and can be in another document. If
    // only one of the two was deleted, all places after it were unreadable.
    bool Written = true;
    GPTYPE Gp[2];
    while (GpFread(Gp, 1, (SIZE_T)Entry, Fpo) == (SIZE_T)Entry) {
      MDTSPAN Span;
      if (MainMdt->GetSpan(Gp[0], &Span) != 0 && Span.Deleted == GDT_FALSE) {
	Gp[0] -= GpList[Span.Index-1];
	if (FileNum > 0) Gp[1] -= GpList[Span.Index-1];
	Written = GpFwrite(Gp, 1, (SIZE_T)Entry, Fpn) == (SIZE_T)Entry && Written;
      }
    }
    // BUGFIX #16 (docs/BUG_CATALOG.md#srcidbhxx): on a full disk, a file that was
    // cut off took the place of a good one.
    Written = !ferror(Fpn) && Written;
    if (fclose(Fpn) != 0 || !Written) {
      perror(TempFn);
      exit(1);
    }
    fclose(Fpo);
    CHR *Temp1, *Temp2;
    Temp1 = Fn.NewCString();
    Temp2 = TempFn.NewCString();
 
#if defined(_MSDOS) || defined(_WIN32)
 
    /*
     * MSDOS / WIN32 rename doesnt remove an existing file so
     * we have to do it ourselves.
     */
 
    remove(Temp1);
#endif
 
    if (rename(Temp2, Temp1) != 0) {
      perror(Temp1);
      exit(1);
    }
    delete [] Temp1;
    delete [] Temp2;
    
  }
  // Update GPs in MDT
  for (x=1; x<=MdtTotalEntries; x++) {
    MainMdt->GetEntry(x, &Mdtrec);
    if (Mdtrec.GetDeleted() == GDT_FALSE) {
      Mdtrec.SetGlobalFileStart(Mdtrec.GetGlobalFileStart() - GpList[x-1]);
      Mdtrec.SetGlobalFileEnd(Mdtrec.GetGlobalFileEnd() - GpList[x-1]);
      MainMdt->SetEntry(x, Mdtrec);
      // The other chapters of a book are in the same file.
      if (!Unpacked.empty()) Unpacked.erase(UnpackedFile(Stem, Mdtrec));
    }
  }
  /*
    // Remove MDTREC's marked as deleted from MainMdt
    INT n = 1;
    for (x=1; x<=MdtTotalEntries; x++) {
    MainMdt->GetEntry(x, &Mdtrec);
    if (Mdtrec.GetDeleted() == GDT_FALSE) {
    if (x != n) {
    Mdtrec.SetGlobalFileStart(Mdtrec.GetGlobalFileStart() - GpList[x-1]);
    Mdtrec.SetGlobalFileEnd(Mdtrec.GetGlobalFileEnd() - GpList[x-1]);
    MainMdt->SetEntry(n, Mdtrec);
    }
    n++;
    }
    }
    INT Count = MdtTotalEntries - n + 1;
    MainMdt->SetTotalEntries(n - 1);
  */
  delete [] GpList;
  const SIZE_T Count = MainMdt->RemoveDeleted();
  // The table first: a record without its text would be worse than the reverse.
  MainMdt->FlushMDTIndexes();
  for (const std::string& Name : Unpacked)
    RemoveUnpackedFile(Stem, Name.c_str());
  return Count;
}


void
IDB::SetDocTypeOptions() {
  STRING S;
  STRLIST Position, Value;
  INT i,n;

  Position.AddEntry("DbInfo");
  Position.AddEntry("DocTypeOptions");
  
  //  DocTypeOptions.Join(",",&S);
  //  S.UpperCase();
  n = DocTypeOptions.GetTotalEntries();
  for (i=1;i<=n;i++) {
    DocTypeOptions.GetEntry(i,&S);
    Value.AddEntry(S);
  }
  MainRegistry->SetData(Position, Value);
  DbInfoChanged = GDT_TRUE;
}


void 
IDB::SetGlobalDocType(const STRING& NewGlobalDocType) {
  STRING S;
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("DocType");
  S = NewGlobalDocType;
  S.UpperCase();
  Value.AddEntry(S);
  MainRegistry->SetData(Position, Value);
  DbInfoChanged = GDT_TRUE;
}


void 
IDB::GetGlobalDocType(STRING *StringBuffer) const {
  STRLIST Position, Value;
  Position.AddEntry("DbInfo");
  Position.AddEntry("DocType");
  MainRegistry->GetData(Position, &Value);
  Value.GetEntry(1, StringBuffer);
}


void 
IDB::WriteCentroid(FILE* fp) {
       MainIndex->WriteCentroid(fp);
}


// Frees MainIndex/MainMdt/MainDfdt/DocTypeReg/MainRegistry. Does NOT
// flush pending changes to disk first (see FlushFiles(), not called
// here) -- callers are expected to have already called FlushFiles()
// if they want changes persisted.
IDB::~IDB() {
  if (DebugMode) {
    MainMdt->Dump();
    MainIndex->DumpIndex(DebugSkip);
  }

  //  FlushFiles();

  if (QueueFp) {
    fclose(QueueFp);
  }
  if (MainIndex) {
    delete MainIndex;
  }
  if (MainMdt) {
    delete MainMdt;
  }
  if (FilesChanged) SaveFileSizes();	// now that nobody writes to them
  if (MainDfdt) {
    delete MainDfdt;
  }
  delete DocTypeReg;
  delete MainRegistry;
}


void
IDB::FlushFiles() {
  if (IsDbCompatible()) {
    STRLIST Position;
    Position.AddEntry("DbInfo");
    if ( (MainMdt->GetChanged()) || (MainDfdt->GetChanged()) ||
	(DbInfoChanged) ) {
      // Register Isearch Version Number
      STRLIST Value;
      Position.AddEntry("VersionNumber");
      STRING S;
      S = IsearchVersion;
      Value.AddEntry(S);
      MainRegistry->SetData(Position, Value);
      // Save DbInfo registry
      Position.Clear();
      Position.AddEntry("DbInfo");
      STRING DbInfoFn;
      ComposeDbFn(&DbInfoFn, DbExtDbInfo);
      if (!MainRegistry->SaveToFile(DbInfoFn, Position)) {	// see BUGFIX #16
	perror(DbInfoFn);
	exit(1);
      }
    }

    STRING DFDTFN;
    ComposeDbFn(&DFDTFN, DbExtDfd);
    if (MainDfdt->GetChanged()) {
      MainDfdt->SaveTable(DFDTFN);
    }
    if (FgdcSnapshotPending) {
      STRING Manifest, Marker;
      ComposeDbFn(&Manifest, ".fgdc-sources");
      std::string Problem;
      if (!CheckSnapshots(FgdcFiles(), Manifest, &Problem)) {
        fprintf(stderr, "ERROR: %s; rebuild the index.\n", Problem.c_str());
        exit(1);
      }
      ComposeDbFn(&Marker, ".fgdc-pending");
      if (unlink(Marker) != 0) {
        fprintf(stderr, "ERROR: Cannot finish FGDC index metadata.\n");
        exit(1);
      }
      FgdcSnapshotPending = false;
    }
  }
}



/* Might use these someday
   
   void IDB::SetTitle(const STRING& NewTitle) {
   Title = NewTitle;
   }
   
   void IDB::GetTitle(PSTRING StringBuffer) {
   *StringBuffer = Title;
   }
   
   void IDB::SetComments(const STRING& NewComments) {
   Comments = NewComments;
   }
   
   void IDB::GetComments(PSTRING StringBuffer) {
   *StringBuffer = Comments;
   }
   

   void IDB::GenerateKeys() {
   MainMdt->GenerateKeys();
   }


   void IDB::SelectRegions(const RECORD& Record, FCT* RegionsPtr) const {
   PDOCTYPE DocTypePtr;
   STRING DocType;
   Record.GetDocumentType(&DocType);
   DocTypePtr = GetDocTypePtr(DocType);
   RegionsPtr->Clear();
   DocTypePtr->SelectRegions(Record, RegionsPtr);
   }


   FILE*
   IDB::ffopen(const STRING& FileName, const CHR *Type) {
   //	return MainFpt.ffopen(FileName, Type);
   return fopen(FileName, Type);
   }
   
  
   INT 
   IDB::ffclose(FILE *FilePointer) { 
   //	return MainFpt.ffclose(FilePointer);
   return fclose(FilePointer);
   }
*/


/* Inlined
  GDT_BOOLEAN 
  IDB::IsWrongEndian() const {
  return WrongEndian;
  }


  void 
  IDB::SetMergeStatus(GDT_BOOLEAN x) {
  MainIndex->SetMergeStatus(x);
  }


  void 
  IDB::GetAllDocTypes(STRLIST *StringListBuffer) const {
  DocTypeReg->GetDocTypeList(StringListBuffer);
  }

  
  void 
  IDB::GetDocTypeOptions(STRLIST *StringListBuffer) const {
  *StringListBuffer = DocTypeOptions;
  }


  void 
  IDB::GetDfdt(DFDT *DfdtBuffer) const {
  *DfdtBuffer = *MainDfdt;
  }


  void 
  IDB::DfdtAddEntry(const DFD& NewDfd) {
  MainDfdt->AddEntry(NewDfd);
  }


  void 
  IDB::DfdtGetEntry(const INT Index, DFD *DfdRecord) const {
  MainDfdt->GetEntry(Index, DfdRecord);
  }


  INT 
  IDB::DfdtGetTotalEntries() const {
  return MainDfdt->GetTotalEntries();
  }


  void 
  IDB::IndexingStatus(const INT StatusMessage, const STRING *FileName,
  const INT WordCount) const 
  {
  }


  INT 
  IDB::GetTotalRecords() const {
  return MainMdt->GetTotalEntries();
  }


  UINT4 
  IDB::GetIndexingMemory() const {
  return IndexingMemory;
  }


  void 
  IDB::DebugModeOn() {
  DebugMode = 1;
  }


  void 
  IDB::DebugModeOff() {
  DebugMode = 0;
  }


  void 
  IDB::SetDebugSkip(const INT Skip) {
  DebugSkip = Skip;
  }


  PMDT 
  IDB::GetMainMdt() {
  return MainMdt;
  }
  


  PDFDT 
  IDB::GetMainDfdt() {
  return MainDfdt;
  }


  void 
  IDB::GetIsearchVersionNumber(STRING *StringBuffer) const {
  *StringBuffer = IsearchVersion;
  }


  void 
  IDB::MergeIndexFiles(INT m) {
  MainIndex->MergeIndexFiles( m);
  }
  

  void 
  IDB::CollapseIndexFiles(INT m) {
  MainIndex->CollapseIndexFiles( m);
  }
*/

// Appends a GILS-profile XML `<Locator>` record (minus its closing
// tag, per the caller's own comment -- "Has to be written later") for
// IdbPtr's database to *buffer, including today's date as
// Date-of-Last-Modification. PathName/FileName are accepted but unused
// (matches the file's own commented-out `buffer->Cat(FileName);`
// below).
void
MakeDbGilsRec(IDB *IdbPtr, STRING& PathName, STRING& FileName, STRING* buffer)
{
  /* Get today''s date */
  time_t today;
  struct tm    *t;
  // BUGFIX #1: date used to be a malloc(9)'d buffer that was never
  // free()'d (a real leak in this function's only live caller,
  // src/Iutil.cxx) and, if the (9-byte, always-succeeds-in-practice)
  // allocation ever did fail, left `date` null for the unchecked
  // buffer->Cat(date) below. A fixed-size stack buffer sized for
  // "YYYYMMDD\0" needs neither. See docs/BUG_CATALOG.md#srcidbhxx.
  CHR date[9] = "";
  STRING DbName;

  IdbPtr->GetDbFileStem(&DbName);

  today = time(nullptr);
  t = localtime(&today);
  strftime(date, sizeof(date), "%Y%m%d", t);

  /* Put out the header */
  buffer->Cat("<?XML VERSION=\"1.0\" ENCODING=\"UTF-8\" ?>\n");
  buffer->Cat("<!DOCTYPE Locator SYSTEM \"xml.dtd\" >\n");

  buffer->Cat("<Locator>\n\n");

  buffer->Cat("<Title>\n");
  buffer->Cat(DbName);
  buffer->Cat("\n</Title>\n\n");

  buffer->Cat("<Originator> </Originator>\n\n");
  buffer->Cat("<Contributor> </Contributor>\n\n");
  buffer->Cat("<Date-of-Publication> </Date-of-Publication>\n\n");
  buffer->Cat("<Place-of-Publication> </Place-of-Publication>\n\n");

  buffer->Cat("<Language-of-Resource>\n");
  buffer->Cat("ENG\n");
  buffer->Cat("</Language-of-Resource>\n\n");

  buffer->Cat("<Abstract>\n</Abstract>\n\n");
  buffer->Cat("<Uncontrolled-Subject-Terms> ");
  buffer->Cat("</Uncontrolled-Subject-Terms>\n\n");

  buffer->Cat("<Availability>\n");
  buffer->Cat("<Medium> </Medium>\n");
  buffer->Cat("<Name>\n");
  /* can we get this from the author? */
  buffer->Cat("\n</Name>\n");
  buffer->Cat("<Organization> </Organization>\n");
  buffer->Cat("<Street-Address> </Street-Address>\n");
  buffer->Cat("<City> </City>\n");
  buffer->Cat("<State-or-Province> </State-or-Province>\n");
  buffer->Cat("<Postal-Code> </Postal-Code>\n");
  buffer->Cat("<Network-Address> </Network-Address>\n");
  buffer->Cat("<Telephone> </Telephone>\n");
  buffer->Cat("<Fax> </Fax>\n");
  buffer->Cat("<Resource-Description> </Resource-Description>\n");
  buffer->Cat("<Available-Linkage>\n");
  buffer->Cat("<Linkage-Type>");
  buffer->Cat("text/HTML");
  buffer->Cat("</Linkage-Type>\n\n");
  buffer->Cat("<Linkage> ");
  /* can we come up with the linkage to put here? */
  buffer->Cat("</Linkage>\n");
  buffer->Cat("</Available-Linkage>\n");
  buffer->Cat("</Availability>\n\n");

  buffer->Cat("<Point-of-Contact>\n\n");
  buffer->Cat("<Name> ");
  /* can we get this from the author? */
  buffer->Cat("</Name>\n");
  buffer->Cat("<Organization> </Organization>\n");
  buffer->Cat("<Street-Address> </Street-Address>\n");
  buffer->Cat("<City> </City>\n");
  buffer->Cat("<State-or-Province> </State-or-Province>\n");
  buffer->Cat("<Postal-Code> </Postal-Code>\n");
  buffer->Cat("<Network-Address> </Network-Address>\n");
  buffer->Cat("<Telephone> </Telephone>\n");
  buffer->Cat("<Fax> </Fax>\n");
  buffer->Cat("</Point-of-Contact>\n\n");

  buffer->Cat("<Data-Sources> </Data-Sources>\n");
  buffer->Cat("<Access-Constraints> </Access-Constraints>\n");
  buffer->Cat("<Use-Constraints> </Use-Constraints>\n");
  buffer->Cat("<Purpose> </Purpose>\n");
  buffer->Cat("<Agency-Program> </Agency-Program>\n");

  buffer->Cat("<Cross-Reference>\n");
  buffer->Cat("<Title> </Title>\n");
  buffer->Cat("<Cross-Reference-Linkage>\n");
  buffer->Cat("<Linkage> </Linkage>\n");
  buffer->Cat("<Linkage-Type> </Linkage-Type>\n");
  buffer->Cat("</Cross-Reference-Linkage>\n");
  buffer->Cat("</Cross-Reference>\n\n");

  buffer->Cat("<Methodology>\n");
  buffer->Cat("Automatically generated by CNIDR Iindex\n");
  buffer->Cat("</Methodology>\n");
  
  buffer->Cat("<Control-Identifier>\n");
  buffer->Cat(DbName);
  //  buffer->Cat(PathName);
  //  buffer->Cat(FileName);
  buffer->Cat("\n</Control-Identifier>\n\n");
  buffer->Cat("<Language-of-Record>\n");
  buffer->Cat("ENG\n");
  buffer->Cat("</Language-of-Record>\n\n");

  buffer->Cat("<Date-of-Last-Modification>\n");
  buffer->Cat(date);
  buffer->Cat("\n</Date-of-Last-Modification>\n\n");

  buffer->Cat("<Record-Source> </Record-Source>\n");
  //  buffer->Cat("</Locator>\n"); // Has to be written later
}
