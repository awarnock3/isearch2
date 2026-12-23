/* $Id: index.hxx,v 1.20 1999/04/22 18:19:53 cnidr Exp $ */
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
File:		index.hxx
Version:	1.01
$Revision: 1.20 $
Description:	Class INDEX
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef INDEX_HXX
#define INDEX_HXX

#include <memory>
#include <vector>
#include "defs.hxx"
#include "idbobj.hxx"
#include "string.hxx"
#include "mdt.hxx"
#include "squery.hxx"
#include "rset.hxx"
#include "irset.hxx"
#include "rcache.hxx"
#include "intlist.hxx"
#include "date.hxx"
#include "thesaurus.hxx"

// Not self-contained without this: DocTypePtr below is only ever used
// as an opaque pointer here (the full definition comes from
// doctype/doctype.hxx via dtreg.hxx, included by every real translation
// unit before this header). Forward-declaring it is not a signature
// change -- just what lets this header compile standalone, e.g. for
// tests/src/test_index.cxx, without pulling in the whole doctype/ tree.
class DOCTYPE;

// The most text, in bytes, that Iindex can load at once: positions in the
// buffer are INTs.
#define MAXINDEXMEMORY 2147483647

// How a search holds a field's (start,end) table while it checks hits.
// Tables of up to FIELDCACHEWHOLE entries (16 bytes each) are read in whole.
// Larger ones go through a window of FIELDCACHEWINDOW entries that slides
// along with the hits. With fewer than one hit per FIELDCACHERATIO entries
// it is quicker to read just the entries needed straight from the file.
#ifndef FIELDCACHEWHOLE
#define FIELDCACHEWHOLE 4000000
#endif
#ifndef FIELDCACHEWINDOW
#define FIELDCACHEWINDOW 50000
#endif
#ifndef FIELDCACHERATIO
#define FIELDCACHERATIO 4000
#endif

void SortGps(GPTYPE* List, const SIZE_T Count);
void SortWordIndex(GPTYPE* Index, const INT Count, const CHR* Data);

// A place in the indexer's memory where a record ends and the text after it
// is not the text that follows it in its file.
struct TEXTBREAK {
  GPTYPE End;				// position after the record
  CHR    After[StringCompLength + 1];	// what follows in the file, cleaned
  void   SetAfter(const CHR* Text, const INT Length);
};
void SortWordIndex(GPTYPE* Index, const INT Count, const CHR* Data,
		   const std::vector<TEXTBREAK>& Breaks);

// Owns and searches one physical on-disk inverted index for an IDB: the
// global-position (GPTYPE) postings files built during indexing, plus
// the per-field, numeric, and date search paths that read them back.
// Only ever heap-allocated and held by pointer (see IDB::MainIndex in
// idb.cxx) -- never copied or assigned -- so the raw-pointer members
// below (SetCache, DocTypePtr, TheThesaurus, Dict) don't need copy/move
// control; they're initialized in the constructor to keep them safe
// regardless.
class INDEX {
  friend class IDB;
#ifdef DICTIONARY
  friend class DICTIONARY;
#endif

public:
  INDEX(const PIDBOBJ DbParent, const STRING& NewFileName);
//int MemIndexCompare(PGPTYPE x, PGPTYPE y);
//void AddRecord(const RECORD& NewRecord);
  void        SortNumericFieldData();
  void        WriteFieldData(const RECORD& Record, const GPTYPE GpOffset);
#ifdef DICTIONARY
  void        CreateDictionary(void);
  void        CreateCentroid(void);
#endif
  void        AddRecordList(PFILE RecordListFp);
  GDT_BOOLEAN ValidateInField(const GPTYPE HitGp, FILE *fp, GPSIGNED Entries,
			      INT Disk, GPTYPE *Cache, INT CacheSize, 
			      GPSIGNED& CacheBase );
  void        ReadGpPair(FILE *Fp, const GPSIGNED X, GPTYPE* GpS,
			 GPTYPE* GpE) const;
  GDT_BOOLEAN DiskValidateInField(const GPTYPE HitGp, FILE *Fp, GPSIGNED Total);
  PIRSET      RsetOr(const OPOBJ& Set1, const OPOBJ& Set2) const;
  PIRSET      Search(const SQUERY& SearchQuery);
  PIRSET      AndSearch(const SQUERY& SearchQuery);
  //  PRSET AndSearch(const SQUERY& SearchQuery);
  //  PRSET OrSearch(const SQUERY& SearchQuery);
  PIRSET      SoundexSearch(const STRING& SearchTerm, const STRING& FieldName);

  // Date Searching Routines
  PIRSET DoDateSearch(const STRING& QueryTerm, const STRING& FieldName, 
		      INT4 Relation, INT4 Structure);
  PIRSET DoDateSearch(const STRING& QueryTerm, const STRING& FieldName, 
		      INT4 Relation, INT4 Structure, GDT_BOOLEAN Strict);
  PIRSET DateRangeSearch(const STRING& QueryTerm, const STRING& FieldName, 
			 INT4 Relation, GDT_BOOLEAN Strict);
  PIRSET SingleDateSearch(const STRING& QueryTerm, const STRING& FieldName, 
			  INT4 Relation, GDT_BOOLEAN Strict);
  PIRSET SingleDateSearchBefore(const SRCH_DATE& QueryDate, 
				const STRING& FieldName, 
				IntBlock FindBlock,
				GDT_BOOLEAN EndpointFlag);
  PIRSET YSearchBefore(const SRCH_DATE& DateY, const STRING& FieldName,
		       IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  PIRSET YMSearchBefore(const SRCH_DATE& DateYM, const STRING& FieldName,
			IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  PIRSET YMDSearchBefore(const SRCH_DATE& QueryDate, const STRING& FieldName,
			 IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  PIRSET SingleDateSearchAfter(const SRCH_DATE& QueryDate, 
			       const STRING& FieldName, 
			       IntBlock FindBlock,
			       GDT_BOOLEAN EndpointFlag);
  PIRSET YMDSearchAfter(const SRCH_DATE& DateYMD, const STRING& FieldName,
			IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  PIRSET YMSearchAfter(const SRCH_DATE& DateYM, const STRING& FieldName,
		       IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  PIRSET YSearchAfter(const SRCH_DATE& DateY, const STRING& FieldName,
		      IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  PIRSET DateRangeSearchContains(const DATERANGE& QueryDate, 
				 const STRING& FieldName,
				 IntBlock FindBlock,
				 GDT_BOOLEAN EndpointFlag);
  // This searches indexes of intervals
  PIRSET DateSearch(const DOUBLE fKey, const STRING& FieldName, 
			INT4 Relation, IntBlock FindBlock);


  // Text Searching
  PIRSET TermSearch(const STRING& SearchTerm, const STRING& FieldName);
  virtual PIRSET TermSearch(const STRING& SearchTerm, const STRING& FieldName,
			    INT4 Relation);
  PIRSET MultiTermSearch(const STRING& SearchTerm, 
			 const STRING& FieldName, INT4 Relation);
  PIRSET TermSearch(DOUBLE QueryTerm, const STRING& FieldName);
  PIRSET TermSearch(DOUBLE QueryTerm, const STRING& FieldName, 
		    INT4 Relation);
  INT    Match(const CHR *QueryTerm, const INT TermLength, const GPTYPE gp, 
	       const INT4 Offset=0);

  // Numeric Searching
  // This searches indexes of single numeric values
  PIRSET NumericSearch(const DOUBLE fKey, const STRING& FieldName, 
		       INT4 Relation);
  // This searches indexes of intervals
  /*  PIRSET NumericSearch(const DOUBLE fKey, const STRING& FieldName, 
      INT4 Relation, IntBlock FindBlock);
  */
  // These two support geo-spatial searching
  PIRSET Interval(DOUBLE WestLongitude, DOUBLE EastLongitude,
		  DOUBLE SouthLatitude, DOUBLE NorthLatitude);
  PIRSET BoundingRectangle(DOUBLE NorthBC,
			   DOUBLE SouthBC,
			   DOUBLE WestBC,
			   DOUBLE EastBC);

  void   SetMergeStatus(GDT_BOOLEAN a) { MergeStatus=a; }
  virtual void DumpIndex(INT DebugSkip);
  void   WriteCentroid(FILE* fp);

  // What another search engine does in its own way (see FTSINDEX). It has to
  // provide TermSearch() above as well.

  // Gets a query ready for Search(). Stack gives the query in RPN order.
  // FALSE, with a message for the user, if this engine cannot do it.
  virtual GDT_BOOLEAN PrepareQuery(OPSTACK* Stack, STRING* Error) const;
  // Gives the result of TermSearch() its scores.
  virtual void ScoreTerm(PIRSET Set, const INT TermWeight) const {
    Set->ComputeScores(TermWeight); }
  // Term is about to be looked for in the text. Says there if other forms of
  // the word will do.
  virtual void MarkForms(STRING* Term, const ATTRLIST& Attributes) const { }
  // AddRecordList() calls this with the text of each record as it is in the
  // file, before it is changed ...
  virtual void KeepText(const CHR* Text, const INT Length) { }
  // ... and this when it is changed. Start is the record's first global
  // position, and Words has the positions, plus Offset, of the words to
  // index. Returns how many of Words the list in memory has to keep.
  virtual INT  AddText(const RECORD& Record, const GPTYPE Start,
		       const CHR* Text, const INT Length, const GPTYPE* Words,
		       const INT WordCount, const GPTYPE Offset) {
    return WordCount; }
  // True if records must keep their global positions when others are removed.
  virtual GDT_BOOLEAN KeepsPositions() const { return GDT_FALSE; }
  // Removes the records that begin at these positions.
  virtual void RemoveRecords(const std::vector<GPTYPE>& Starts) { }
  static GDT_BOOLEAN IsLanguage(const STRING& Languages);
  // The languages whose common words are ignored. The default is "en".
  GDT_BOOLEAN SetLanguage(const STRING& Languages);
  INT    IsStopWord(CHR* WordStart, INT WordMaximum) const;
  GDT_BOOLEAN IsTooCommon(const STRING& Term) const;
  void   SetDocTypePtr(DOCTYPE* NewDocTypePtr) { 
                          DocTypePtr = NewDocTypePtr; }
  DOCTYPE *GetDocTypePtr() { return DocTypePtr; }
  virtual ~INDEX();

protected:
  STRING  IndexFileName;
  PIDBOBJ Parent;

private:
  std::shared_ptr<const struct STOPHASH> StopWords;	// none: English
  // Writes each word and how often it occurs, for WriteCentroid().
  virtual void WriteWords(FILE* fp);
  // One open field file during indexing (see GetFieldFile()).
  struct FIELDFILE {
    STRING Name;
    STRING Type;
    PFILE  Fp = nullptr;
    UINT8  Used = 0;
  };
  enum { MaxFieldFiles = 64 };
  std::vector<FIELDFILE> FieldFiles;
  UINT8       FieldFileUse = 0;
  const FIELDFILE& GetFieldFile(const STRING& FieldName);
  void        CloseFieldFile(const FIELDFILE& File);
  void        CloseFieldFiles();
  GDT_BOOLEAN MergeStatus;
  GDT_BOOLEAN GetIndirectBuffer(const GPTYPE Gp, CHR *Buffer);
  GDT_BOOLEAN GetIndirectBuffer(const GPTYPE Gp, CHR *Buffer, 
				const INT len);
  INT GetIndirectBuffer(const GPTYPE Gp, CHR *Buffer, 
			const INT len, const INT BufferLen);
  //  INT IsStopWord(PCHR WordStart, INT WordMaximum);
  //  GPTYPE BuildGpList(INT StartingPosition, PCHR MemoryData,
  //		     INT MemoryDataLength, PGPTYPE MemoryIndex,
  //		     INT MemoryIndexLength);
  //@ManMemo: Calls IDB::ParseWords()
  GPTYPE  BuildGpList(const STRING& Doctype, INT StartingPosition,
		      CHR *MemoryData, INT MemoryDataLength, 
		      GPTYPE *MemoryIndex, INT MemoryIndexLength);
  //  void MergeIndex(PCHR MemoryData, INT MemoryDataLength,
  virtual void FlushIndexFiles(CHR *MemoryData, INT MemoryDataLength,
			  GPTYPE *MemoryIndex, INT MemoryIndexLength,
			  GPTYPE GlobalStart);
  STRING  PartName(const INT Number) const;
  INT     ReadPartCount() const;
  GDT_BOOLEAN MergeParts(const INT First, const INT Last,
			 const STRING& OutName, const INT Memory);
  virtual void MergeIndexFiles(INT MemMB);
  virtual void CollapseIndexFiles(INT MemMB);
  PFILE   GetFilePointer(const GPTYPE gp) const;
  INT     IndexNum; // count of indexes to merge
//  UINT4 DataMemorySize, IndexMemorySize;
//  PGPTYPE MemoryIndex;
//  PMDT MemoryMdt;
#ifdef DICTIONARY
  DICTIONARY *Dict;
#endif
  RCACHE     *SetCache;
  INT         Accesses, InCache, OutCache;
  DOCTYPE    *DocTypePtr;
  THESAURUS  *TheThesaurus;
  // GetIndirectBuffer() keeps the last source file open: a search reads
  // 32 bytes from it at every step of its binary search.
  STRING      SourceName;
  FILE       *SourceFp;
  SIZE_T      SourceFile;	// its MDTSPAN::File, or 0
  GPTYPE      SourceStart;	// its GlobalFileStart, if SourceFile is not 0
  GPTYPE      SourceLow, SourceHigh;	// positions known to be in it, then

  // How many results to make room for, with Hits hits: no more than there
  // are documents, as AddHit() counts the hits in one document together.
  INT ExpectedResults(const GPSIGNED Hits) const {
#ifndef DO_HIGHLIGHTING
    const GPSIGNED Docs = (GPSIGNED)Parent->GetMainMdt()->GetTotalEntries();
    return (INT)(Hits < Docs ? Hits : Docs);
#else
    return (INT)Hits;
#endif
  }
};

typedef INDEX* PINDEX;

#endif
