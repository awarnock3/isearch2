/* $Id: idbobj.hxx,v 1.11 2000/02/04 23:21:40 cnidr Exp $ */
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery
and Retrieval, 1994.

Permission to use, copy, modify, distribute, and sell this software and
its documentation, in whole or in part, for any purpose is hereby
granted without fee, provided that

1. The above copyright notice and this permission notice appear in all
copies of the software and related documentation. Notices of copyright
and/or attribution which appear at the beginning of any file included in
this distribution must remain intact.

2. Users of this software agree to make their best efforts (a) to return
to MCNC any improvements or extensions that they make, so that these may
be included in future releases; and (b) to inform MCNC/CNIDR of
noteworthy uses of this software.

3. The names of MCNC and Clearinghouse for Networked Information
Discovery and Retrieval may not be used in any advertising or publicity
relating to the software without the specific, prior written permission
of MCNC/CNIDR.

THE SOFTWARE IS PROVIDED "AS-IS" AND WITHOUT WARRANTY OF ANY KIND,
EXPRESS, IMPLIED OR OTHERWISE, INCLUDING WITHOUT LIMITATION, ANY
WARRANTY OF MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.

IN NO EVENT SHALL MCNC/CNIDR BE LIABLE FOR ANY SPECIAL, INCIDENTAL,
INDIRECT OR CONSEQUENTIAL DAMAGES OF ANY KIND, OR ANY DAMAGES WHATSOEVER
RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER OR NOT ADVISED OF
THE POSSIBILITY OF DAMAGE, AND ON ANY THEORY OF LIABILITY, ARISING OUT
OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
************************************************************************/

/*@@@
File:		idbobj.hxx
Version:	1.00
$Revision: 1.11 $
Description:	Class IDBOBJ: Database object virtual class
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/
// ISEARCH2-CLEANUP: processed 2026-08-06
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef IDBOBJ_HXX
#define IDBOBJ_HXX

// BUGFIX #1: these were all commented out, leaving every type below
// undeclared unless an includer happened to pull them in first; see
// docs/BUG_CATALOG.md#srcidbobjhxx. dtreg.hxx isn't restored: nothing
// in this header actually names DTREG.
#include "defs.hxx"
#include "string.hxx"
#include "mdt.hxx"
#include "dfdt.hxx"
#include "dfd.hxx"
#include "result.hxx"
#include "strlist.hxx"
#include "record.hxx"
#include "hash.hxx"

/// A piece of a document that stands for other text, such as "\u00e9" in JSON
/// for an accented letter. Start and Length are in bytes, and Text is UTF-8.
/// Text is never longer than the piece, in which a byte that is no UTF-8 counts
/// as two.
struct TEXTESCAPE {
  INT         Start, Length;
  std::string Text;
};


// Abstract interface for a database object: the contract INDEX, IRSET,
// NUMERICFLDMGR, MERGEUNIT, and FILEMAP all program against instead of
// depending on the concrete IDB directly. Most methods default to
// inert no-ops (empty body, GDT_FALSE, or a null/0 return) so a
// subclass only needs to override what it actually uses; DfdtAddEntry,
// IsStopWord, and ParseWords are the exceptions, declared pure virtual
// because every real subclass needs them. FieldTypes/FileNames (HASH
// members) are shared, concrete state, not overridable behavior.
class IDBOBJ {
  friend class INDEX;
  friend class FTSINDEX;
  friend class IRSET;
  friend class NUMERICFLDMGR;
  friend class MERGEUNIT;
  friend class FILEMAP;

public:
  /// Nothing to set up.
  IDBOBJ() { };
  /// Nothing to free.
  virtual ~IDBOBJ() { };
  /// How many bytes of memory indexing may use for text.
  virtual UINT4       GetIndexingMemory() const { return 0; };
  /// Adds a field to the field table of the database.
  virtual void        DfdtAddEntry(const DFD& NewDfd) = 0;
  /// Copies field number Index, from 1, to DfdRecord.
  virtual void        DfdtGetEntry(const INT Index, DFD *DfdRecord) const { };
  /// The number of fields in the database.
  virtual INT         DfdtGetTotalEntries() const { return 0; };
  /// The name of the file that holds the places of a field.
  virtual void        DfdtGetFileName(const STRING& FieldName, 
				      STRING *StringBuffer) const { };
  /// Copies the text of a field of one result to StringBuffer; FieldType
  /// says how to read it. Returns whether the field is there.
  virtual GDT_BOOLEAN GetFieldData(const RESULT& ResultRecord, 
				   const STRING& FieldName, 
				   const STRING& FieldType, 
				   STRING* StringBuffer) const 
    { return GDT_FALSE; };
  /// The same for a text field. If the field occurs more than once, the
  /// texts are joined.
  virtual GDT_BOOLEAN GetFieldData(const RESULT& ResultRecord, 
				   const STRING& FieldName,
				   STRING *StringBuffer) const
    { return GDT_FALSE; };
  /// The same, with each occurrence of the field as an entry of a list.
  virtual GDT_BOOLEAN GetFieldData(const RESULT& ResultRecord, 
				   const STRING& FieldName, 
				   STRLIST* StrlistBuffer) const 
    { return GDT_FALSE; };
  /// The same for a numeric field.
  virtual GDT_BOOLEAN GetFieldData(const RESULT& ResultRecord, 
				   const STRING& FieldName, 
				   DOUBLE* Buffer) const 
    { return GDT_FALSE; };
  /// The options for document types, given with Iindex -o.
  virtual void        GetDocTypeOptions(STRLIST *StringListBuffer) const { };
  //	virtual PDOCTYPE GetDocTypePtr(const STRING& DocType) const { };
  
  /// Makes the name of a database file: the name of the database with
  /// Suffix.
  virtual void        ComposeDbFn(STRING *StringBuffer, 
				  const CHR *Suffix) const { };
  /// Adds a record to the queue for indexing. Document types call it from
  /// DOCTYPE::ParseRecords().
  virtual void        DocTypeAddRecord(const RECORD& NewRecord) { };
  /// Opens a file, or reuses it if it is still open. See FC, the file
  /// cache.
  virtual FILE       *ffopen(const STRING& FileName, const CHR *Type) 
    { return 0; };
  /// Closes a file that ffopen() opened. It may stay open for the next
  /// time.
  virtual INT         ffclose(FILE *FilePointer) { return 0; };
  // BUGFIX #2: these "must-override" stubs used to fclose(stdout) and
  // fclose(stderr) and then return normally, silently breaking every
  // later write to either stream for the rest of the process instead
  // of actually stopping it. Confirmed real with a standalone repro: a
  // minimal IDBOBJ subclass that doesn't override GpFwrite, calling
  // it, then a plain fprintf(stdout,...) -- the follow-up write
  // failed (and its own output vanished, since stdout was already
  // closed). Fixed to abort(), matching this tree's existing
  // must-not-happen convention (see panic() in src/common.cxx). See
  // docs/BUG_CATALOG.md#srcidbobjhxx.
  /// Writes global positions (GPTYPE) to a file. Every class that indexes
  /// has to replace this; calling this one ends the program.
  virtual SIZE_T      GpFwrite(GPTYPE* Ptr, SIZE_T Size, SIZE_T NumElements,
			       FILE* Stream) const {
    fprintf(stderr, "Bad call to IDBOBJ::GpFwrite()\n");
    abort();
  };
  /// Reads global positions from a file, as GpFwrite() has written them.
  /// Calling this one ends the program.
  virtual SIZE_T      GpFread(GPTYPE* Ptr, SIZE_T Size, SIZE_T NumElements,
			      FILE* Stream) const {
    fprintf(stderr, "Bad call to IDBOBJ::GpFread()\n");
    abort();
  };
  //	void GetDbFileStem(PSTRING StringBuffer) const { };
  /// The path and name of the database, without a suffix.
  virtual void        GetDbFileStem(STRING *StringBuffer) const { };
  /// Whether the word at WordStart, of at most WordMaximum bytes, is too
  /// common to be searched for. Returns its length, or 0 if it is not.
  virtual INT         IsStopWord(CHR* WordStart, INT WordMaximum) const = 0;

  //STRLIST FieldTypes;
  HASH FieldTypes;
  HASH FileNames;
  
protected:
  /// Called with the progress of indexing. StatusMessage is one of the
  /// IndexingStatus constants. Does nothing here.
  virtual void        IndexingStatus(const INT StatusMessage,
				     const STRING *FileName, 
				     const INT WordCount) const { };
private:
  /// The document table of the database.
  virtual MDT        *GetMainMdt() { return 0; };
  /// The field table of the database.
  virtual DFDT       *GetMainDfdt() { return 0; };
  /// Prepares text for indexing as the document type of the record wants
  /// it. See DOCTYPE::ReplaceWithSpace().
  virtual void        ReplaceWithSpace(RECORD *Record, PCHR data, 
				       INT length){};
  /// Finds the pieces of a record that stand for other text. See
  /// DOCTYPE::FindEscapes().
  virtual void        FindEscapes(const RECORD& Record, const CHR* Text,
				  const INT Length,
				  std::vector<TEXTESCAPE>* Escapes) { };
  /// Finds the fields of a record with its document type. See
  /// DOCTYPE::ParseFields().
  virtual void        ParseFields(RECORD *Record) { };
  /// Finds the words of a text with the document type Doctype. See
  /// DOCTYPE::ParseWords().
  virtual GPTYPE      ParseWords(const STRING& Doctype, CHR* DataBuffer, 
				 INT DataLength, INT DataOffset, 
				 GPTYPE* GpBuffer, INT GpLength) = 0;
  //	virtual void SelectRegions(const RECORD& Record, FCT* RegionsPtr) const { };
};

typedef IDBOBJ* PIDBOBJ;

#endif
