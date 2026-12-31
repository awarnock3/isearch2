/* $Id: mdt.cxx,v 1.15 2000/10/12 18:00:07 cnidr Exp $ */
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
File:		mdt.cxx
Version:	1.01
Description:	Class MDT - Multiple Document Table
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include <stdlib.h>
#include <string.h>

#if defined(_MSDOS) || defined(_WIN32)
#include <io.h>
#include <process.h>
#else
#include <unistd.h>
#include <sys/types.h>
#endif

#include "common.hxx"
#include "vlist.hxx"
#include "attr.hxx"
#include "attrlist.hxx"
#include "dfd.hxx"
#include "dfdt.hxx"
#include "fc.hxx"
#include "fct.hxx"
#include "result.hxx"
#include "strlist.hxx"
#include "df.hxx"
#include "dft.hxx"
#include "record.hxx"
#include "mdt.hxx"
#include "mdtsqlite.hxx"

MdtFlat::MdtFlat(const STRING& DbFileStem, const GDT_BOOLEAN WrongEndian) 
{
  MdtWrongEndian = WrongEndian;
  FileStem = DbFileStem;
  STRING Fn;
  FILE* Fp;
  Fn = FileStem;
  Fn += DbExtMdtGpIndex;
  // Load Gp Index
  Fp = fopen(Fn, "rb");
  if (Fp) {
    TotalEntries = GetFileSize(Fp) / sizeof(GPREC);
    GpIndex = new GPREC[TotalEntries];
    const size_t gpRead = fread((char*)GpIndex, 1, TotalEntries * sizeof(GPREC), Fp);
    if (gpRead != TotalEntries * sizeof(GPREC)) {
      delete [] GpIndex;
      GpIndex = 0;
      TotalEntries = 0;
    }
    fclose(Fp);
    // Load Key Index
    Fn = FileStem;
    Fn += DbExtMdtKeyIndex;
    Fp = fopen(Fn, "rb");
    if (Fp && TotalEntries > 0) {
      KeyIndex = new KEYREC[TotalEntries];
      const size_t keyRead = fread((char*)KeyIndex, 1, TotalEntries * sizeof(KEYREC), Fp);
      if (keyRead != TotalEntries * sizeof(KEYREC)) {
        delete [] KeyIndex;
        KeyIndex = 0;
      }
      fclose(Fp);
    } else {
      if (Fp) fclose(Fp);
      KeyIndex = 0;
    }
  } else {
    TotalEntries = 0;
    GpIndex = 0;
    KeyIndex = 0;
  }
  // Open on-disk MDT
  ReadOnly = GDT_FALSE;
  Fn = FileStem;
  Fn += DbExtMdt;
  MdtFp = fopen(Fn, "r+b");
  if (MdtFp == 0) {
    MdtFp = fopen(Fn, "w+b");
    if (MdtFp) {
      fclose(MdtFp);
      MdtFp = fopen(Fn, "r+b");
      // BUGFIX #6: this reopen's result went unchecked -- every other
      // fopen() in this constructor either falls through to a further
      // fallback or exit()s, but this one didn't, so a failure here
      // (the file we just created a moment ago becoming briefly
      // unreadable -- another process racing to delete/replace it, or
      // a permissions/umask edge case) left MdtFp null with ReadOnly
      // still GDT_FALSE. Every subsequent fseek/fread/fwrite/fileno on
      // a null FILE* is undefined behavior, and so is the destructor's
      // unconditional fclose(MdtFp). Defensive fix, not a demonstrated
      // crash: the window (the file we just successfully created
      // becoming unreadable before we reopen it) is narrow enough that
      // it couldn't be forced without mocking fopen() or a genuine
      // race with another process, so this is hardening a real gap,
      // not a confirmed live bug. Matches the same
      // perror-then-exit(1) convention already used one branch below
      // for the analogous "rb" fallback failure. See
      // docs/BUG_CATALOG.md#srcmdtcxx.
      if (!MdtFp) {
	perror(Fn);
	exit(1);
      }
    } else {
      MdtFp = fopen(Fn, "rb");
      if (!MdtFp) {
	perror(Fn);
	exit(1);
      }
      ReadOnly = GDT_TRUE;
    }
  }
  Changed = GDT_FALSE;
  KeyIndexSorted = GDT_TRUE;
  GpIndexSorted = GDT_TRUE;
  MaxEntries = TotalEntries;
  if (MdtWrongEndian) {
    FlipIndexBytes();
  }
}

void MdtFlat::FlipIndexBytes() {
  SIZE_T x;
  for (x=0; x<TotalEntries; x++) {
    GpSwab(&(GpIndex[x].GpStart));
    GpSwab(&(GpIndex[x].GpEnd));
    GpSwab(&(GpIndex[x].Index));
    GpSwab(&(KeyIndex[x].Index));
  }
}

void MdtFlat::WriteEntry(MDTREC MdtRecord) {
  STRING Path;
  MdtRecord.GetPathName(&Path);
  MdtRecord.SetPathName(StoredPath(FileStem, Path));
  if (MdtWrongEndian) {
    MdtRecord.FlipBytes();
  }
  fwrite((char*)&MdtRecord, 1, sizeof(MDTREC), MdtFp);
}

void MdtFlat::AddEntry(const MDTREC& MdtRecord) {
  if (ReadOnly == GDT_TRUE) {
    return;
  }
  STRING TempKey;
  if (TotalEntries == MaxEntries) {
    Resize(TotalEntries + 1);
  }
  // Add to Key Index
  MdtRecord.GetKey(&TempKey);
  TempKey.GetCString(KeyIndex[TotalEntries].Key, DocumentKeySize);
  KeyIndex[TotalEntries].Index = TotalEntries + 1;
  // Add to Gp Index
  GpIndex[TotalEntries].GpStart = MdtRecord.GetGlobalFileStart() + MdtRecord.GetLocalRecordStart();
  GpIndex[TotalEntries].GpEnd = MdtRecord.GetGlobalFileStart() + MdtRecord.GetLocalRecordEnd();
  GpIndex[TotalEntries].Index = TotalEntries + 1;
  // Add to on-disk MDT
  Fseek64(MdtFp, TotalEntries * sizeof(MDTREC), SEEK_SET);
  WriteEntry(MdtRecord);
  if (!Keys.empty()) Keys.insert(KeyIndex[TotalEntries].Key);
  TotalEntries++;
  Changed = GDT_TRUE;
  KeyIndexSorted = GDT_FALSE;
  GpIndexSorted = GDT_FALSE;
}

// BUGFIX #2: these three comparators used to compute their result as a
// plain subtraction of GPTYPE (unsigned) fields narrowed to int -- the
// classic unsigned-subtraction-in-a-comparator bug. For a pair far
// enough apart, the unsigned wraparound produces the wrong sign once
// narrowed to int, so qsort/bsearch order incorrectly. Not exercised by
// this batch's repro (Index values stay small in test-sized tables),
// but GpStart/GpEnd are byte offsets that can realistically span the
// affected range in a large database. Fixed with explicit comparisons.
// See docs/BUG_CATALOG.md.
/// For qsort(): compares the numbers of two documents in the key index.
static int MdtCompareKeysByIndex(const void* KeyRecPtr1, const void* KeyRecPtr2) {
  GPTYPE a = ((KEYREC*)KeyRecPtr1)->Index;
  GPTYPE b = ((KEYREC*)KeyRecPtr2)->Index;
  if (a < b) return -1;
  if (a > b) return 1;
  return 0;
}

/// For qsort(): compares the numbers of two documents in the index of
/// positions.
static int MdtCompareGpByIndex(const void* GpRecPtr1, const void* GpRecPtr2) {
  GPTYPE a = ((GPREC*)GpRecPtr1)->Index;
  GPTYPE b = ((GPREC*)GpRecPtr2)->Index;
  if (a < b) return -1;
  if (a > b) return 1;
  return 0;
}

void MdtFlat::IndexSortByIndex() {
  qsort(KeyIndex, TotalEntries, sizeof(KEYREC), MdtCompareKeysByIndex);
  KeyIndexSorted = GDT_FALSE;
  qsort(GpIndex, TotalEntries, sizeof(GPREC), MdtCompareGpByIndex);
  GpIndexSorted = GDT_FALSE;
  Changed = GDT_TRUE;
}

SIZE_T MdtFlat::RemoveDeleted() {
  if (ReadOnly == GDT_TRUE) {
    return 0;
  }
  Keys.clear();
  IndexSortByIndex();
  SIZE_T x;
  SIZE_T n = 1;
  MDTREC Mdtrec;
  for (x=1; x<=TotalEntries; x++) {
    GetEntry(x, &Mdtrec);
    if (Mdtrec.GetDeleted() == GDT_FALSE) {
      if (x != n) {
	Fseek64(MdtFp, (n - 1) * sizeof(MDTREC), SEEK_SET);
	WriteEntry(Mdtrec);
	KeyIndex[n-1] = KeyIndex[x-1];
	KeyIndex[n-1].Index = n;
	GpIndex[n-1] = GpIndex[x-1];
	GpIndex[n-1].Index = n;
      }
      n++;
    }
  }
  SIZE_T Count = TotalEntries - n + 1;
  TotalEntries = n - 1;
  INT FileDesc = fileno(MdtFp);
#if (defined(_MSDOS) || defined(_WIN32)) && !defined(UNIX)
  chsize(FileDesc, TotalEntries * sizeof(MDTREC));
#else
  if (ftruncate(FileDesc, TotalEntries * sizeof(MDTREC)) != 0) {
    perror("ftruncate");
  }
#endif
  return Count;
}

void MdtFlat::GetEntry(const SIZE_T Index, MDTREC* MdtrecPtr) const {
  if ( (Index > 0) && (Index <= TotalEntries) ) {
    Fseek64(MdtFp, (Index - 1) * sizeof(MDTREC), SEEK_SET);
    const size_t mdtRead = fread((char*)MdtrecPtr, 1, sizeof(MDTREC), MdtFp);
    if (mdtRead != sizeof(MDTREC)) {
      // BUGFIX #4: was `memset(MdtrecPtr, 0, sizeof(MDTREC));` -- safe in
      // practice (MDTREC has no owned pointers), but MDTREC's
      // user-declared operator= makes it non-trivial, so GCC flags
      // memset on it under -Wclass-memaccess. Using the class's own
      // default constructor is equally correct and warning-free.
      *MdtrecPtr = MDTREC();
      return;
    }
    if (MdtWrongEndian) {
      MdtrecPtr->FlipBytes();
    }
    STRING Path;
    MdtrecPtr->GetPathName(&Path);
    MdtrecPtr->SetPathName(FullPath(FileStem, Path));
  }
}

void MdtFlat::SetEntry(const SIZE_T Index, const MDTREC& MdtRecord) {
  if (ReadOnly == GDT_TRUE) {
    return;
  }
  if ( (Index > 0) && (Index <= TotalEntries) ) {
    // Save on-disk record
    Fseek64(MdtFp, (Index - 1) * sizeof(MDTREC), SEEK_SET);
    WriteEntry(MdtRecord);
    SIZE_T x;
    STRING Key;
    // Update Key Index
    for (x=0; x<TotalEntries; x++) {
      if (KeyIndex[x].Index == Index) {
	MdtRecord.GetKey(&Key);
	Key.GetCString(KeyIndex[x].Key, DocumentKeySize);
	break;
      }
    }
    // Update Gp Index
    for (x=0; x<TotalEntries; x++) {
      if (GpIndex[x].Index == Index) {
	GpIndex[x].GpStart = MdtRecord.GetGlobalFileStart() +
	  MdtRecord.GetLocalRecordStart();
	GpIndex[x].GpEnd = MdtRecord.GetGlobalFileStart() +
	  MdtRecord.GetLocalRecordEnd();
	break;
      }
    }
    Keys.clear();
    KeyIndexSorted = GDT_FALSE;
    GpIndexSorted = GDT_FALSE;
    Changed = GDT_TRUE;
  }
}

/// For qsort() and bsearch(): compares two keys.
static int MdtCompareKeys(const void* KeyRecPtr1, const void* KeyRecPtr2) {
  return strcmp((CHR*)(((KEYREC*)KeyRecPtr1)->Key),
		(CHR*)(((KEYREC*)KeyRecPtr2)->Key));
}

void MdtFlat::SortKeyIndex() {
  qsort(KeyIndex, TotalEntries, sizeof(KEYREC), MdtCompareKeys);
  KeyIndexSorted = GDT_TRUE;
  Changed = GDT_TRUE;
}

void MdtFlat::Resize(const SIZE_T Entries) {
  if (Entries < TotalEntries) {
    return;
  }
  // Resize Key Index
  KEYREC* TempKeyIndex = new KEYREC[Entries];
  if (KeyIndex) {
    memcpy(TempKeyIndex, KeyIndex, TotalEntries * sizeof(KEYREC));
    delete [] KeyIndex;
  }
  KeyIndex = TempKeyIndex;
  // Add to Gp Index
  GPREC* TempGpIndex = new GPREC[Entries];
  if (GpIndex) {
    memcpy(TempGpIndex, GpIndex, TotalEntries * sizeof(GPREC));
    delete [] GpIndex;
  }
  GpIndex = TempGpIndex;
  MaxEntries = Entries;
}

SIZE_T MdtFlat::LookupByKey(const STRING& Key) {
  if (TotalEntries == 0) {
    return 0;
  }
  if (KeyIndexSorted == GDT_FALSE) {
    SortKeyIndex();
  }
  KEYREC KeyRec;
  Key.GetCString(KeyRec.Key, DocumentKeySize);
  KEYREC* KeyRecPtr;
#ifndef __SUNPRO_CC
  KeyRecPtr = (KEYREC*)bsearch(&KeyRec, KeyIndex, TotalEntries, 
			       sizeof(KEYREC), MdtCompareKeys);
#else
  KeyRecPtr = (KEYREC*)bsearch((char*)&KeyRec, (char*)KeyIndex, TotalEntries, 
			       sizeof(KEYREC), MdtCompareKeys);
#endif
  if (KeyRecPtr) {
    return KeyRecPtr->Index;
  } else {
    return 0;
  }
}

bool MdtFlat::HasKey(const STRING& Key) {
  if (Keys.empty())
    for (SIZE_T x = 0; x < TotalEntries; x++) Keys.insert(KeyIndex[x].Key);
  CHR Stored[DocumentKeySize];
  Key.GetCString(Stored, DocumentKeySize);
  return Keys.count(Stored) != 0;
}


SIZE_T MDT::GetMdtRecord(const STRING& Key, MDTREC* MdtrecPtr) {
  INT x = LookupByKey(Key);
  if (x) {
    GetEntry(x, MdtrecPtr);
  } else {
    MDTREC EmptyMdtrec;
    *MdtrecPtr = EmptyMdtrec;
  }
  return x;
}

// BUGFIX #2 (continued): same unsigned-subtraction shape as above.
/// For qsort(): compares where two documents begin.
static int MdtCompareGpStarts(const void* GpRecPtr1, const void* GpRecPtr2) {
  GPTYPE a = ((GPREC*)GpRecPtr1)->GpStart;
  GPTYPE b = ((GPREC*)GpRecPtr2)->GpStart;
  if (a < b) return -1;
  if (a > b) return 1;
  return 0;
}

/// For bsearch(): compares a position with a document. 0 if it is in it.
static int MdtCompareGps(const void* GpPtr, const void* GpRecPtr) {
  if ( ( *((GPTYPE*)GpPtr) >= ((GPREC*)GpRecPtr)->GpStart ) &&
      ( *((GPTYPE*)GpPtr) <= ((GPREC*)GpRecPtr)->GpEnd ) ) {
    return 0;
  } else {
    if ( *((GPTYPE*)GpPtr) < ((GPREC*)GpRecPtr)->GpStart ) {
      return -1;
    } else {
      return 1;
    }
  }
}

void MdtFlat::SortGpIndex() {
  qsort(GpIndex, TotalEntries, sizeof(GPREC), MdtCompareGpStarts);
  GpIndexSorted = GDT_TRUE;
  Changed = GDT_TRUE;
}

SIZE_T MdtFlat::LookupByGp(const GPTYPE Gp) {
  if (TotalEntries == 0) {
    return 0;
  }
  if (GpIndexSorted == GDT_FALSE) {
    SortGpIndex();
  }
  GPREC* GpRecPtr;
#ifndef __SUNPRO_CC
  GpRecPtr = (GPREC*)bsearch(&Gp, GpIndex, TotalEntries, 
			     sizeof(GPREC), MdtCompareGps);
#else
  GpRecPtr = (GPREC*)bsearch((char*)&Gp, (char*)GpIndex, TotalEntries, 
			     sizeof(GPREC), MdtCompareGps);
#endif
  if (GpRecPtr) {
    return GpRecPtr->Index;
  } else {
    return 0;
  }
}

SIZE_T MDT::GetMdtRecord(const GPTYPE gp, MDTREC* MdtrecPtr) {
  INT x = LookupByGp(gp);
  if (x) {
    GetEntry(x, MdtrecPtr);
  } else {
    MDTREC EmptyMdtrec;
    *MdtrecPtr = EmptyMdtrec;
  }
  return x;
}

SIZE_T MDT::GetSpan(const GPTYPE Gp, MDTSPAN* Span) {
  MDTREC Rec;
  const SIZE_T x = GetMdtRecord(Gp, &Rec);
  Span->Index = x;
  Span->GlobalFileStart = Rec.GetGlobalFileStart();
  Span->LocalRecordStart = Rec.GetLocalRecordStart();
  Span->LocalRecordEnd = Rec.GetLocalRecordEnd();
  Span->Deleted = Rec.GetDeleted();
  Span->File = 0;
  return x;
}

GPTYPE MDT::GetNextGlobal() const {
  if (GetTotalEntries() == 0) {
    return 0;
  } else {
    MDTREC Mdtrec;
    GetEntry(GetTotalEntries(), &Mdtrec);
    //		return (Mdtrec.GetGlobalFileEnd() + 1);
    // return (Mdtrec.GetGlobalFileEnd() + 2); // this is what's in 1.08
    //return (Mdtrec.GetGlobalFileStart()+Mdtrec.GetLocalRecordEnd() + 2);
    return (Mdtrec.GetGlobalFileStart()+Mdtrec.GetLocalRecordEnd() + 1);
  }
}


void MDT::GetUniqueKey(STRING* StringPtr) 
{
  static INT x = getpid();
  static INT y = 1;
  CHR s[30];
  STRING S;
  if (*StringPtr != "") {
    x = StringPtr->GetInt();
  }
  // BUGFIX #7 (docs/BUG_CATALOG.md#srcmdtcxx): the two numbers side by side can
  // be those of an earlier run: 1 and 1118, or 11 and 118. Two documents then had
  // one key, so Iget showed the wrong one, and Iutil -del deleted it.
  do {
    snprintf(s, sizeof(s), "%d%d", y, x);  // BUGFIX #3: sprintf -> snprintf
    y++;
  } while (HasKey(s));
  
  *StringPtr = s;
}




void MDT::GetFilesOfType(const STRING& DocType,
			 std::set<std::string>* Names) {
  const SIZE_T Total = GetTotalEntries();
  for (SIZE_T i = 1; i <= Total; i++) {
    MDTREC Record;
    STRING Value;
    GetEntry(i, &Record);
    if (Record.GetDeleted()) continue;
    Record.GetDocumentType(&Value);
    if (!Value.CaseEquals(DocType)) continue;
    Record.GetFullFileName(&Value);
    Names->insert((const CHR*)Value);
  }
}

SIZE_T MdtFlat::GetTotalEntries() const {
  return TotalEntries;
}


void MDT::Dump() const {
  SIZE_T x;  // BUGFIX #5: was INT, compared against SIZE_T TotalEntries
  STRING s;
  MDTREC Mdtrec;
  for (x=1; x<=GetTotalEntries(); x++) {
    GetEntry(x, &Mdtrec);
    Mdtrec.GetKey(&s);
    s.Print();
    printf("\t");
    Mdtrec.GetFileName(&s);
    s.Print();
    printf("\tgs:" GPFMT "\tge:" GPFMT "\tls:" GPFMT "\tle:" GPFMT "\n",
	   GPARG(Mdtrec.GetGlobalFileStart()),
	   GPARG(Mdtrec.GetGlobalFileEnd()),
	   GPARG(Mdtrec.GetLocalRecordStart()),
	   GPARG(Mdtrec.GetLocalRecordEnd()));
  }
}

INT MdtFlat::GetChanged() const {
  return Changed;
}

void MdtFlat::FlushMDTIndexes()
{
  if ( (Changed == GDT_TRUE) && (ReadOnly == GDT_FALSE) ) {
    // Sort indices
    if (GpIndexSorted == GDT_FALSE) {
      SortGpIndex();
    }
    if (KeyIndexSorted == GDT_FALSE) {
      SortKeyIndex();
    }
    // Use same byte ordering as original files
    if (MdtWrongEndian) {
      FlipIndexBytes();
    }
    STRING Fn;
    FILE* Fp;
    // Save Gp Index
    Fn = FileStem;
    Fn += DbExtMdtGpIndex;
    Fp = fopen(Fn, "wb");
    if (!Fp) {
      perror(Fn);
      EXIT_ERROR;
    }
    else {
      fwrite((char*)GpIndex, 1, TotalEntries * sizeof(GPREC), Fp);
      fclose(Fp);
    }
   
    
    // Save Key Index
    Fn = FileStem;
    Fn += DbExtMdtKeyIndex;
    Fp = fopen(Fn, "wb");
    if (!Fp) {
      perror(Fn);
      EXIT_ERROR;
    }
    else {
      fwrite((char*)KeyIndex, 1, TotalEntries * sizeof(KEYREC), Fp);
      fclose(Fp);
    }
    
  }
}


MdtFlat::~MdtFlat() 
{

  FlushMDTIndexes();
  if (GpIndex) {
      delete [] GpIndex;
    }
  if (KeyIndex) {
    delete [] KeyIndex;
  }
 
  fclose(MdtFp);
}


// Pick the implementation that matches what is on disk (see mdt.hxx).
MDT* MDT::Open(const STRING& DbFileStem, const GDT_BOOLEAN WrongEndian) {
  STRING Fn;
  Fn = DbFileStem;
  Fn += DbExtMdtSqlite;
  FILE* Fp = fopen(Fn, "rb");
  if (Fp) {
    fclose(Fp);
    return new MdtSqlite(DbFileStem);
  }
  Fn = DbFileStem;
  Fn += DbExtMdt;
  Fp = fopen(Fn, "rb");
  if (Fp) {
    fclose(Fp);
    return new MdtFlat(DbFileStem, WrongEndian);
  }
  const char* Kind = getenv("ISEARCH_MDT");
  if (Kind && strcmp(Kind, "flat") == 0) {
    return new MdtFlat(DbFileStem, WrongEndian);
  }
  return new MdtSqlite(DbFileStem);
}


GDT_BOOLEAN MDT::Exists(const STRING& DbFileStem) {
  const CHR* Exts[] = { DbExtMdtSqlite, DbExtMdt };
  for (const CHR* Ext : Exts) {
    STRING Fn;
    Fn = DbFileStem;
    Fn += Ext;
    FILE* Fp = fopen(Fn, "rb");
    if (Fp) {
      fclose(Fp);
      return GDT_TRUE;
    }
  }
  return GDT_FALSE;
}


void MDT::DeleteFiles(const STRING& DbFileStem) {
  const CHR* Exts[] = { DbExtMdt, DbExtMdtKeyIndex, DbExtMdtGpIndex, DbExtMdtSqlite };
  for (const CHR* Ext : Exts) {
    STRING Fn;
    Fn = DbFileStem;
    Fn += Ext;
    StrUnlink(Fn);
  }
  // SQLite's own files, left behind if a program was killed.
  const CHR* Suffixes[] = { "-wal", "-shm", "-journal" };
  for (const CHR* Suffix : Suffixes) {
    STRING Fn;
    Fn = DbFileStem;
    Fn += DbExtMdtSqlite;
    Fn += Suffix;
    StrUnlink(Fn);
  }
}
