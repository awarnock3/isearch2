// $Id: mergeunit.hxx,v 1.5 1998/05/12 16:49:13 cnidr Exp $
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

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*@@@
File:		mergeunit.hxx
Version:	1.00
$Revision: 1.5 $
Description:	Class MERGEUNIT
Author:		Jim Fullton, MCNC/CNIDR
@@@*/



#ifndef MERGEUNIT_HXX
#define MERGEUNIT_HXX

#include <vector>
#include "defs.hxx"
#include "largefile.hxx"
#include "filemap.hxx"
#include "idbobj.hxx"

/// One part of an index during a merge: hands out the part's word
/// positions in order, each with the text it is sorted by. Positions and
/// texts are read in blocks of SetLoadLimit() entries.
///
/// Non-copyable (BUGFIX #1, docs/BUG_CATALOG.md, src/mergeunit.hxx).
class MERGEUNIT{

 public:
  /// A unit without a file. Initialize() gives it one.
  MERGEUNIT();
  /// Not possible: the unit owns its buffers.
  MERGEUNIT(const MERGEUNIT&) = delete;
  /// Not possible: the unit owns its buffers.
  MERGEUNIT& operator=(const MERGEUNIT&) = delete;

  /// Memory used per entry, to choose a load limit by.
  enum { EntrySize = sizeof(GPTYPE) + StringCompLength + 1 + sizeof(SIZE_T) };
  /// Sets how many words to have in memory at a time.
  void        SetLoadLimit(const SIZE_T NewLimit);

  /// The same as INDEX::SetBlankMarks(). Before Initialize().
  void        SetBlankMarks(const GDT_BOOLEAN Blank) { MarksAreBlank = Blank; }
  /// The same as INDEX::SetFoldAccents(). Before Initialize().
  void        SetFoldAccents(const GDT_BOOLEAN Fold) { AccentsAreFolded = Fold; }

  /// Starts at the beginning of FileName. This, Next() and CopyRest()
  /// return false if a file could not be read or written; the reason has
  /// been printed then.
  GDT_BOOLEAN Initialize(const STRING& FileName, const PIDBOBJ DbParent,
			 FILEMAP *NewMap);
  /// True if there are no more entries.
  GDT_BOOLEAN Empty() const {
    return Position >= Gps.size() ? GDT_TRUE : GDT_FALSE;
  }
  /// The current entry, unless Empty().
  GPTYPE      GetGp() const { return Gps[Position]; }
  /// The text of the word that the unit is at, as SortWordIndex() compares
  /// it.
  const CHR  *GetKey() const { return Keys[Position].Text; }
  /// Goes to the next word. False at the end of the part.
  GDT_BOOLEAN Next();
  /// Writes the current entry and all after it.
  GDT_BOOLEAN CopyRest(FILE *Out);

private:
  struct KEY {
    CHR Text[StringCompLength + 1];
  };
  /// Reads the next positions from the part.
  GDT_BOOLEAN LoadGps();
  /// Reads the next positions and the text of their words. False at the end
  /// of the part.
  GDT_BOOLEAN Load();
  PIDBOBJ     Parent;
  FILEMAP    *Map;
  STRING      FileName;
  SIZE_T      Limit, Position;
  FOFF        Offset;			// of the next block in the file
  GDT_BOOLEAN MarksAreBlank = GDT_FALSE;
  GDT_BOOLEAN AccentsAreFolded = GDT_FALSE;
  std::vector<GPTYPE> Gps;
  std::vector<KEY>    Keys;
  std::vector<SIZE_T> Order;
};

typedef MERGEUNIT *PMERGEUNIT;
#endif
