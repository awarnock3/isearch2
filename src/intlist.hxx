// $Id: intlist.hxx,v 1.7 2000/02/04 23:39:22 cnidr Exp $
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

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*@@@
File:		intlist.hxx
Version:	1.00
$Revision: 1.7 $
Description:	Class INTERVALLIST - Utilities for lists of numeric intervals
Author:		Archie Warnock (warnock@clark.net), derived from J. Fullton's
                NLIST class
@@@*/

#ifndef INTERVALLIST_HXX
#define INTERVALLIST_HXX

#include <stdlib.h>
#include <time.h>
#include <iostream>

#include "gdt.h"
#include "defs.hxx"
#include "string.hxx"
#include "nfield.hxx"
#include "nlist.hxx"
#include "intfield.hxx"

// IntBlock tells LoadTable which sorted block to load - the blocks are
// sorted by start value, end value and global pointer
enum IntBlock { START_BLOCK, END_BLOCK, PTR_BLOCK };


/// Owns a heap-allocated, growable table of INTERVALFLD entries used
/// for numeric-interval range search. Non-copyable, matching
/// NUMERICLIST above: no live call site ever copies one (see
/// BUGFIX #1), so the copy constructor and operator= are both deleted
/// rather than given deep-copy semantics.
class INTERVALLIST
  : public NUMERICLIST
{
private:
    
  PINTERVALFLD table;      // the table of attribute/numeric data
  INT4         Count;      // count of items in table
  INT          Attribute;  // which USE attribute this table maps
  INT4         Pointer;    // current position
  INT4         MaxEntries; // current maximum size of table - see Resize()
  INT4         StartIndex;
  INT4         EndIndex;
  INT          Relation;   // what relation generated StartIndex, EndIndex
  STRING       FileName;   // the file which attributes/numeric data are in
  INT          Ncoords;    // Number of values in an entry
    
  //  These are called internally by Find
  //  SearchState  MemFind(DOUBLE Key, INT4 Relation, 
  //		       GDT_BOOLEAN ByStart, INT4 *Index);
  //  SearchState  DiskFind(STRING Fn, DOUBLE Key, INT4 Relation, 
  //			GDT_BOOLEAN ByStart, INT4 *Index);
  /// Does nothing, and finds nothing. All searches read from the file.
  SearchState  MemFind(DOUBLE Key, INT4 Relation, 
		       IntBlock FindBlock, INT4 *Index);
  /// Searches the file for Key among the first or the last values of the
  /// ranges. Find() describes the rest.
  SearchState  DiskFind(STRING Fn, DOUBLE Key, INT4 Relation, 
			IntBlock FindBlock, INT4 *Index);
  /// Does nothing, and finds nothing.
  SearchState  MemFind(GPTYPE Key, INT4 Relation, 
		       IntBlock FindBlock, INT4 *Index);
  /// The same for a global position, in the block that is sorted by it.
  SearchState  DiskFind(STRING Fn, GPTYPE Key, INT4 Relation, 
			IntBlock FindBlock, INT4 *Index);
  /// Whether Mid is the place that a search is looking for, between its
  /// neighbours LowerBound and UpperBound. If not, TOO_LOW or TOO_HIGH say
  /// on which side to go on.
  SearchState  IntervalMatcher(DOUBLE Key, DOUBLE LowerBound, 
			       DOUBLE Mid, DOUBLE UpperBound,
			       INT4 Relation, IntType Type);
  /// The same for global positions.
  SearchState  IntervalMatcher(GPTYPE Key, GPTYPE LowerBound, 
			       GPTYPE Mid, GPTYPE UpperBound,
			       INT4 Relation, IntType Type);

public:
  INTERVALLIST();
  INTERVALLIST(INT n);
  // BUGFIX #1 (docs/BUG_CATALOG.md#srcintlisthxx): INTERVALLIST owned
  // its own `table` (heap-allocated, freed in ~INTERVALLIST()) with no
  // user-declared copy constructor or operator= -- the compiler-
  // generated ones shallow-copied `table` (and, via NUMERICLIST's own
  // now-fixed copy semantics, would have hit the identical bug one
  // level up too), confirmed to cause a heap-use-after-free (ASan) on
  // copy. No live call site ever copies an INTERVALLIST, so it's made
  // explicitly non-copyable rather than given deep-copy semantics.
  /// Not possible: the list owns its table.
  INTERVALLIST(const INTERVALLIST&) = delete;
  /// Not possible: the list owns its table.
  INTERVALLIST& operator=(const INTERVALLIST&) = delete;
  /// Sorts by the first value of each range.
  void   SortByStart();              // sort numeric field items
  /// Sorts by the last value of each range.
  void   SortByEnd();                // sort numeric field items
  /// Sorts by global position.
  void   SortByGP();                 // sort numeric field items
  /// The highest first value. The list must not be empty.
  DOUBLE GetStartMaxValue();
  /// The lowest first value. The list must not be empty.
  DOUBLE GetStartMinValue();
  /// The highest last value. The list must not be empty.
  DOUBLE GetEndMaxValue();
  /// The lowest last value. The list must not be empty.
  DOUBLE GetEndMinValue();
  /// Adds entries from a file that is not sorted yet, as indexing writes
  /// it. Start must be 0, and End can be -1 for all. Returns how many there
  /// were.
  INT4   LoadTable(INT4 Start, INT4 End);
  /// Adds the entries from Start, from 0, to End from a sorted file. End
  /// can be -1 for all, and Offset says which of its three blocks to read.
  /// Returns how many there were.
  INT4   LoadTable(INT4 Start, INT4 End, IntBlock Offset);
  /// Writes the entries to the file, not as a block.
  void   WriteTable();
  /// Writes the entries as a block, at entry number Offset of the file.
  /// Block 0 begins with how many there are.
  void   WriteTable(INT Offset);
  /// The global position of entry i, from 0.
  GPTYPE GetGlobalStart(INT4 i) { return(table[i].GetGlobalStart()); }
  /// The first value of entry i, from 0.
  DOUBLE GetStartValue(INT i)   { return(table[i].GetStartValue()); }
  /// The last value of entry i, from 0.
  DOUBLE GetEndValue(INT i)     { return(table[i].GetEndValue()); }
  /// Sets how many values an entry has. It only says how much room to make.
  void   SetCoords(INT n)       { Ncoords = n; }
  /// What SetCoords() has set.
  INT    GetCoords()            { return Ncoords; }
  /// Sets the file to load from and write to.
  void   SetFileName(STRING s)  { FileName = s; }
  /// The same for a C string.
  void   SetFileName(CHR *s)    { FileName = s; }
  /// The number of entries.
  INT4   GetCount() { return(Count); }
  /// Makes room for more entries.
  void   Expand() { Resize(Count + (50*Ncoords)); }
  /// Gives back the room that is not used.
  void   Cleanup() { Resize(Count); }
  /// Makes room for exactly this many entries. If there are more, the last
  /// ones are lost.
  void   Resize( INT4 Entries);      // resize table to Entries size

  /// Searches the file Fn for the first or last entry whose value relates
  /// to Key as Relation says, in the block FindBlock. Index gets its
  /// number, from 0, or -1. TOO_LOW and TOO_HIGH say that Key is outside of
  /// all values.
  SearchState  Find(STRING Fn, DOUBLE Key, INT4 Relation, 
		    IntBlock FindBlock, INT4 *Index);
  /// The same for a global position.
  SearchState  Find(STRING Fn, GPTYPE Key, INT4 Relation, 
		    IntBlock FindBlock, INT4 *Index);

  /// The same in the file from SetFileName().
  SearchState  Find(DOUBLE Key, INT4 Relation, IntBlock FindBlock, 
		    INT4 *Index);
  /// The same for a global position in the file from SetFileName().
  SearchState  Find(GPTYPE Key, INT4 Relation, IntBlock FindBlock, 
		    INT4 *Index);

  /// Prints the entries, to look for mistakes.
  void         Dump();                     // dump numeric field data
  /// Prints the entries from start, from 0, up to but not including end.
  void         Dump(INT4 start, INT4 end); // dump numeric field data
  /// Frees the entries.
  ~INTERVALLIST();
};

typedef INTERVALLIST* PINTERVALLIST;
#endif



