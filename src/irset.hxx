/* $Id: irset.hxx,v 1.8 2000/02/04 23:21:07 cnidr Exp $ */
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
File:		irset.hxx
Version:	1.01
$Revision: 1.8 $
Description:	Class IRSET - Internal Search Result Set
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/
// ISEARCH2-CLEANUP: processed 2026-08-05
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef IRSET_HXX
#define IRSET_HXX

// BUGFIX #1: previously had no includes at all (not even a commented-out
// block like most other files in this tree) despite needing OPERAND,
// PIDBOBJ, IRESULT, PRSET, MDT and more below. Mirrors the include list
// irset.cxx itself already needed to use this header at all.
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
#include "fct.hxx"
#include "result.hxx"
#include "strlist.hxx"
#include "df.hxx"
#include "dft.hxx"
#include "record.hxx"
#include "idbobj.hxx"
#include "iresult.hxx"
#include "opobj.hxx"
#include "operand.hxx"
#include "rset.hxx"

// The internal, working search result set the query engine builds up
// while evaluating a query (as opposed to RSET, the materialized,
// user-facing result set produced at the end via GetRset()/Fill()).
class IRSET : public OPERAND {
public:
  /// An empty result for the database DbParent.
  IRSET(const PIDBOBJ DbParent);
  // BUGFIX #2: added -- previously absent, so copy-constructing an
  // IRSET (e.g. `IRSET b = a;`, pass/return by value) used the
  // compiler-generated shallow copy of Table, and both copies'
  // destructors then deleted the same heap array: confirmed
  // double-free/use-after-free under ASan. Deep-copies entries the
  // same way operator= does, below.
  /// A copy with entries of its own.
  IRSET(const IRSET& OtherIrset);
  OPOBJ&  operator=(const OPOBJ& OtherIrset);
  /// Sets up an empty table. Only for the constructors: a table that is
  /// already there is not freed.
  void    Init(const PIDBOBJ DbParent);
  INT     GetOperandType() const { return TypeRset; };
  OPOBJ*  Duplicate() const;
  /// A new copy of this result. The caller deletes it.
  IRSET*  Duplicate();
  /// Adds ResultRecord, or merges it into an existing entry with the
  /// same MdtIndex (accumulating hit count/score) if one exists. O(n).
  void    AddEntry(const IRESULT& ResultRecord, const INT AddHitCounts);
  /// Like AddEntry, but always appends without checking for an existing
  /// entry with the same MdtIndex -- callers are responsible for later
  /// sorting (SortByIndex) and deduplicating (MergeEntries) themselves.
  void    FastAddEntry(const IRESULT& ResultRecord, const INT AddHitCounts);
#ifndef DO_HIGHLIGHTING
  /// Adds one hit, with no score, in document MdtIndex. Hits in the same
  /// document that follow each other are counted in one entry, as
  /// SortByIndex() and MergeEntries(1) would do later. A search finds its
  /// hits in the order of the documents, so this leaves one entry for each
  /// document to sort, where there used to be one for each hit.
  void    AddHit(const INT MdtIndex, MDT& Mdt) {
    if (TotalEntries > 0 && Table[TotalEntries-1].GetMdtIndex() == MdtIndex) {
      Table[TotalEntries-1].IncHitCount(1);
      return;
    }
    if (TotalEntries == MaxEntries)
      Expand();
    IRESULT& New = Table[TotalEntries++];
    New.SetMdtIndex(MdtIndex);
    New.SetHitCount(1);
    New.SetScore(0);
    New.SetDbNum(0);
    New.SetMdt(Mdt);
  }
#endif
  /// Consolidates consecutive entries sharing the same MdtIndex; Table
  /// must already be sorted by index (SortByIndex) for this to work.
  void    MergeEntries(const INT AddHitCounts);
  // Copies the Index'th entry (1-based) into *ResultRecord; leaves
  // *ResultRecord untouched if Index is out of [1, GetTotalEntries()]
  // range.
  void    GetEntry(const INT Index, PIRESULT ResultRecord) const;
  /// Makes a list of documents out of the whole result, with key, file and
  /// place. The caller deletes it.
  PRSET   GetRset();
  /// The same for the entries from Start, from 0, up to but not including
  /// End.
  PRSET   GetRset(INT4 Start, INT4 End);

  /// Puts the documents from Start, from 0, up to but not including End
  /// into set, which needs that many entries already.
  void    Fill(INT Start, INT End, PRSET set);
  void    Expand();
  /// Gives back the room that is not used.
  void    CleanUp();
  /// Makes room for exactly this many entries. If there are more, the last
  /// ones are lost.
  void    Resize(const INT Entries);
  /// Makes room for at least Entries entries without shrinking.
  void   Reserve(const INT Entries) { if (Entries > MaxEntries) Resize(Entries); }
  INT     GetTotalEntries() const;
  /// How often the words were found, in all documents together.
  INT     GetHitTotal() const;
  /// Works out the scores from how often each document has the word, and
  /// how few documents have it, times TermWeight.
  void    ComputeScores(const INT TermWeight);
  /// Multiplies all scores by Factor.
  void    MultiplyScores(const DOUBLE Factor);
  void    Or(const OPOBJ& OtherIrset);
  void    And(const OPOBJ& OtherIrset);
  void    AndNot(const OPOBJ& OtherIrset);
  /// Adds the entries of another result at the end, even if they are of the
  /// same documents.
  void    Concat(const OPOBJ& OtherIrset);
#ifdef DO_HIGHLIGHTING
  //Near is hardcoded to be 50 characters
  void    Near(const OPOBJ& OtherIrset) { CharProx(OtherIrset, 50); }
  void    CharProx(const OPOBJ& OtherIrset, const INT Distance);
#endif
  /// Sorts by score, the highest first. Documents with the same score stay
  /// in the order of the database.
  void    SortByScore();
  /// Sorts by the place in the table of documents.
  void    SortByIndex();
  /// Marks the result of a word that is too common to be in the index. It
  /// says nothing about which documents match, so INDEX::Search() leaves it
  /// out of an "and" instead of finding nothing.
  void    SetIgnored(const GDT_BOOLEAN NewIgnored) { Ignored = NewIgnored; }
  /// Whether SetIgnored() has marked this result.
  GDT_BOOLEAN IsIgnored() const { return Ignored; }
  void    SetParent(PIDBOBJ const NewParent);
  /// The highest score.
  DOUBLE  GetMaxScore();
  /// The lowest score. After MultiplyScores(), it is never more than 0.
  DOUBLE  GetMinScore();
  IDBOBJ* GetParent() const;
  /// Notes for each entry which database of a virtual one it is from.
  void    StoreDbNum(const INT DbNum);
  /// Notes for each entry which table of documents it is from.
  void    SetMdt(MDT& NewMdt);
  /// Prints the result to standard error, to look for mistakes.
  void    Dump();
  /// Frees the entries.
  ~IRSET();

  //	void LoadTable(const STRING& FileName);
  //	void SaveTable(const STRING& FileName);
private:
  /// Gives the table to the caller, who frees it with delete []. The result
  /// is empty afterwards.
  IRESULT* StealTable();
  IRESULT* Table;
  INT      TotalEntries;
  INT      MaxEntries;
  IDBOBJ*  Parent;
  INT      ScoreSort;
  DOUBLE   MaxScore,MinScore;
  GDT_BOOLEAN Ignored = GDT_FALSE;
  // Add date & time of search
};

typedef IRSET* PIRSET;

#endif
