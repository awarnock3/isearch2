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

/// Sorts global positions, from the lowest. For long lists it is quicker
/// than std::sort().
void SortGps(GPTYPE* List, const SIZE_T Count);
/// Sorts the positions of words in Data by the text that begins there, as
/// strncmp() does. Equal ones stay in the order of their positions.
void SortWordIndex(GPTYPE* Index, const INT Count, const CHR* Data);

// A place in the indexer's memory where a record ends and the text after it
// is not the text that follows it in its file.
struct TEXTBREAK {
  GPTYPE End;				// position after the record
  CHR    After[StringCompLength + 1];	// what follows in the file, cleaned
  /// Copies the text that follows the record in its file, with everything
  /// but letters and digits as spaces.
  void   SetAfter(const CHR* Text, const INT Length);
};
/// From Start on, the text in the indexer's memory has global positions that are
/// larger by Shift, up to the next of these.
struct TEXTPLACE {
  GPTYPE Start, Shift;
};
/// The same for text from more than one record. Breaks says where the text
/// after a position is not what follows it in its file.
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
  /// Opens the index with this file name, or prepares a new one. DbParent
  /// is the database that it belongs to.
  INDEX(const PIDBOBJ DbParent, const STRING& NewFileName);
//int MemIndexCompare(PGPTYPE x, PGPTYPE y);
//void AddRecord(const RECORD& NewRecord);
  /// Sorts the values of all number and date fields and writes them to
  /// their files again, so that they can be searched.
  void        SortNumericFieldData();
  /// Writes where the fields of a record are, and the values of number and
  /// date fields, to the files of the fields. GpOffset is added to each
  /// position.
  void        WriteFieldData(const RECORD& Record, const GPTYPE GpOffset);
#ifdef DICTIONARY
  void        CreateDictionary(void);
  void        CreateCentroid(void);
#endif
  /// Indexes the documents in the list that IDB::Index() has made: loads
  /// their text, finds the fields and words, and writes the index, in parts
  /// if the memory is full.
  void        AddRecordList(PFILE RecordListFp);
  /// Whether HitGp is inside one of the places of a field. fp is the
  /// field's file with Entries places, Cache a part of it that begins at
  /// CacheBase. It looks in the file where Cache does not reach, or
  /// everywhere if Disk is set.
  GDT_BOOLEAN ValidateInField(const GPTYPE HitGp, FILE *fp, GPSIGNED Entries,
			      INT Disk, GPTYPE *Cache, INT CacheSize, 
			      GPSIGNED& CacheBase );
  /// Reads place number X, from 0, from the file of a field: its first and
  /// last position.
  void        ReadGpPair(FILE *Fp, const GPSIGNED X, GPTYPE* GpS,
			 GPTYPE* GpE) const;
  /// The same as ValidateInField(), without a cache.
  GDT_BOOLEAN DiskValidateInField(const GPTYPE HitGp, FILE *Fp, GPSIGNED Total);
  /// Does nothing, and returns no result.
  PIRSET      RsetOr(const OPOBJ& Set1, const OPOBJ& Set2) const;
  /// Searches the index. The caller deletes the result. If this engine
  /// cannot do the query, it prints why, and the result is empty.
  PIRSET      Search(const SQUERY& SearchQuery);
  /// The same with "and" in place of every operator except for near.
  PIRSET      AndSearch(const SQUERY& SearchQuery);
  //  PRSET AndSearch(const SQUERY& SearchQuery);
  //  PRSET OrSearch(const SQUERY& SearchQuery);
  /// Finds words that sound like SearchTerm. See soundex.hxx.
  PIRSET      SoundexSearch(const STRING& SearchTerm, const STRING& FieldName);

  // Date Searching Routines
  /// Searches a date field, with Strict as false.
  PIRSET DoDateSearch(const STRING& QueryTerm, const STRING& FieldName, 
		      INT4 Relation, INT4 Structure);
  /// Searches a date field. Structure says whether QueryTerm is a date or a
  /// range of dates, and Relation how the dates in the field are to relate
  /// to it, such as ZRelBefore. Strict is not used. The result is null if
  /// the field is not a date field.
  PIRSET DoDateSearch(const STRING& QueryTerm, const STRING& FieldName, 
		      INT4 Relation, INT4 Structure, GDT_BOOLEAN Strict);
  /// The same for a range of dates. For ZRelOverlaps, it only looks for
  /// dates that begin after the start of the range.
  PIRSET DateRangeSearch(const STRING& QueryTerm, const STRING& FieldName, 
			 INT4 Relation, GDT_BOOLEAN Strict);
  /// The same for one date.
  PIRSET SingleDateSearch(const STRING& QueryTerm, const STRING& FieldName, 
			  INT4 Relation, GDT_BOOLEAN Strict);
  PIRSET SingleDateSearchBefore(const SRCH_DATE& QueryDate, 
				const STRING& FieldName, 
				IntBlock FindBlock,
				GDT_BOOLEAN EndpointFlag);
  /// Finds dates before DateY among those that are only a year. FindBlock
  /// says whether to look at the first or the last day of a range, and
  /// EndpointFlag whether DateY itself counts.
  PIRSET YSearchBefore(const SRCH_DATE& DateY, const STRING& FieldName,
		       IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  /// The same for a year and month.
  PIRSET YMSearchBefore(const SRCH_DATE& DateYM, const STRING& FieldName,
			IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  /// The same for a year, month and day.
  PIRSET YMDSearchBefore(const SRCH_DATE& QueryDate, const STRING& FieldName,
			 IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  PIRSET SingleDateSearchAfter(const SRCH_DATE& QueryDate, 
			       const STRING& FieldName, 
			       IntBlock FindBlock,
			       GDT_BOOLEAN EndpointFlag);
  /// Finds dates after DateYMD among those with year, month and day.
  /// FindBlock and EndpointFlag are as for YSearchBefore().
  PIRSET YMDSearchAfter(const SRCH_DATE& DateYMD, const STRING& FieldName,
			IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  /// The same for a year and month.
  PIRSET YMSearchAfter(const SRCH_DATE& DateYM, const STRING& FieldName,
		       IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  /// The same for only a year.
  PIRSET YSearchAfter(const SRCH_DATE& DateY, const STRING& FieldName,
		      IntBlock FindBlock, GDT_BOOLEAN EndpointFlag);
  /// Finds dates inside a range. FindBlock and EndpointFlag are as for
  /// YSearchBefore().
  PIRSET DateRangeSearchContains(const DATERANGE& QueryDate, 
				 const STRING& FieldName,
				 IntBlock FindBlock,
				 GDT_BOOLEAN EndpointFlag);
  // This searches indexes of intervals
  /// Finds the documents whose date relates to fKey as Relation says. The
  /// other date searches use it.
  PIRSET DateSearch(const DOUBLE fKey, const STRING& FieldName, 
			INT4 Relation, IntBlock FindBlock);


  // Text Searching
  /// Finds a word in a field, or everywhere if FieldName is empty.
  PIRSET TermSearch(const STRING& SearchTerm, const STRING& FieldName);
  /// The same with a relation. For a text field it finds the word, or
  /// words, whatever Relation is. For a number field, SearchTerm is taken
  /// as a number.
  virtual PIRSET TermSearch(const STRING& SearchTerm, const STRING& FieldName,
			    INT4 Relation);
  /// The same for an index that is still in more than one part.
  PIRSET MultiTermSearch(const STRING& SearchTerm, 
			 const STRING& FieldName, INT4 Relation);
  /// Finds a number in a field.
  PIRSET TermSearch(DOUBLE QueryTerm, const STRING& FieldName);
  /// Finds the documents whose number in the field relates to QueryTerm as
  /// Relation says.
  PIRSET TermSearch(DOUBLE QueryTerm, const STRING& FieldName, 
		    INT4 Relation);
  /// Whether a dash, a curly quote or another such mark ends Offset bytes
  /// after a global position.
  GDT_BOOLEAN MarkBefore(const GPTYPE gp, const INT4 Offset);
  /// Compares QueryTerm with the text at position gp plus Offset. 0 if the
  /// word is there. A * at the end of QueryTerm stands for any ending.
  /// Place, if there is one, gets the global position of the text.
  INT    Match(const CHR *QueryTerm, const INT TermLength, const GPTYPE gp, 
	       const INT4 Offset=0, GPTYPE* Place=nullptr);

  // Numeric Searching
  // This searches indexes of single numeric values
  /// Finds the documents whose number in the field relates to fKey as
  /// Relation says. The other number searches use it. If it is a text
  /// field, the result is empty.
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

  /// Whether AddRecordList() merges the parts of the index at the end.
  void   SetMergeStatus(GDT_BOOLEAN a) { MergeStatus=a; }
  /// Prints the index: each word with its position and document. DebugSkip
  /// is how many entries to leave out at the start.
  virtual void DumpIndex(INT DebugSkip);
  /// Writes the words and how often each occurs, and the values of number
  /// and date fields in short, as XML.
  void   WriteCentroid(FILE* fp);

  // What another search engine does in its own way (see FTSINDEX). It has to
  // provide TermSearch() above as well.

  /// Gets a query ready for Search(). Stack gives the query in RPN order.
  /// FALSE, with a message for the user, if this engine cannot do it.
  virtual GDT_BOOLEAN PrepareQuery(OPSTACK* Stack, STRING* Error) const;
  /// Gives the result of TermSearch() its scores.
  virtual void ScoreTerm(PIRSET Set, const INT TermWeight) const {
    Set->ComputeScores(TermWeight); }
  /// Term is about to be looked for in the text. Says there if other forms of
  /// the word will do.
  virtual void MarkForms(STRING* Term, const ATTRLIST& Attributes) const { }
  /// AddRecordList() calls this with the text of each record as it is in
  /// the file, before AddText() gets it changed. Only the FTS5 engine needs
  /// it.
  virtual void KeepText(const RECORD& Record, const CHR* Text,
			const INT Length);
  /// AddRecordList() calls this with the text of a record as it is to be
  /// indexed. Start is the record's first global position, and Words has
  /// the positions, plus Offset, of the words to index. Returns how many of
  /// Words the list in memory has to keep.
  virtual INT  AddText(const RECORD& Record, const GPTYPE Start,
		       const CHR* Text, const INT Length, const GPTYPE* Words,
		       const INT WordCount, const GPTYPE Offset) {
    return WordCount; }
  /// True if records must keep their global positions when others are removed.
  virtual GDT_BOOLEAN KeepsPositions() const { return GDT_FALSE; }
  /// Removes the records that begin at these positions.
  virtual void RemoveRecords(const std::vector<GPTYPE>& Starts) { }
  /// Whether this is a list of languages that are supported, such as
  /// "de,fr".
  static GDT_BOOLEAN IsLanguage(const STRING& Languages);
  /// The languages whose common words are ignored. The default is "en".
  /// False if one is unknown.
  /// With FoldAccents, a common word is also ignored without its accents.
  GDT_BOOLEAN SetLanguage(const STRING& Languages,
			  const GDT_BOOLEAN FoldAccents = GDT_FALSE);
  /// Whether characters of several bytes that are no letters, such as dashes and
  /// curly quotes, are between words. Not so in databases made before
  /// that was possible, since the words there are in another order.
  void   SetBlankMarks(const GDT_BOOLEAN Blank) { MarksAreBlank = Blank; }
  /// Whether words are found with or without their accents. Not so in
  /// databases made before that was possible, or with -diacritics.
  void   SetFoldAccents(const GDT_BOOLEAN Fold);
  /// Whether the word that begins here is one of the common words that are
  /// ignored. If so, its length, and otherwise 0.
  INT    IsStopWord(CHR* WordStart, INT WordMaximum) const;
  /// Whether all words of a search term are common words that are ignored.
  /// One with a * is not.
  GDT_BOOLEAN IsTooCommon(const STRING& Term) const;
  /// Whether common words are found in this field. They are in the attributes
  /// of XML and SGML, whose fields have a @ in their names, such as
  /// VOLUME@NUMBER: "3" says all there is to say there.
  static GDT_BOOLEAN CountsEveryWord(const STRING& FieldName);
  /// The document type that is asked how to read numbers and dates.
  void   SetDocTypePtr(DOCTYPE* NewDocTypePtr) { 
                          DocTypePtr = NewDocTypePtr; }
  /// The document type that is asked how to read numbers and dates.
  DOCTYPE *GetDocTypePtr() { return DocTypePtr; }
  /// Closes the last file that was read.
  virtual ~INDEX();

protected:
  STRING  IndexFileName;
  PIDBOBJ Parent;

private:
  std::shared_ptr<const struct STOPHASH> StopWords;	// none: English
  /// Writes each word and how often it occurs, for WriteCentroid().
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
  /// The open file of a field, for indexing. It opens the file if
  /// necessary, and closes the one not used for the longest time if there
  /// are too many.
  const FIELDFILE& GetFieldFile(const STRING& FieldName);
  /// Closes a file, and ends the program if not everything could be
  /// written.
  void        CloseFieldFile(const FIELDFILE& File);
  /// Closes all of them.
  void        CloseFieldFiles();
  GDT_BOOLEAN MergeStatus;
  GDT_BOOLEAN MarksAreBlank = GDT_FALSE;
  GDT_BOOLEAN AccentsAreFolded = GDT_FALSE;
  bool CodesSeen = false;	// KeepText() has given its message
  /// A word or phrase as TermSearch() looks for it.
  struct SEARCHTERM {
    std::string Text;		// at most StringCompLength bytes
    INT Begin;			// where its first indexed word is
    INT FullLength;		// before it was cut, without a * at the end
  };
  /// Takes a word or phrase after BlankMarks() and without other signs around.
  /// With EveryWord, common words are looked for too.
  SEARCHTERM PrepareTerm(const STRING& Query,
			 const GDT_BOOLEAN EveryWord) const;
  /// Whether at least Length bytes of comparable text begin at Gp before the
  /// record ends.
  GDT_BOOLEAN EndsBefore(const GPTYPE Gp, const GPTYPE RecordEnd,
			 const INT Length);
  /// Text from a file as it is compared, before the signs in it are cleaned.
  std::string Comparable(std::string Text) const;
  /// The text at a global position plus Offset as it is compared:
  /// StringCompLength bytes, with zeros after the end of the file. If Offset is
  /// negative, it counts the bytes of the comparable text, and InWord tells
  /// whether a word goes on from before that. Place gets the global position
  /// of the text. False if there is no such text.
  GDT_BOOLEAN GetKey(const GPTYPE Gp, const INT Offset, CHR* Buffer,
		     bool* InWord, GPTYPE* Place);
  /// Reads the text that begins at a global position from its file, up to
  /// the length that the index compares.
  GDT_BOOLEAN GetIndirectBuffer(const GPTYPE Gp, CHR *Buffer);
  /// The same, from len bytes after the position.
  GDT_BOOLEAN GetIndirectBuffer(const GPTYPE Gp, CHR *Buffer, 
				const INT len);
  /// The same for BufferLen bytes. Returns how many there were. At the end
  /// of a file, there are fewer.
  INT GetIndirectBuffer(const GPTYPE Gp, CHR *Buffer, 
			const INT len, const INT BufferLen);
  /// Finds the words in the text that is in memory, with IDB::ParseWords().
  /// Returns how many there are.
  GPTYPE  BuildGpList(const STRING& Doctype, const RECORD& Record,
		      INT StartingPosition,
		      CHR *MemoryData, INT MemoryDataLength, 
		      GPTYPE *MemoryIndex, INT MemoryIndexLength);
  //  void MergeIndex(PCHR MemoryData, INT MemoryDataLength,
  /// Writes the words in memory as the next part of the index.
  virtual void FlushIndexFiles(CHR *MemoryData, INT MemoryDataLength,
			  GPTYPE *MemoryIndex, INT MemoryIndexLength,
			  GPTYPE GlobalStart);
  /// The file name of a part of the index, such as db.inx.2.
  STRING  PartName(const INT Number) const;
  /// How many parts the index has, from the .num file. 0 if it is in one
  /// file.
  INT     ReadPartCount() const;
  /// Merges the parts from First to Last into the file OutName. Memory is
  /// what it may use, in bytes. False if a file cannot be opened.
  GDT_BOOLEAN MergeParts(const INT First, const INT Last,
			 const STRING& OutName, const INT Memory);
  /// Merges all parts into one file.
  virtual void MergeIndexFiles(INT MemMB);
  /// Merges the last two parts into one.
  virtual void CollapseIndexFiles(INT MemMB);
  /// Opens the file with the text at this global position, and goes there.
  /// The caller closes it.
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

  /// How many results to make room for, with Hits hits: no more than there
  /// are documents, as AddHit() counts the hits in one document together.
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
