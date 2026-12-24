/* $Id: iresult.hxx,v 1.5 1999/03/26 00:27:22 cnidr Exp $ */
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
File:		iresult.hxx
Version:	1.00
$Revision: 1.5 $
Description:	Class IRESULT - Internal Search Result
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef IRESULT_HXX
#define IRESULT_HXX

#include <math.h>

#include "defs.hxx"
#ifdef DO_HIGHLIGHTING
#include "fct.hxx"
#endif

// A search hit as tracked internally during scoring/merging (as
// opposed to RESULT, src/result.hxx, which is the externally-facing
// form materialized once a hit is finalized): just an MDT row index,
// running hit count and score, and -- for virtual databases -- which
// DbNum/MDT it came from.
class IRESULT {
public:
  /// An entry for no document yet.
  IRESULT();
  /// Copies every field, including Mdt; safe under self-assignment.
  IRESULT& operator=(const IRESULT& OtherIresult);
  /// Sets the document, by its number in the table of documents.
  void   SetMdtIndex(const INT NewMdtIndex);
  /// The number of the document in the table of documents, from 1.
  INT    GetMdtIndex() const;
  /// Sets how often the word was found in the document.
  void   SetHitCount(const INT NewHitCount);
  /// Adds one to how often the word was found.
  void   IncHitCount();
  /// Adds AddCount to how often the word was found.
  void   IncHitCount(const INT AddCount);
  /// How often the word was found in the document.
  INT    GetHitCount() const;
  /// Sets the score.
  void   SetScore(const DOUBLE NewScore);
  /// Adds to the score.
  void   IncScore(const DOUBLE AddScore);
  /// The score.
  DOUBLE GetScore() const;
#ifdef DO_HIGHLIGHTING
  void   SetHitTable(const FCT& NewHitTable);
  void   GetHitTable(PFCT HitTableBuffer) const;
  // Appends ResultRecord's HitTable entries onto this one's.
  void   AddToHitTable(const IRESULT& ResultRecord);
#endif
  /// Saves a reference to NewMdt (not a copy or an owned pointer).
  void   SetMdt(MDT& NewMdt);
  /// The table of documents that the number belongs to.
  MDT*   GetMdt() const;
  /// Sets which database of a virtual one the document is from.
  void   SetDbNum(const INT NewDbNum);
  /// Which database of a virtual one the document is from.
  INT    GetDbNum() const;
  /// Does nothing. The table of documents is not freed.
  ~IRESULT();
private:
  INT    MdtIndex;
  INT    HitCount;
  DOUBLE Score;
#ifdef DO_HIGHLIGHTING  
  PFCT   HitTable;
#endif
  INT    DbNum; // What virtual database did the record come from?
  MDT*   Mdt;   // Save the MDT pointer so we can retrieve the headline
                // from the right virtual database

};

// Defined here so the compiler can inline them: a search makes and copies
// tens of millions of IRESULTs (one per hit, then again while the table
// grows, merges and sorts), and an out-of-line call each time cost more
// than the work. With DO_HIGHLIGHTING the constructor, destructor and
// assignment also manage the hit table and stay in iresult.cxx.
inline void   IRESULT::SetMdtIndex(const INT NewMdtIndex) { MdtIndex = NewMdtIndex; }
inline INT    IRESULT::GetMdtIndex() const { return MdtIndex; }
inline void   IRESULT::SetHitCount(const INT NewHitCount) { HitCount = NewHitCount; }
inline void   IRESULT::IncHitCount() { HitCount++; }
inline void   IRESULT::IncHitCount(const INT AddCount) { HitCount += AddCount; }
inline INT    IRESULT::GetHitCount() const { return HitCount; }
inline void   IRESULT::SetScore(const DOUBLE NewScore) { Score = NewScore; }
inline void   IRESULT::IncScore(const DOUBLE AddScore) { Score += AddScore; }
inline DOUBLE IRESULT::GetScore() const { return Score; }
inline void   IRESULT::SetMdt(MDT& NewMdt) { Mdt = &NewMdt; }
inline MDT*   IRESULT::GetMdt() const { return Mdt; }
inline void   IRESULT::SetDbNum(const INT NewDbNum) { DbNum = NewDbNum; }
inline INT    IRESULT::GetDbNum() const { return DbNum; }
#ifndef DO_HIGHLIGHTING
inline IRESULT::IRESULT()
  : MdtIndex(0), HitCount(0), Score(0), DbNum(0), Mdt(nullptr) {}
inline IRESULT& IRESULT::operator=(const IRESULT& OtherIresult) {
  MdtIndex = OtherIresult.MdtIndex;
  HitCount = OtherIresult.HitCount;
  Score = OtherIresult.Score;
  DbNum = OtherIresult.DbNum;
  Mdt = OtherIresult.Mdt;
  return *this;
}
inline IRESULT::~IRESULT() {}
#endif

typedef IRESULT* PIRESULT;

#endif
