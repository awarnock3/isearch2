/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery and
Retrieval, 1994-1998.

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
File:		vidb.hxx
Version:	$Revision: 1.7 $
Description:	Class VIDB
Author:		Kevin Gamiel, kgamiel@cnidr.org
		Nassib Nassar, nrn@cnidr.org, 
		Glenn MacStravic, gem@cnidr.org
                Archie Warnock, warnock@awcubed.com
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-08
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef VIDB_HXX
#define VIDB_HXX

#include <time.h>
#include "isearch.hxx"
#include "idb.hxx"
#include "gdt.h"
#include "opobj.hxx"
#include "operator.hxx"
#include "dtreg.hxx"

// A "virtual database": a read-mostly view over a list of real IDB
// databases (c_dblist), loaded from a "<dbname>.vdb" file listing one
// sub-database path per line (blank/'#'-comment lines skipped) --
// falls back to treating NewFileName as a single ordinary IDB if no
// .vdb file exists. Search()/AndSearch() fan out to every
// sub-database and concatenate results, tagging each with its source
// database's index (RESULT::SetDbNum()) so Present()/KeyLookup() can
// route back to the right one later. Not related to IDB by
// inheritance (this is composition, not polymorphism) despite the
// mutual `friend` declarations.
class VIDB
{
  friend class IDB;

public:
  /// Opens the database. If there is a .vdb file of this name, it opens all
  /// databases that the file lists. NewDocTypeOptions are as after -o.
  VIDB(const STRING& NewPathName, const STRING& NewFileName,
       const STRLIST& NewDocTypeOptions);
  /// The same without options.
  VIDB(const STRING& NewPathName, const STRING& NewFileName);
  /// What both constructors do.
  void Initialize(const STRING& NewPathName, const STRING& NewFileName, 
		  const STRLIST& NewDocTypeOptions);

  /// Closes all databases.
  ~VIDB();
  /// Calls DebugModeOn() for all databases.
  void        DebugModeOn();
  /// Whether this version can read all of the databases.
  GDT_BOOLEAN IsDbCompatible();
  /// The same as IDB::AllowExchange(), for all databases.
  void AllowExchange();
  /// Whether there is a .vdb file, that is, whether this can be more than
  /// one database.
  GDT_BOOLEAN IsDbVirtual(void);
  /// Searches all databases and returns one list of results, each with the
  /// number of its database. The caller deletes it. Null if one of them
  /// cannot be searched.
  IRSET*      Search(const SQUERY& SearchQuery);
  /// The same with "and" in place of every operator except for near.
  IRSET*      AndSearch(const SQUERY& SearchQuery);
  /// A safe, user-facing explanation of the last search failure, if any.
  void        GetSearchError(STRING* Error) const { *Error = LastSearchError; }
  /// What a user should know about the last search, such as that there is no
  /// such field. With several databases, only what is true for all of them.
  const std::vector<std::string>& GetRemarks() const { return Remarks; }
  /// FALSE, with a message for the user, if one of the databases cannot do
  /// the query, such as one with NEAR.
  GDT_BOOLEAN CheckQuery(const SQUERY& Query, STRING *Error) const;
  /// Calls BeginRsetPresent() for all databases.
  void        BeginRsetPresent(const STRING& RecordSyntax);
  /// Writes what is to be shown of a document into StringBuffer. The
  /// database is the one whose number is in ResultRecord.
  void        Present(const RESULT& ResultRecord, const STRING& ElementSet, 
		      const STRING& RecordSyntax, STRING* StringBuffer);
  /// Calls EndRsetPresent() for all databases.
  void        EndRsetPresent(const STRING& RecordSyntax);

  // Needed by SAPI
  /// The number of documents in all databases, with those marked as
  /// deleted.
  INT         GetTotalRecords() const;
  /// TRUE if a word also finds its other forms in all of the databases.
  GDT_BOOLEAN GetStemming() const;
  /// What letters are compared as in the databases. If they are not all the
  /// same, the one that makes fewer letters the same.
  LETTERFOLD  GetFolding() const;
  /// The document type of the databases, or VIRTUAL if they do not all have
  /// the same.
  void        GetGlobalDocType(STRING *StringBuffer) const;
  /// The fields of all databases, each name once, with the type that it has in
  /// the first one that has it.
  void        GetDfdt(DFDT *DfdtBuffer) const;
  /// The fields of a document. Key is as in KeyLookup().
  void        GetRecordDfdt(const STRING& Key, DFDT *DfdtBuffer) const;
  /// Finds a document by its key. The number of the database and a colon
  /// may be in front, as in 2:key, from 0. Without them it looks in the
  /// first database only.
  void        KeyLookup(const STRING& Key, RESULT *ResultBuffer) const;
  /// The key with which KeyLookup() finds this result again: with the number
  /// of the database in front if it is not the first one.
  void        GetRecordKey(const RESULT& ResultRecord, STRING *Key) const;
  /// The name of database number DbNumber, from 0. If there is none, DbName
  /// stays as it is.
  void        GetDbNameByNumber(INT DbNumber, STRING *DbName);
private:
  GDT_BOOLEAN DbisVirtual;

  STRING DatabaseName;
  STRING DatabasePath;
  IDB		**c_dblist;
  INT4		c_dbcount;
  GDT_BOOLEAN	c_inconsistent_doctypes;
  STRING LastSearchError;
  std::vector<std::string> Remarks;
  /// Search() and AndSearch().
  IRSET* RunSearch(const SQUERY& SearchQuery, const GDT_BOOLEAN And);

};

typedef VIDB* PVIDB;

#endif
