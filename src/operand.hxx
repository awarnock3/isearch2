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
File:		operand.hxx
Version:	1.00
Description:	Class OPERAND - Query Operand
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/
// ISEARCH2-CLEANUP: processed 2026-08-05
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef OPERAND_HXX
#define OPERAND_HXX

#include "defs.hxx"   // BUGFIX #1: was commented out; INT/TypeOperand below need it.
#include "string.hxx" // BUGFIX #1: was commented out; OPOBJ's interface needs it.
#include "opobj.hxx"  // BUGFIX #1: was commented out; base class, ATTRLIST/PATTRLIST.

// A leaf query operand (a search term) that carries its own ATTRLIST
// (e.g. Bib-1 search attributes) alongside the base OPOBJ interface.
// Distinguished from operators (see src/operator.hxx) by GetOpType()
// returning TypeOperand.
class OPERAND : public OPOBJ {
public:
	/// An operand without attributes.
	OPERAND();
	/// Always TypeOperand.
	INT GetOpType() const { return TypeOperand; };
	/// Copies the attributes only.
	virtual OPOBJ& operator=(const OPOBJ& OtherOp);
	/// Sets the attributes, such as the field and the weight.
	virtual void SetAttributes(const ATTRLIST& NewAttributes);
	/// Copies the attributes.
	virtual void GetAttributes(PATTRLIST AttributesBuffer) const;
	/// Nothing to free.
	virtual ~OPERAND();
private:
	ATTRLIST Attributes;
};

typedef OPERAND* POPERAND;

#endif
