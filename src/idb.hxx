/* $Id: idb.hxx,v 1.18 2000/02/04 23:23:57 cnidr Exp $ */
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
File:		idb.hxx
Version:	1.01
$Revision: 1.18 $
Description:	Class IDB
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-08
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef IDB_HXX
#define IDB_HXX

#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "isearch.hxx"
#include "fprec.hxx"
#include "fpt.hxx"
#include "registry.hxx"
#include "rcache.hxx"
#include "dtreg.hxx"
#include "index.hxx"
#include "date.hxx"
#include "dblock.hxx"

#ifdef DICTIONARY
#include "dictionary.hxx"
#endif

// The search engines, as named in the DbInfo file and after Iindex -engine.
#define EngineIsearch "isearch"
#define EngineFts5 "fts5"

// The concrete, on-disk-filesystem database: owns MainIndex (the
// inverted index), MainMdt (per-document metadata), MainDfdt (field
// definitions), MainRegistry (the persisted DbInfo key/value store),
// and DocTypeReg (the registry of DOCTYPE parsers), and coordinates
// them for indexing (Index()/AddRecord()) and search
// (Search()/GetFieldData()/Present()). Only ever heap-allocated and
// held by pointer or as a base class (see Isearch-cgi/*.cxx, VIDB) --
// never copied or assigned -- so its several raw owning pointer
// members don't have copy/move control; see
// docs/BUG_CATALOG.md#srcidbhxx for why that wasn't added this turn.
class IDB
  : public IDBOBJ {
    friend class INDEX;
    friend class IRSET;
    friend class DOCTYPE;
    friend class VIDB;
#ifdef DICTIONARY
    friend class DICTIONARY;
#endif

public:
    /// Opens the database with this path and name, or prepares a new one if
    /// there is none.
    IDB(const STRING& NewPathName, const STRING& NewFileName);
    /// The same, with options for the document types, as after -o.
    IDB(const STRING& NewPathName, const STRING& NewFileName, 
	const STRLIST& NewDocTypeOptions);
    /// Whether Index() merges the parts of the index at the end.
    void        SetMergeStatus(GDT_BOOLEAN x) { MainIndex->SetMergeStatus(x); }

    /// Merges all parts of the index into one file. m is the memory to use,
    /// in bytes.
    void        MergeIndexFiles(INT m) { StartChange(); MainIndex->MergeIndexFiles(m); }
    /// Merges the last two parts of the index, as Iindex -collapse does. m
    /// is the memory to use, in bytes.
    void        CollapseIndexFiles(INT m) { 
                    StartChange(); MainIndex->CollapseIndexFiles( m); }
    /// Has to be called before the files of the index are changed. All functions
    /// here that change them do it. It ends the program if the database is
    /// damaged, because nobody could see that any more afterwards.
    void        StartChange();
    /// What both constructors do: reads the settings, opens the index and
    /// the tables of documents and fields, and loads the document types.
    void        Initialize(const STRING& NewPathName, 
			   const STRING& NewFileName,
			   const STRLIST& NewDocTypeOptions);
    /// Whether the database was made by a version of Isearch whose files
    /// this one can read.
    GDT_BOOLEAN IsDbCompatible() const;
    /// Checks that the files of all FGDC documents are still as they were
    /// when they were indexed. If not, it returns false, and Error says what
    /// is wrong. Databases without FGDC documents always pass, at no cost.
    GDT_BOOLEAN ValidateFgdcSources(STRING* Error) const;
    /// Always false: a virtual database is a VIDB.
    GDT_BOOLEAN IsDbVirtual() { return GDT_FALSE;}
    /// The names of all document types.
    void        GetAllDocTypes(STRLIST *StringListBuffer) const {
                    DocTypeReg->GetDocTypeList(StringListBuffer); }
    /// The options for the document types, from the database and from the
    /// command line.
    void        GetDocTypeOptions(STRLIST *StringListBuffer) const override {
                   *StringListBuffer = DocTypeOptions; }
    /// Keeps the options for the document types in the settings of the
    /// database.
    void        SetDocTypeOptions();
    /// Fills ResultBuffer with the document that has this key: its file,
    /// place, type and key.
    void        KeyLookup(const STRING& Key, RESULT *ResultBuffer) const;
    /// A copy of the table of fields.
    void        GetDfdt(DFDT *DfdtBuffer) const { *DfdtBuffer = *MainDfdt; }
    /// The fields that occur in the document with this key.
    void        GetRecordDfdt(const STRING& Key, DFDT *DfdtBuffer) const;
    //	void SetTitle(const STRING& NewTitle);
    //	void GetTitle(PSTRING StringBuffer);
    //	void SetComments(const STRING& NewComments);
    //	void GetComments(PSTRING StringBuffer);
    /// Adds a field to the database. If it has one of that name, only the
    /// attributes change.
    void        DfdtAddEntry(const DFD& NewDfd) override;
    /// Copies field number Index, from 1.
    void        DfdtGetEntry(const INT Index, DFD *DfdRecord) const override { 
                    MainDfdt->GetEntry(Index, DfdRecord); }
    /// Writes the settings and the table of fields, if they have changed.
    /// The table of documents saves itself.
    void        FlushFiles();
#ifdef DICTIONARY
    void        CreateDictionary(void);
    void        CreateCentroid(void);
#endif
    /// The number of fields.
    INT         DfdtGetTotalEntries() const override { 
                    return MainDfdt->GetTotalEntries(); };
    /// The document type of this name. If there is none, the default one.
    DOCTYPE    *GetDocTypePtr(const STRING& DocType) const override;
    /// Whether there is a document type of this name. An empty name is
    /// right too: it means the default one.
    GDT_BOOLEAN ValidateDocType(const STRING& DocType) const;
    //	void AddRecordList(const RECLIST& NewRecordList);
    /// The number of documents, with those marked as deleted.
    INT         GetTotalRecords() const { return MainMdt->GetTotalEntries(); }
    /// How much memory indexing may use, in bytes. No less than 1 MB is
    /// used.
    void        SetIndexingMemory(const UINT4 MemorySize);
    /// How much memory indexing may use, in bytes.
    UINT4       GetIndexingMemory() const override { return IndexingMemory; }
    /// Searches like Search(), but with "and" in place of every operator
    /// except for near.
    IRSET      *AndSearch(const SQUERY& SearchQuery); // temporary!
    /// Searches the database. The document type of the database may change
    /// the query before and the result after. The caller deletes the
    /// result.
    /// Null if that fails, or if there are no words in the query.
    IRSET      *Search(const SQUERY& SearchQuery);
    /// What was wrong with the database when it was opened, for the user, or an
    /// empty string.
    const STRING& GetOpenError() const { return OpenError; }
    /// Why the last search failed, for the user, or an empty string.
    void        GetSearchError(STRING* Error) const { *Error = LastSearchError; }
    /// What a user should know about the last search, such as that there is
    /// no such field.
    const std::vector<std::string>& GetRemarks() const;
    /// FALSE, with a message for the user, if this database cannot do the
    /// query, such as one with NEAR.
    GDT_BOOLEAN CheckQuery(const SQUERY& Query, STRING *Error) const;
    /// The search engine: EngineIsearch or EngineFts5. It can only be set
    /// while the database is empty.
    void        GetEngine(STRING *StringBuffer) const;
    /// Sets the search engine, and whether accented letters are letters of
    /// their own. False if there is no such engine, or if the database has
    /// documents already.
    GDT_BOOLEAN SetEngine(const STRING& Name,
			  const GDT_BOOLEAN Diacritics = GDT_FALSE,
			  const GDT_BOOLEAN Stemming = GDT_FALSE);
    /// TRUE if accented letters are letters of their own, so that a word
    /// without its accents is not found. Also TRUE for older databases of
    /// EngineIsearch, which had no choice.
    GDT_BOOLEAN GetDiacritics() const;
    /// What letters are compared as. Older databases do not take the letters
    /// with a stroke for those without.
    LETTERFOLD  GetFolding() const;
    /// TRUE if a word also finds its other forms, such as "act" and "acts", by
    /// the rules of the database's languages. Only EngineFts5 can. The
    /// languages must be set before.
    GDT_BOOLEAN GetStemming() const;
    /// Compares files with those in the database. Names has files with their
    /// paths. New gets those that are not in the database; Changed those that are
    /// not as they were when they were indexed, with what the database knows of
    /// them; and Gone the files of the database that are not on the disk any
    /// more. Files of the database that are not in Names, but on the disk, are
    /// in none of them. Kept is the number of files with documents that are on
    /// the disk. False if the database cannot do this.
    GDT_BOOLEAN CompareFiles(const std::vector<std::string>& Names,
			     std::vector<std::string>* New,
			     INDEXEDFILES* Changed,
			     INDEXEDFILES* Gone, SIZE_T* Kept);
    /// Removes all documents of these files from the database. Returns how many
    /// there were.
    SIZE_T      RemoveFiles(const std::set<std::string>& Names);
    /// Looks at the size and the time of a file that is about to be indexed.
    /// Index() keeps them for CompareFiles().
    void        RememberFile(const STRING& FullName);
    /// The languages whose common words are ignored, such as "en" (the default)
    /// or "de,fr". They can only be set while the database is empty.
    void        GetLanguage(STRING *StringBuffer) const;
    /// Sets the languages whose common words are ignored. False if one is
    /// unknown, or if the database has documents already.
    GDT_BOOLEAN SetLanguage(const STRING& Languages);
    /// The name of the file with the places of a field, such as db.003.
    void        DfdtGetFileName(const STRING& FieldName, 
				STRING *StringBuffer) const override;
    //	void GetRecordData(const RESULT& ResultRecord, PSTRING StringBuffer) const;
    /// The content of a field in a document, as text. False if the document
    /// does not have the field. The type is not used.
    GDT_BOOLEAN GetFieldData(const RESULT& ResultRecord, 
			     const STRING& FieldName,
			     const STRING& FieldType,
			     STRING* StringBuffer) const override;
    /// The same, with an entry for each time that it occurs. Numbers, dates and
    /// areas are as in FIELDVALUE::GetText().
    GDT_BOOLEAN GetFieldData(const RESULT& ResultRecord, 
			     const STRING& FieldName,
			     STRLIST* StrlistBuffer) const override;
    /// The content of a text field in a document. If it occurs more than
    /// once, there is a vertical bar between.
    GDT_BOOLEAN GetFieldData(const RESULT& ResultRecord, 
			     const STRING& FieldName,
			     STRING* StringBuffer) const override;
    /// The value of a number field in a document.
    GDT_BOOLEAN GetFieldData(const RESULT& ResultRecord, 
			     const STRING& FieldName,
			     DOUBLE* Buffer) const override;
    /// The value of a date-range field in a document.
    GDT_BOOLEAN GetFieldData(const RESULT& ResultRecord, 
			     const STRING& FieldName,
			     DATERANGE* Buffer) const;
    /// The value of a date field in a document.
    GDT_BOOLEAN GetFieldData(const RESULT& ResultRecord, 
			     const STRING& FieldName,
			     SRCH_DATE* Buffer) const;
    /// Writes what is to be shown of a document into StringBuffer, as its
    /// document type does it. ElementSet says which part, such as B or F,
    /// and RecordSyntax in which format. HighlightTerms marks the words
    /// that were found.
    void        Present(const RESULT& ResultRecord, const STRING& ElementSet,
			const STRING& RecordSyntax,
			GDT_BOOLEAN HighlightTerms,
			STRING *StringBuffer) const;
	// deprecated
    /// The same without marking the words. Deprecated.
    void        Present(const RESULT& ResultRecord, const STRING& ElementSet,
			const STRING& RecordSyntax, 
			STRING *StringBuffer) const;
	// deprecated
    /// The same with the default format. Deprecated.
    void        Present(const RESULT& ResultRecord, const STRING& ElementSet,
			STRING *StringBuffer) const;
    //	void GenerateKeys();
    /// From now on, the tables are printed when the database is closed.
    void        DebugModeOn() { DebugMode = 1; }
    /// Ends what DebugModeOn() started.
    void        DebugModeOff() { DebugMode = 0; }
    /// How many entries of the index to leave out when it is printed.
    void        SetDebugSkip(const INT Skip) { DebugSkip = Skip; }
    /// Whether this is one of the database's own files, which are not to be
    /// indexed.
    INT         IsSystemFile(const STRING& FileName);
    /// Deletes all files of the database. After this, the object can only
    /// be deleted.
    void        KillAll();
    /// The name of one of the files of the database: its path and name, and
    /// Suffix.
    void        ComposeDbFn(STRING *StringBuffer, const CHR *Suffix) const override;
    /// The path and name of the database, without a suffix.
    void        GetDbFileStem(STRING *StringBuffer) const override;
    /// The version of Isearch that wrote the database last.
    void        GetDbVersionNumber(STRING *StringBuffer) const;
    /// The version of this Isearch.
    void        GetIsearchVersionNumber(STRING *StringBuffer) const {
                     *StringBuffer = IsearchVersion; }
    /// Puts a file, or a part of one, on the list of what Index() is to
    /// index. The list is a file.
    void        AddRecord(const RECORD& NewRecord);
    /// The same for one document. Document types call it from
    /// ParseRecords() for each document that they find.
    void        DocTypeAddRecord(const RECORD& NewRecord) override;
    /// Writes the state of the database, such as IsearchDbStateBusy, into
    /// its .sta file. The sizes of the files, which can be there too, are lost.
    void        SetDbState(const INT4 DbState);
    /// The state of the database. If the file is not there, it is ready.
    INT4        GetDbState();
    /// Indexes what AddRecord() has put on the list: it finds the
    /// documents, then their fields and words. False if there is nothing to
    /// index in any of the files, with a message.
    GDT_BOOLEAN Index();
    /// Lets other programs exchange the files of the database from now on, see
    /// DBCOPY. For a program that waits for its user.
    void        AllowExchange() { Reader.Release(); }
  /// Lets the document type put spaces in place of what is not to be
  /// indexed.
  void          ReplaceWithSpace(RECORD *Record, PCHR data, INT length) override;
  void          FindEscapes(const RECORD& Record, const CHR* Text,
			    const INT Length,
			    std::vector<TEXTESCAPE>* Escapes) override;
    /// Lets the document type find the fields of the document.
    void        ParseFields(RECORD *Record) override;
    /// This method called during indexing to build GP list for document.
    GPTYPE      ParseWords(const STRING& Doctype, CHR* DataBuffer, 
			   INT DataLength, INT DataOffset,
			   GPTYPE* GpBuffer, INT GpLength) override;
    /// Whether a word that begins here is one of the common words that are
    /// ignored. If so, the length of the word, and otherwise 0.
    INT         IsStopWord(CHR* WordStart, INT WordMaximum) const override;
    //      void SelectRegions(const RECORD& Record, FCT* RegionsPtr) const;
    /// Opens a file. The same as fopen().
    FILE       *ffopen(const STRING& FileName, const CHR *Type) override {
                     return fopen(FileName, Type); }
    /// Closes a file. The same as fclose().
    INT         ffclose(FILE *FilePointer) override { return fclose(FilePointer); }
    /// Whether the database was made on a machine that has the bytes of a
    /// number in the other order.
    GDT_BOOLEAN IsWrongEndian() const { return WrongEndian; }
    /// Finds out the byte order from the settings, for IsWrongEndian(). It
    /// changes nothing in the database.
    void        SetWrongEndian();
    /// Changes the key, file, place and type of document number Index, from
    /// 1.
    void        SetDocumentInfo(const INT Index, const RECORD& Record);
    /// The key, file, place and type of document number Index, from 1.
    void        GetDocumentInfo(const INT Index, RECORD *RecordBuffer) const;
    /// Writes positions to a file, in the byte order of the database. It
    /// turns the bytes around in Ptr itself, and does not turn them back.
    SIZE_T      GpFwrite(GPTYPE* Ptr, SIZE_T Size, SIZE_T NumElements, 
			 FILE* Stream) const override;
    /// Reads positions from a file, and turns their bytes around if
    /// necessary.
    SIZE_T      GpFread(GPTYPE* Ptr, SIZE_T Size, SIZE_T NumElements, 
			FILE* Stream) const override;
    /// Whether document number Index, from 1, is marked as deleted.
    GDT_BOOLEAN GetDocumentDeleted(const INT Index) const;
    /// Marks the document with this key as deleted. CleanupDb() removes it.
    /// Returns 1, or 0 if there is none.
    INT         DeleteByKey(const STRING& Key);
    /// Takes the mark off again, for as long as CleanupDb() has not run.
    /// Returns 1, or 0 if there is no such document.
    INT         UndeleteByKey(const STRING& Key);
    /// Removes the documents that are marked as deleted from all files of
    /// the database. Returns how many there were.
    SIZE_T      CleanupDb();
    /// Sets the document type of the database, in capital letters.
    void        SetGlobalDocType(const STRING& NewGlobalDocType);
    /// The document type of the database: that of the first documents
    /// indexed.
    void        GetGlobalDocType(STRING *StringBuffer) const;
    /// Tells the document type that a list of results is about to be shown.
    void        BeginRsetPresent(const STRING& RecordSyntax);
    /// Tells the document type that the list of results is finished.
    void        EndRsetPresent(const STRING& RecordSyntax);
    /// Writes the words of the index and how often each occurs, as XML.
    void        WriteCentroid(FILE* fp);

    /// The table of documents. It belongs to this object.
    MDT*        GetMainMdt() override { return MainMdt; }
    /// The table of fields. It belongs to this object.
    DFDT*       GetMainDfdt() override { return MainDfdt; }

    INDEX      *MainIndex;
    DTREG      *DocTypeReg;

    /// Closes all files. After DebugModeOn(), it first prints the tables.
    ~IDB();

protected:
    /// Does nothing. A class derived from this one can show the progress of
    /// indexing here.
    void IndexingStatus(const INT StatusMessage, const STRING *FileName,
			const INT Count) const override {};
    //    INDEX      *MainIndex;
    //    DTREG      *DocTypeReg;
    STRLIST     DocTypeOptions;
    MDT        *MainMdt;

private:
    /// Opens the index with the engine that the settings name. It ends the
    /// program if this version does not know it.
    void        OpenIndex();
    /// The values of a field in a document. None if the field has words.
    /// FieldType gets its type.
    std::vector<FIELDVALUE> GetValues(const RESULT& ResultRecord,
				      const STRING& FieldName,
				      STRING* FieldType) const;
    //    MDT*        GetMainMdt() { return MainMdt; }
    //    DFDT*       GetMainDfdt() { return MainDfdt; }

    DBREADER    Reader;
    STRING      DbPathName, DbFileName;
    STRING      Title, Comments;
    DFDT       *MainDfdt;
    UINT4       IndexingMemory;
    INT         DebugMode, DebugSkip;
    FPT         MainFpt;
    INT         TotalRecordsQueued;
    GDT_BOOLEAN QueueStarted = GDT_FALSE;	// whether AddRecord() has begun a list
    INDEXEDFILES FilesQueued;		// see RememberFile()
    PFILE       QueueFp;	// second indexing queue, while it is written
    REGISTRY   *MainRegistry;
    GDT_BOOLEAN DbInfoChanged;
    GDT_BOOLEAN WrongEndian;
    bool FgdcSnapshotPending = false;
    /// What was wrong with the database when it was opened, or an empty string.
    STRING OpenError;
    STRING LastSearchError;
    /// Whether StartChange() was called. The destructor then keeps the new sizes
    /// of the files.
    bool FilesChanged = false;
    /// The files with the words and with the places of the fields, without the
    /// name of the database: .inx, or .inx.1 and so on, .num, .001 and so on.
    std::vector<std::string> IndexFiles() const;
    /// Compares the files with the sizes that SaveFileSizes() has kept. If one
    /// is different or missing, it returns a message. Otherwise, or if no sizes
    /// are there, the message is empty.
    std::string CheckFileSizes() const;
    /// Keeps the sizes of the files, after the state in the .sta file.
    void SaveFileSizes() const;
    /// Search() and AndSearch().
    IRSET *RunSearch(const SQUERY& SearchQuery, const GDT_BOOLEAN And);
    /// The files of all FGDC documents. Fast if there are none.
    std::set<std::string> FgdcFiles() const;
    //	STRLIST FieldTypes;
};

typedef IDB* PIDB;

/// Whether FileName, without a folder, is a file of the database DbFileName.
/// Not for the folder with unpacked text, and not for the .gils file.
GDT_BOOLEAN
IsDatabaseFile(const STRING& DbFileName, const STRING& FileName);

/// Writes the start of a GILS record about the database, in XML. The caller
/// has to add `</Locator>`. PathName and FileName are not used.
void
MakeDbGilsRec(IDB *IdbPtr, STRING& PathName, STRING& FileName, STRING* buffer);

#endif
