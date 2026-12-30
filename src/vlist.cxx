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
File:		vlist.cxx
Version:	1.00
Description:	Class VLIST - Doubly Linked Circular List Base Class
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include "vlist.hxx"

VLIST::VLIST() {
  Next = this;	// a circle of one
  Prev = this;
}


// BUGFIX #1: see docs/BUG_CATALOG.md. A copied node becomes the sole
// member of its own new one-node circle -- VLIST carries no other
// state, so this is identical to default-construction. The source's
// own Next/Prev links are deliberately never read: splicing this node
// into someone else's circle needs AddNode()'s bookkeeping, not a
// blind pointer copy.
VLIST::VLIST(const VLIST&) {
  Next = this;
  Prev = this;
}


// BUGFIX #1 (continued): same new-circle-of-one semantics as the copy
// constructor above. Detaches this node from whatever circle it
// currently belongs to first -- otherwise its old neighbors would be
// left pointing at a node that's no longer really part of their
// circle. Self-assignment is safe throughout since the source's
// members are never read.
VLIST&
VLIST::operator=(const VLIST&) {
  if (Next != this) {
    Prev->Next = Next;
    Next->Prev = Prev;
  }
  Next = this;
  Prev = this;
  return *this;
}


//SIZE_T VLIST::GetTotalEntries() const {
INT
VLIST::GetTotalEntries() const {
  //	SIZE_T x = 0;
  INT x = 0;
  VLIST* p = Next;
  while (p != this) {
    x++;
    p = p->Next;
  }
  return x;
}

void 
VLIST::AddNode(VLIST* NewEntryPtr) {
  Prev->Next = NewEntryPtr;	// set last node to point to new node
  NewEntryPtr->Prev = Prev;	// set new node to point to last node
  Prev = NewEntryPtr;		// set top node to point to new node
  NewEntryPtr->Next = this;	// set new node to point to top node
}


VLIST* 
//VLIST::GetNodePtr(const SIZE_T Index) const {
VLIST::GetNodePtr(const INT Index) const {
  //  SIZE_T x = 1;
  INT x = 1;
  VLIST* p = Next;	// start at first real node
  while (p != this) {	// exit when we reach full circle
    if (x == Index) {
      return p;	// found it
    }
    p = p->Next;
    x++;
  }
  return nullptr;	// Index was never matched
}


VLIST* 
VLIST::GetNextNodePtr() const {
  return Next;
}


void 
VLIST::Clear() {
  if (this->Next != this) {
    Prev->Next = nullptr;	// disattach circle to isolate nodes
    Prev = nullptr;
    delete this->Next;	// delete all subsequent nodes
    Next = this;	// reattach circle of one
    Prev = this;
  }
}


void 
//VLIST::EraseAfter(const SIZE_T Index) {
VLIST::EraseAfter(const INT Index) {
  VLIST* p = VLIST::GetNodePtr(Index);
  if (p) {
    if (p->Next != this) {
      Prev->Next = nullptr;	// disattach circle to isolate nodes
      Prev = nullptr;
      delete p->Next;	// delete all subsequent nodes
      p->Next = this;	// reattach circle
      this->Prev = p;
    }
  }
}


void 
VLIST::Reverse() {
  VLIST* p = this;
  VLIST* nextp;
  VLIST* temp;
  do {
    nextp = p->Next;
    temp = p->Prev;	// reverse pointers
    p->Prev = p->Next;
    p->Next = temp;
    p = nextp;
  } while (p != this);
}


// Contract (documented, not enforced -- see docs/BUG_CATALOG.md
// #srcvlisthxx, "Found but out of scope", and #srcvlistcxx): every node
// reachable from `this` via Next -- other than `this` itself -- must be
// heap-allocated, and `this` must be the *only* entry point into the
// circle ever deliberately destroyed (via delete, or by going out of
// scope). Violating this (e.g. multiple stack-allocated nodes of the
// same circle each destroyed independently) cascades an invalid
// `delete` onto a stack address -- confirmed to crash ("double free or
// corruption") while writing this file's tests. No live call site in
// this tree violates the contract: FCT/STRLIST anchors are stack- or
// member-allocated but always torn down through exactly one entry point
// (Clear(), EraseAfter(), or the anchor's own destructor); every node
// they attach via AddNode()/AddEntry() is heap-allocated via `new`.
// Left as a documented contract rather than hardened against misuse:
// there's no reliable way to distinguish a heap- from a stack-allocated
// VLIST* at runtime without extra per-node bookkeeping that no current
// caller needs.
VLIST::~VLIST() {
  // Disattach from previous node
  if (Prev != nullptr)
    Prev->Next = nullptr;
  // BUGFIX #2 (docs/BUG_CATALOG.md#srcvlistcxx): each node deleted the next
  // one from its own destructor, which needs more stack for every node. With
  // 200,000 of them the program crashed. Delete them one after the other.
  VLIST* p = Next;
  while (p) {
    VLIST* After = p->Next;
    p->Next = nullptr;
    p->Prev = nullptr;
    delete p;
    p = After;
  }
}
