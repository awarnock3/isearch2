// $Id: nfield.hxx,v 1.3 1998/05/12 16:49:13 cnidr Exp $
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
File:		nfield.hxx
Version:	1.00
$Revision: 1.3 $
Description:	Class NUMERICFLD - Data structures for numeric data
Author:		Jim Fullton, Jim.Fullton@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef NUMERICFLD_HXX
#define NUMERICFLD_HXX

#include "gdt.h"
#include "defs.hxx"

// One numeric-field entry: a document's byte offset (GlobalStart)
// paired with the numeric value found there, indexed for range/
// comparison search (see NLIST, src/nlist.hxx, which sorts and
// range-queries arrays of these).
class NUMERICFLD {
public:
  /// An empty entry.
  NUMERICFLD();
  /// The global position of the field.
  GPTYPE GetGlobalStart();
  /// Sets the global position of the field.
  void   SetGlobalStart(GPTYPE x);
  /// The number in the field.
  DOUBLE GetNumericValue();
  /// Sets the number in the field.
  void   SetNumericValue(DOUBLE x);
  /// Does nothing.
  ~NUMERICFLD();

private:
  GPTYPE GlobalStart;
  DOUBLE NumericValue;
};

typedef NUMERICFLD* PNUMERICFLD;

#endif
