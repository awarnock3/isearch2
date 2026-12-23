// $Id: fpt.hxx,v 1.4 1998/05/12 16:49:03 cnidr Exp $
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
File:		fpt.hxx
Version:	1.00
$Revision: 1.4 $
Description:	Class FPT - File Pointer Table
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

#ifndef FPT_HXX
#define FPT_HXX

#include "defs.hxx"
#include "string.hxx"
#include "common.hxx"
#include "fprec.hxx"

typedef PFILE* PPFILE;
// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// File Pointer Table: a small LRU cache of open FILE* handles, so
// repeatedly ffopen()-ing the same file reuses an already-open handle
// instead of paying a real open() every time. ffclose() only marks an
// entry as logically closed (available for reuse); the physical
// fclose() is deferred to CloseAll(), an LRU eviction, or a genuine
// open-mode change -- see ffopen()'s cache-hit branches.
class FPT {
public:
  /// A table for a few files less than the system lets a program open.
  FPT();
  /// A table for TableSize files.
  FPT(const INT TableSize);
  // BUGFIX #1: FPT owns a heap-allocated FPREC* Table array, where each
  // entry caches a live FILE*, but declared no copy constructor and no
  // operator= at all -- not even a hand-written one -- so the
  // compiler-generated ones did a member-wise shallow copy. Confirmed
  // to double-free Table under ASan (surfacing inside CloseAll() during
  // destruction). Made explicitly non-copyable rather than deep-copied:
  // copying a table of open file handles has no single obviously-
  // correct meaning (duplicate the descriptor? reopen by name? leave
  // the copy closed?), the same reasoning as MDT's non-copyable choice
  // this batch. See docs/BUG_CATALOG.md.
  /// Not possible: the table owns its open files.
  FPT(const FPT&) = delete;
  /// Not possible: the table owns its open files.
  FPT& operator=(const FPT&) = delete;
  PFILE ffopen(const STRING& FileName, const CHR *Type);
  /// Notes that the file is no longer needed. It stays open, in case
  /// ffopen() is asked for it again. A file that is not in the table is
  /// closed.
  INT   ffclose(FILE *FilePointer);
  /// Closes the files that ffclose() was called for, and forgets the
  /// others, which stay open.
  void  CloseAll();
  /// Calls CloseAll() and frees the table.
  ~FPT();

private:
  /// Makes the table.
  void   Init(const INT TableSize);
  /// The number, from 1, of the entry with this file name, or 0.
  INT    Lookup(const STRING& FileName);
  /// The number, from 1, of the entry with this open file, or 0.
  INT    Lookup(const FILE *FilePointer);
  /// Makes an entry the one that was used last.
  void   HighPriority(const INT Index);
  /// Makes an entry the one that was not used for the longest time.
  void   LowPriority(const INT Index);
  FPREC *Table;
  INT    TotalEntries;
  INT    MaximumEntries;
};

typedef FPT* PFPT;

#endif
