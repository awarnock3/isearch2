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
File:		sterm.hxx
Version:	1.00
Description:	Class STERM - String Search Term
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/
// ISEARCH2-CLEANUP: processed 2026-08-06
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef STERM_HXX
#define STERM_HXX

#include "defs.hxx"    // BUGFIX #1: was commented out; below needs it transitively.
#include "string.hxx"  // BUGFIX #1: was commented out; STRING/PSTRING below need it.
#include "termobj.hxx" // BUGFIX #1: was commented out; base class.

// A concrete search term (a single word/phrase) operand -- the leaf
// TERMOBJ subclass that actually stores the query text.
class STERM : public TERMOBJ {
public:
	// BUGFIX #2: un-hides TERMOBJ::operator= (itself exposing
	// OPERAND::operator=, per BUGFIX #2 in src/termobj.hxx). Same
	// "-Woverloaded-virtual" pattern as TERMOBJ/OPERATOR: STERM's own
	// operator=(const OPOBJ&) override below doesn't stop the compiler
	// from also implicitly generating operator=(const STERM&), which
	// hides it from ordinary lookup. Each derived class needs its own
	// using declaration -- it doesn't propagate from TERMOBJ's.
	using TERMOBJ::operator=;
	/// An empty term.
	STERM();
	/// A copy that the caller has to delete.
	OPOBJ* Duplicate() const;
	/// Copies the text and the attributes.
	OPOBJ& operator=(const OPOBJ& OtherOp);
	/// Sets the word or phrase.
	void SetTerm(const STRING& NewTerm);
	/// Copies the word or phrase.
	void GetTerm(PSTRING StringBuffer) const;
	/// Nothing to free.
	~STERM();
private:
	STRING Term;
};

typedef STERM* PSTERM;

#endif
