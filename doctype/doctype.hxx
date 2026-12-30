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
File:		doctype.hxx
Version:	1.00
Description:	Class DOCTYPE - Document Type
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef DOCTYPE_HXX
#define DOCTYPE_HXX

#include "defs.hxx"
#include "idbobj.hxx"
#include "result.hxx"
#include "squery.hxx"
#include "rset.hxx"
#include "registry.hxx"

// Base class for every document-type parser (see doctype/*.cxx for the
// ~60 concrete formats: HTML, MARC, GILS, etc.). Db is a non-owning
// back-pointer to the parent IDBOBJ, set once at construction. Most
// methods here are deliberately no-op defaults (bodies inlined as
// `{}`), meant to be overridden per format; parameter names are kept
// on those even though unused, for self-documentation of the interface
// each override implements.
class DOCTYPE {
public:
  /// Keeps DbParent, the database that this document type works for.
  DOCTYPE(IDBOBJ* DbParent);
  /// Called once before the files of a database are read. Does nothing
  /// here.
  virtual void   BeforeIndexing() {};
  /// Called before indexing on the document type of the whole database, so
  /// that it can read the types of its fields. Does nothing here.
  virtual void   LoadFieldTable() {};
  /// Called for each file or record to index, so that the document type can
  /// add its fields to the database. Does nothing here.
  virtual void   AddFieldDefs() {};
  /// Splits a file into records and gives each one to
  /// IDBOBJ::DocTypeAddRecord(). Here the whole file is one record.
  virtual void   ParseRecords(const RECORD& FileRecord);
  /// This method called during indexing to build GP list for document.
  /// Returns the number of GPs written to GpBuffer, or (GPTYPE)-1 if
  /// GpBuffer (GpLength entries) filled up before the document did --
  /// callers (see INDEX::BuildGpList, src/index.cxx) check for that
  /// sentinel and flush/stop rather than treating it as a valid count.
  virtual GPTYPE ParseWords(CHR* DataBuffer, INT DataLength,
			    INT DataOffset, GPTYPE* GpBuffer,
			    INT GpLength);
  //	virtual void SelectRegions(const RECORD& Document, FCT* FctPtr);
  /// Lowercases DataBuffer in place, turning non-alphanumeric bytes
  /// into spaces. Writes a '\0' at data[length] to terminate the
  /// result as a C string -- callers must size data with at least
  /// length+1 bytes of capacity.
  virtual void   ReplaceWithSpace(PCHR data, INT length);
  /// Finds the pieces of a record that stand for other text, in their order,
  /// so that the FTS5 engine can index that text. ReplaceWithSpace() has to
  /// take them out for the other engine. Finds none here.
  virtual void   FindEscapes(const CHR* Text, const INT Length,
			     std::vector<TEXTESCAPE>* Escapes) {};
  /// Finds the fields of a record and adds them, with their places, to its
  /// field table. Does nothing here.
  virtual void   ParseFields(RECORD* NewRecordPtr) {};
  /// Reads a date field as an interval, for searches by date. Does nothing
  /// here.
  virtual void   ParseDate(const CHR *Buffer, DOUBLE* fStart, 
			   DOUBLE* fEnd) {};
  /// The same, from a STRING.
  virtual void   ParseDate(const STRING& Buffer, DOUBLE* fStart, 
			   DOUBLE* fEnd) {};
  /// Reads a field with a range of dates. Does nothing here.
  virtual void   ParseDateRange(const CHR *Buffer, DOUBLE* fStart, 
				DOUBLE* fEnd) {};
  /// The same, from a STRING.
  virtual void   ParseDateRange(const STRING& Buffer, DOUBLE* fStart, 
				DOUBLE* fEnd) {};
  /// Reads a field with a range of numbers. Does nothing here.
  virtual void   ParseRange(const CHR *Buffer, DOUBLE* fStart, 
				DOUBLE* fEnd) {};
  /// The same, from a STRING.
  virtual void   ParseRange(const STRING& Buffer, DOUBLE* fStart, 
				DOUBLE* fEnd) {};
  /// Reads a numeric field. Returns 0 if it is not a number.
  virtual DOUBLE ParseNumeric(const CHR *Buffer);
  /// Reads the corners of a polygon on the map into Vertices. Returns how
  /// many pairs there are, which is 0 here.
  virtual INT    ParseGPoly(const CHR *Buffer, DOUBLE Vertices[]) { return 0; }
  /// The value of a computed field, from the text of FieldName. Returns 0
  /// here.
  virtual DOUBLE ParseComputed(const STRING& FieldName, const CHR *Buffer) 
    {return 0.0;}
  //  virtual void GetMetadata(const RECORD& record, const STRING&
  //			   mdType, STRING* buffer);
  /// Metadata of a record in the scheme mdType: a copy of defaults, to
  /// which this adds the title and the place of the record. The caller
  /// deletes it.
  virtual REGISTRY* GetMetadata(const RECORD& record, const STRING&
			   mdType, const REGISTRY* defaults);
  /// Called once after all documents are indexed. Does nothing here.
  virtual void   AfterIndexing() {};
  /// May change a query before the search. Does nothing here.
  virtual void   BeforeSearching(SQUERY* SearchQueryPtr) {};
  /// May change or replace the results of a search. Here they stay as they
  /// are.
  virtual PIRSET AfterSearching(IRSET* ResultSetPtr) { return ResultSetPtr;};
  /// Called before a set of results is shown. Does nothing here.
  virtual void   BeforeRset(const STRING& RecordSyntax) {};
  /// Called after a set of results was shown. Does nothing here.
  virtual void   AfterRset(const STRING& RecordSyntax) {};
  /// Writes one element set of a record to StringBufferPtr: F is the whole
  /// record, B a short form (see PresentBriefDefault()), and any other name
  /// the field of that name.
  virtual void   Present(const RESULT& ResultRecord, 
			 const STRING& ElementSet,
			 STRING* StringBufferPtr);
  /// The same for a record syntax, such as HTML. For HTML, the text goes
  /// through HtmlText(), unless HasMarkup() is true.
  virtual void   Present(const RESULT& ResultRecord, 
			 const STRING& ElementSet,
			 const STRING& RecordSyntax, 
			 STRING* StringBufferPtr);
  /// The same. If HighlightTerms is true, the words of the query are marked
  /// in the full record, for HTML and plain text.
  virtual void   Present(const RESULT& ResultRecord, 
			 const STRING& ElementSet,
			 const STRING& RecordSyntax,
			 GDT_BOOLEAN HighlightTerms,
			 STRING* StringBufferPtr);
  /// Whether the text of the documents is HTML or SGML, which a browser gets as
  /// it is.
  virtual GDT_BOOLEAN HasMarkup() const { return GDT_FALSE; }
  /// Every doctype has a B (brief) and an S (summary) element set.  If
  /// Present() produced nothing for one of them, this supplies it: B is a
  /// title-like field or else the file name; S is every parsed field, or
  /// the whole record when there are none.  IDB::Present() calls it.
  virtual void   FillMissingElement(const RESULT& ResultRecord,
			 const STRING& ElementSet,
			 STRING* StringBufferPtr);
  /// Whether it makes sense to offer Field for searching. Always true here.
  virtual GDT_BOOLEAN UsefulSearchField(const STRING& Field) 
                         { return GDT_TRUE;} ;
  /// Nothing to free: the database is not the document type's own.
  virtual ~DOCTYPE();
	
protected:
  /// The short form of a record: its TITLE, SUBJECT or HEADLINE, whichever
  /// is found first, or else the name of its file.
  void PresentBriefDefault(const RESULT& ResultRecord, STRING* StringBufferPtr);
  IDBOBJ* Db;
	
};

typedef DOCTYPE* PDOCTYPE;

#endif
