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
File:		opobj.hxx
Version:	1.00
Description:	Class OPOBJ - Operand/operator Base Class
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef OPOBJ_HXX
#define OPOBJ_HXX
/*
#include "defs.hxx"
#include "string.hxx"
#include "attrlist.hxx"
#include "idbobj.hxx"
#include "iresult.hxx"
*/
#include "defs.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "attr.hxx"
#include "strlist.hxx"
#include "attrlist.hxx"
#include "mdtrec.hxx"
#include "mdt.hxx"
#include "dfd.hxx"
#include "dfdt.hxx"
#include "fc.hxx"
#include "fct.hxx"
#include "df.hxx"
#include "dft.hxx"
#include "record.hxx"
#include "result.hxx"
#include "idbobj.hxx"
#include "result.hxx"
#include "iresult.hxx"

// Base class for every node OPSTACK (src/opstack.hxx) can hold: leaf
// operands (e.g. STERM, IRSET) and operators alike, so a query's
// infix-to-RPN evaluation can push/pop them polymorphically through
// one stack. Nearly every method here defaults to a no-op/zero return
// (deliberately, not an oversight -- overridden only by the subset of
// derived classes it actually applies to) except the four pure
// virtuals, which every derived class must implement. Next/SetNext/
// GetNext are OPSTACK's own private linked-list bookkeeping for the
// nodes it holds, not part of this class's public interface.
class OPOBJ {
friend class OPSTACK;
public:
	/// An object that is in no stack.
	OPOBJ();
	/// TypeOperator or TypeOperand.
	virtual INT GetOpType() const = 0;
	/// For an operand, whether it is a term or a set of results:
	/// TypeTerm or TypeRset.
	virtual INT GetOperandType() const = 0;
	/// A copy that the caller has to delete.
	virtual OPOBJ* Duplicate() const = 0;
	/// Copies another object of the same kind.
	virtual OPOBJ& operator=(const OPOBJ& OtherOp) = 0;
	/// Sets the attributes of an operand, such as its field and its
	/// weight.
	virtual void SetAttributes(const ATTRLIST& NewAttributes) { };
	/// Copies the attributes of an operand.
	virtual void GetAttributes(PATTRLIST AttributesBuffer) const { };
	/// Sets the text of a term.
	virtual void SetTerm(const STRING& NewTerm) { };
	/// Copies the text of a term.
	virtual void GetTerm(PSTRING StringBuffer) const { };
	/// Sets which operator this is, such as OperatorAnd.
	virtual void SetOperatorType(const INT OperatorType) { };
	/// Which operator this is, such as OperatorAnd.
	virtual INT GetOperatorType() const { return 0; };
	/// The number of results in a set.
	virtual INT GetTotalEntries() const { return 0; };
//	virtual void AddEntry(const IRESULT& ResultRecord, const INT AddHitCounts) { };
	/// Copies result number Index, from 1.
	virtual void GetEntry(const INT Index, PIRESULT ResultRecord) const { };
	/// Adds the results of another set to this one.
	virtual void Or(const OPOBJ& OtherIrset) { };
	/// Keeps the results that are also in the other set.
	virtual void And(const OPOBJ& OtherIrset) { };
	/// Keeps the results that are not in the other set.
	virtual void AndNot(const OPOBJ& OtherIrset) { };
	/// Does nothing in any class: NEAR is resolved before the search,
	/// by FTSINDEX::PrepareQuery().
	virtual void Near(const OPOBJ& OtherIrset) { };
	/// Sets the database that the results are from.
	virtual void SetParent(PIDBOBJ const NewParent) { };
	/// The database that the results are from.
	virtual PIDBOBJ GetParent() const { return 0; };
	/// Nothing to free. The next object in the stack stays.
	virtual ~OPOBJ();
private:
	/// Sets the object below this one in a stack.
	void SetNext(OPOBJ* const OpPtr);
	/// The object below this one in a stack.
	OPOBJ* GetNext() const;
	OPOBJ* Next;
};

typedef OPOBJ* POPOBJ;

#endif
