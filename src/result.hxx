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
File:		result.hxx
Version:	1.00
Description:	Class RESULT - Search Result
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef RESULT_HXX
#define RESULT_HXX

#include <stdlib.h>
#include <math.h>

#include "defs.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "attr.hxx"
#include "attrlist.hxx"
#include "mdtrec.hxx"
#include "mdt.hxx"
#include "dfd.hxx"
#include "dfdt.hxx"
#include "fc.hxx"

#ifdef DO_HIGHLIGHTING
#include "fct.hxx"
#endif

// One search hit: the source document's key/doctype/path/file name,
// its [RecordStart,RecordEnd] byte span within that file, a relevance
// Score, and (for virtual databases) which DbNum/MDT it came from. Not
// self-sufficient for reading the record back -- GetRecordData() reads
// PathName+FileName directly off disk using RecordStart/RecordEnd, not
// through MyMdt.
class RESULT {
public:
  /// A result for no document yet.
  RESULT();
  /// Deep-copies every field, including MyMdt; safe under
  /// self-assignment.
  RESULT& operator=(const RESULT& OtherResult);
  /// Sets the key of the document.
  void SetKey(const STRING& NewKey);
  /// Key prefixed with "DbNum:" when DbNum > 0 (virtual-database
  /// results), or just Key otherwise.
  void GetVKey(STRING* StringBuffer) const;
  /// The key of the document.
  void GetKey(STRING* StringBuffer) const;
  /// Sets the document type.
  void SetDocumentType(const STRING& NewDocumentType);
  /// The document type.
  void GetDocumentType(STRING* StringBuffer) const;
  /// Sets the folder that the file is in.
  void SetPathName(const STRING& NewPathName);
  /// The folder that the file is in.
  void GetPathName(STRING* StringBuffer) const;
  /// Sets the name of the file.
  void SetFileName(const STRING& NewFileName);
  /// The name of the file, without its folder.
  void GetFileName(STRING* StringBuffer) const;
  /// PathName immediately followed by FileName, concatenated.
  void GetFullFileName(STRING* StringBuffer) const;
  /// Sets where the document begins in its file, in bytes from 0.
  void SetRecordStart(const GPTYPE NewRecordStart);
  /// Where the document begins in its file, in bytes from 0.
  GPTYPE GetRecordStart() const;
  /// Sets where the document ends in its file: the place of its last byte.
  void SetRecordEnd(const GPTYPE NewRecordEnd);
  /// The place of the last byte of the document in its file.
  GPTYPE GetRecordEnd() const;
  /// Sets the score.
  void SetScore(const DOUBLE NewScore);
  /// The score, as the search has worked it out. RSET::GetScaledScore()
  /// puts it on a scale.
  DOUBLE GetScore() const;
#ifdef DO_HIGHLIGHTING
  void SetHitTable(const FCT& NewHitTable);
  void GetHitTable(PFCT HitTableBuffer) const;
#endif
  /// The length of the document in bytes.
  LONG GetRecordSize() const;
  /// Whether the file of the document can be read. It can have been deleted.
  GDT_BOOLEAN HasFile() const;
  /// The text of the document, read from its file. Empty, with a message, if
  /// the file cannot be opened.
  void GetRecordData(STRING* StringBuffer) const;
  /// Only implemented when DO_HIGHLIGHTING is defined (it isn't
  /// anywhere in this build); a no-op otherwise.
  void GetHighlightedRecord(const STRING& BeforeTerm,
			    const STRING& AfterTerm,
			    STRING* Buffer) const;
  /// Sets which database of a virtual one the document is from.
  void SetDbNum(const INT NewDbNum); // Added for virtual databases
  /// Which database of a virtual one the document is from.
  INT  GetDbNum() const; // Added for virtual databases
  /// Saves a reference to NewMdt (not a copy or an owned pointer).
  void SetMdt(MDT& NewMdt);
  /// The table of documents that the document is in.
  MDT* GetMdt() const;
  /// Frees the places of the words found, if they were compiled in.
  ~RESULT();
private:
  INT DbNum; // Added for virtual databases
  STRING Key;
  STRING DocumentType;
  STRING PathName;
  STRING FileName;
  GPTYPE RecordStart;
  GPTYPE RecordEnd;
  DOUBLE Score;
  MDT*   MyMdt; // Save the MDT pointer so we can retrieve the headline
                // from the right virtual database
#ifdef DO_HIGHLIGHTING
  PFCT HitTable;
#endif
};

typedef RESULT* PRESULT;

#endif
