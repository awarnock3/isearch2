// $Id: doctype.cxx,v 1.13 2000/02/04 22:50:08 cnidr Exp $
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
File:		doctype.cxx
Version:	1.02
$Revision: 1.13 $
Description:	Class DOCTYPE - Document Type
Author:		Nassib Nassar, nrn@cnidr.org
Modifications:  Archie Warnock (warnock@clark.net)
@@@*/
// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include <string.h>
#include <ctype.h>
#include "isearch.hxx"
#include "doctype.hxx"

DOCTYPE::DOCTYPE(IDBOBJ* DbParent) {
	Db = DbParent;
}


void 
DOCTYPE::ParseRecords(const RECORD& FileRecord) {
	Db->DocTypeAddRecord(FileRecord);
}


void
DOCTYPE::ReplaceWithSpace(PCHR data, INT length)
{
  PCHR    p;
  const CHARTABLE& Chars = CharTable();
  
  for (p = data; p < (data + length); p++) 
    *p = (CHR)Chars.Clean[(UCHR)*p];
  *p = '\0';                      // Add a NULL to terminate the record
}


GPTYPE 
DOCTYPE::ParseWords(
		    //@ManMemo: Pointer to document text buffer.
		    CHR* DataBuffer,
		    //@ManMemo: Length of document text buffer in # of characters.
		    INT DataLength,
		    //@ManMemo: Offset that must be added to all GP positions because GP space is shared with other documents.
		    INT DataOffset,
		    //@ManMemo: Pointer to document (word-beginning) GP buffer.
		    GPTYPE* GpBuffer,
		    //@ManMemo: Length of document GP buffer in # of GPTYPE elements, i.e. sizeof(GPTYPE).
		    INT GpLength
		    ) 
{     // This code began life as INDEX::BuildGpList().
  INT GpListSize = 0;
  INT Position = 0;
  while (Position < DataLength) {
    while ( (Position < DataLength) &&
	   (!IsAlnum(DataBuffer[Position])) ) {
      //	   (!isalnum(DataBuffer[Position])) ) {
      Position++;
    }
    if ( (Position < DataLength) &&
	(!(Db->IsStopWord(DataBuffer + Position,
			  DataLength - Position))) ) {
      if (GpListSize >= GpLength) {
	// BUGFIX #1: exit()ing here aborted the entire Iindex process,
	// losing all indexing progress, the moment a single document
	// had more matched terms than fit in the current GP buffer.
	// The caller already expects to recover from exactly this:
	// INDEX::BuildGpList() (src/index.cxx) returns whatever this
	// function returns, and its own caller checks
	// `if (GpListSize == -1) { Break = GDT_TRUE; break; }` --
	// GPTYPE is unsigned, so that comparison means the caller is
	// already prepared to receive (GPTYPE)-1 as an overflow
	// sentinel and flush/stop cleanly, a path this exit() made
	// unreachable. Returning the sentinel instead lets that
	// existing recovery logic actually run.
	cout << "GpListSize >= GpLength" << endl;
	return (GPTYPE)-1;
      }
      GpBuffer[GpListSize++] = DataOffset + Position;
    }
    while ( (Position < DataLength) &&
	   (IsAlnum(DataBuffer[Position])) ) {
      //	   (isalnum(DataBuffer[Position])) ) {
      Position++;
    }
  }
  return GpListSize;
}     // Return # of GPs added to GpBuffer


DOUBLE 
DOCTYPE::ParseNumeric(const CHR *Buffer){
  STRING Hold;
  Hold = Buffer;
  if (Hold.IsNumber())
    return(Hold.GetFloat());
  else
    return 0;
}


void
DOCTYPE::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		 STRING* StringBufferPtr) {
  // BUGFIX #2: FieldName was declared but never used (dead leftover
  // from the commented-out older implementation below), and Status
  // was assigned but never checked. *StringBufferPtr is already reset
  // to "" just below, matching what the old code's `if (Status) ...
  // else *StringBufferPtr = "";` did on failure, so discarding
  // GetFieldData()'s return here doesn't change behavior -- just
  // removes the dead variables and the resulting
  // -Wunused-but-set-variable warning.
  *StringBufferPtr = "";
  if (ElementSet.Equals("F")) {
    ResultRecord.GetRecordData(StringBufferPtr);
    return;
  } else if (ElementSet.Equals("B")) {
    PresentBriefDefault(ResultRecord, StringBufferPtr);
  } else {
    Db->GetFieldData(ResultRecord, ElementSet, StringBufferPtr);
  }
/*
  *StringBufferPtr = "";
  if (ElementSet.Equals("F")) {
    ResultRecord.GetRecordData(StringBufferPtr);
    return;
  }
  if (Db->DfdtGetTotalEntries() == 0) {
    return;
  }
  STRING FieldName;
  if (ElementSet.Equals("B")) {
    DFD Dfd;
    Db->DfdtGetEntry(1, &Dfd);
    Dfd.GetFieldName(&FieldName);
  } else {
    FieldName = ElementSet;
  }
  STRLIST Strlist;
  GDT_BOOLEAN Status;
  Status = Db->GetFieldData(ResultRecord, FieldName, &Strlist);
  if (Status)
    Strlist.Join("\n", StringBufferPtr);
  else
    *StringBufferPtr = "";
*/
}


void 
DOCTYPE::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		 const STRING& RecordSyntax, STRING* StringBufferPtr) {
  Present(ResultRecord, ElementSet, StringBufferPtr);
  // BUGFIX #3 (docs/BUG_CATALOG.md#doctypedoctypecxx): plain text was sent to
  // the browser as it was, so a mail with a script in it was a danger.
  if (RecordSyntax.Equals(HtmlRecordSyntax) && !HasMarkup())
    *StringBufferPtr = HtmlText(*StringBufferPtr);
}


void 
DOCTYPE::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		 const STRING& RecordSyntax, GDT_BOOLEAN HighlightTerms,
		 STRING* StringBufferPtr) {
  if ( (HighlightTerms) && (ElementSet ^= "F") ) {
    if (RecordSyntax == HtmlRecordSyntax && HasMarkup()) {
      ResultRecord.GetHighlightedRecord("<B>", "</B>", StringBufferPtr);
    }
    else if (RecordSyntax == SutrsRecordSyntax) {
      ResultRecord.GetHighlightedRecord("***", "***", StringBufferPtr);
    } else {
      Present(ResultRecord, ElementSet, RecordSyntax, StringBufferPtr);
    }
  } else {
    Present(ResultRecord, ElementSet, RecordSyntax, StringBufferPtr);
  }
}


DOCTYPE::~DOCTYPE() {
}


REGISTRY* 
DOCTYPE::GetMetadata(const RECORD& record, const STRING&
		     mdType, const REGISTRY* defaults) {
  REGISTRY* meta = defaults->clone();
  RESULT result;
  STRING s;
  record.GetKey(&s);
  result.SetKey(s);
  record.GetPathName(&s);
  result.SetPathName(s);
  record.GetFileName(&s);
  result.SetFileName(s);
  record.GetDocumentType(&s);
  result.SetDocumentType(s);
  result.SetRecordStart(record.GetRecordStart());
  result.SetRecordEnd(record.GetRecordEnd());

  STRLIST position, value;
	
  // add the title
       Present(result, "title", &s);
  position.AddEntry("locator");
  position.AddEntry("title");
  value.AddEntry(s);
  meta->SetData(position, value);

  return meta;
}



// A title-like field if the record has one, otherwise the file name.
void
DOCTYPE::PresentBriefDefault(const RESULT& ResultRecord,
			     STRING* StringBufferPtr) {
  static const char* const TitleFields[] = {"TITLE", "SUBJECT", "HEADLINE"};
  for (const char* Name : TitleFields) {
    STRING Value;
    if (Db->GetFieldData(ResultRecord, STRING(Name), &Value) &&
	Value.GetLength() > 0) {
      // A file with many documents in it can have thousands of titles.
      const STRINGINDEX Most = 1000;
      if (Value.GetLength() > Most) {
	// Not in the middle of a word, nor of a letter in UTF-8.
	STRINGINDEX End = Most;
	while (End > 1 && ((UCHR)Value.GetChr(End + 1) & 0xC0) == 0x80) End--;
	Value.EraseAfter(End);
	const STRINGINDEX Blank = Value.SearchReverse(' ');
	if (Blank > 1) Value.EraseAfter(Blank - 1);
	Value.Cat("...");
      }
      *StringBufferPtr = Value;
      return;
    }
  }
  STRING PathName;
  ResultRecord.GetPathName(&PathName);
  ResultRecord.GetFileName(StringBufferPtr);
  OriginalFile(&PathName, StringBufferPtr);
}


void
DOCTYPE::FillMissingElement(const RESULT& ResultRecord,
			    const STRING& ElementSet,
			    STRING* StringBufferPtr) {
  if (StringBufferPtr->GetLength() > 0) {
    return;
  }
  if (ElementSet.Equals("B")) {
    PresentBriefDefault(ResultRecord, StringBufferPtr);
  } else if (ElementSet.Equals("S")) {
    const INT Total = Db->DfdtGetTotalEntries();
    for (INT i = 1; i <= Total; i++) {
      DFD Dfd;
      STRING Name, Value;
      Db->DfdtGetEntry(i, &Dfd);
      Dfd.GetFieldName(&Name);
      if (Db->GetFieldData(ResultRecord, Name, &Value) &&
	  Value.GetLength() > 0) {
	StringBufferPtr->Cat(Name);
	StringBufferPtr->Cat(": ");
	StringBufferPtr->Cat(Value);
	StringBufferPtr->Cat("\n");
      }
    }
    if (StringBufferPtr->GetLength() == 0) {
      ResultRecord.GetRecordData(StringBufferPtr);
    }
  }
}
