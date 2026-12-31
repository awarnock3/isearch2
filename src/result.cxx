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
File:		result.cxx
Version:	1.00
Description:	Class RESULT - Search Result
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/
// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include <stdio.h>
#include "result.hxx"


RESULT::RESULT() {
  // BUGFIX #1: DbNum/RecordStart/RecordEnd/Score/MyMdt are all
  // primitive or pointer members with no in-class initializer, and
  // none of them used to be set here -- unlike the STRING members
  // (Key/DocumentType/PathName/FileName), which self-initialize to
  // empty via STRING's own default constructor, a default-constructed
  // RESULT left these five as indeterminate values until a caller
  // happened to Set every one of them explicitly.
  DbNum = 0;
  RecordStart = 0;
  RecordEnd = 0;
  Score = 0.0;
  MyMdt = 0;
#ifdef DO_HIGHLIGHTING
  HitTable = new FCT();
#endif
}


RESULT&
RESULT::operator=(const RESULT& OtherResult) {
  Key = OtherResult.Key;
  DocumentType = OtherResult.DocumentType;
  PathName = OtherResult.PathName;
  FileName = OtherResult.FileName;
  RecordStart = OtherResult.RecordStart;
  RecordEnd = OtherResult.RecordEnd;
  Score = OtherResult.Score;
  DbNum = OtherResult.DbNum; // Added for virtual databases
  // BUGFIX #2: MyMdt was never copied here, so after `a = b;`, a's
  // GetMdt() kept returning whatever MyMdt a already had (indeterminate
  // before BUGFIX #1, or just stale) instead of b's -- silently
  // pointing GetRecordData()/highlighting at the wrong virtual
  // database, or an invalid one.
  MyMdt = OtherResult.MyMdt;
#ifdef DO_HIGHLIGHTING
  *HitTable = *(OtherResult.HitTable);
  HitTable->SortByFc();
#endif
  return *this;
}


void 
RESULT::SetKey(const STRING& NewKey) {
  Key = NewKey;
}


void 
RESULT::GetVKey(STRING* StringBuffer) const {
  CHR DBkey[32];
  if (DbNum > 0) {
    snprintf(DBkey, sizeof(DBkey), "%d:", DbNum);
  } else {
    DBkey[0] = '\0';
  }
  *StringBuffer = DBkey;
  StringBuffer->Cat(Key);
}


void 
RESULT::GetKey(STRING* StringBuffer) const {
  *StringBuffer = Key;
}


void 
RESULT::SetDocumentType(const STRING& NewDocumentType) {
  DocumentType = NewDocumentType;
}


void 
RESULT::GetDocumentType(STRING* StringBuffer) const {
  *StringBuffer = DocumentType;
}


void 
RESULT::SetPathName(const STRING& NewPathName) {
  PathName = NewPathName;
}


void 
RESULT::GetPathName(STRING* StringBuffer) const {
  *StringBuffer = PathName;
}


void 
RESULT::SetFileName(const STRING& NewFileName) {
  FileName = NewFileName;
}


void 
RESULT::GetFileName(STRING* StringBuffer) const {
  *StringBuffer = FileName;
}


void 
RESULT::GetFullFileName(STRING* StringBuffer) const {
  *StringBuffer = PathName;
	StringBuffer->Cat(FileName);
}


void 
RESULT::SetRecordStart(const GPTYPE NewRecordStart) {
  RecordStart = NewRecordStart;
}


GPTYPE 
RESULT::GetRecordStart() const {
  return RecordStart;
}


void 
RESULT::SetRecordEnd(const GPTYPE NewRecordEnd) {
  RecordEnd = NewRecordEnd;
}


GPTYPE 
RESULT::GetRecordEnd() const {
  return RecordEnd;
}


void 
RESULT::SetScore(const DOUBLE NewScore) {
  Score = NewScore;
}


DOUBLE 
RESULT::GetScore() const {
  return Score;
}


void 
RESULT::SetDbNum(const INT NewDbNum) {
  DbNum = NewDbNum;
}


INT 
RESULT::GetDbNum() const {
  return DbNum;
}


#ifdef DO_HIGHLIGHTING
void 
RESULT::SetHitTable(const FCT& NewHitTable) {
  *HitTable = NewHitTable;
  HitTable->SortByFc();
}


void 
RESULT::GetHitTable(PFCT HitTableBuffer) const {
  *HitTableBuffer = *HitTable;
}
#endif


void 
RESULT::SetMdt(MDT& NewMdt) {
  MyMdt = &NewMdt;
}


MDT*
RESULT::GetMdt() const {
  return MyMdt;
}


LONG 
RESULT::GetRecordSize() const {
  return (RecordEnd - RecordStart + 1);
}


void 
RESULT::GetRecordData(STRING* StringBuffer) const {
  *StringBuffer = "";
  STRING fn;
  GetFullFileName(&fn);
  PFILE fp = fopen(fn, "rb");
  // BUGFIX #4 (docs/BUG_CATALOG.md#srcresultcxx): this ended the program. One
  // file that was deleted after it was indexed cut off the list of results.
  if (!fp) {
    perror(fn);
  } else {
    // BUGFIX #3: rs/re/size were INT (signed 32-bit), narrowed from
    // GPTYPE (unsigned 32-bit) RecordStart/RecordEnd -- an offset past
    // INT_MAX (~2GB into a large indexed corpus) would go negative,
    // breaking both the fseek() offset and the read size. Same
    // GPTYPE-narrowed-to-INT category already found (not yet fixed,
    // pending its own turn) in FC::Write()/Read(); see
    // docs/BUG_CATALOG.md#srcfchxx. GetRecordSize() already returns
    // the correctly-widened LONG; reused here instead of recomputing
    // narrowed.
    GPTYPE rs = GetRecordStart();
    LONG size = GetRecordSize();
    Fseek64(fp, (FOFF)rs, SEEK_SET);
    PCHR p = new CHR[size+1];
    p[fread(p, 1, size, fp)] = '\0';
    fclose(fp);
    *StringBuffer = p;
    delete [] p;
  }
}


GDT_BOOLEAN
RESULT::HasFile() const {
  STRING fn;
  GetFullFileName(&fn);
  PFILE fp = fopen(fn, "rb");
  if (!fp) return GDT_FALSE;
  fclose(fp);
  return GDT_TRUE;
}


void
RESULT::GetHighlightedRecord(const STRING& BeforeTerm,
			     const STRING& AfterTerm,
			     STRING* StringBuffer) const {
#ifdef DO_HIGHLIGHTING
  GetRecordData(StringBuffer);
  INT z = HitTable->GetTotalEntries();
  INT x;
  FC Fc;
  for (x=z; x>=1; x--) {	// process terms backwards
	HitTable->GetEntry(x, &Fc);
        StringBuffer->Insert(Fc.GetFieldEnd() + 2, AfterTerm);
        StringBuffer->Insert(Fc.GetFieldStart() + 1, BeforeTerm);
  }
#else
  // Without DO_HIGHLIGHTING (not defined anywhere in this build) there is
  // nothing to mark, so hand back the record itself. Returning nothing
  // left callers, USPAT::Present() among them, with an empty record.
  (void)BeforeTerm;
  (void)AfterTerm;
  GetRecordData(StringBuffer);
#endif
}


RESULT::~RESULT() {
#ifdef DO_HIGHLIGHTING
	delete HitTable;
#endif
}
