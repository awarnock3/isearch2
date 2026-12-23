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

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef _GSTACK_HXX_
#define _GSTACK_HXX_

#include "gdt.h"
#include "glist.hxx"

/*
   Define some useful derived stack stuff
*/

// A LIFO stack of untyped GATOM* pointers, backed by its own GLIST
// (Stack) and a CurrentIndex cursor onto its current top cell. The
// "public GLIST" base class below is unused dead weight -- every
// GSTACK method operates on the Stack member, never on the inherited
// GLIST's own Head/Tail/Length -- but removing it is a signature
// change (GENERAL step 4 header freeze); see
// docs/BUG_CATALOG.md#srcgstackhxx for why this turn documented it
// instead of fixing it.
class GSTACK : public GLIST {
public:
  /// An empty stack.
  GSTACK();
  /// The number of entries.
  INT GetSize();
  /// The top entry, which stays there. Null if the stack is empty.
  GATOM* Top();
  /// Puts an entry on top. The stack does not own it.
  void Push(GATOM* a);
  /// Takes the top entry off. Null if the stack is empty.
  GATOM* Pop();
private:
  GLIST Stack;
  GPOSITION* CurrentIndex;
};


#endif /* _GSTACK_HXX_ */

