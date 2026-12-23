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
File:		operator.cxx
Version:	1.00
Description:	Class OPERATOR - Query Operator
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/
// ISEARCH2-CLEANUP: processed 2026-08-06
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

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
#include "opobj.hxx"
#include "operand.hxx"
#include "operator.hxx"
#include "common.hxx"

OPERATOR::OPERATOR() {
	OperatorType = 0;
	Distance = DefaultDistance;
	Synonym = GDT_FALSE;
}

void OPERATOR::SetOperatorType(const INT NewOperatorType) {
	OperatorType = NewOperatorType;
}

OPOBJ* OPERATOR::Duplicate() const {
	POPOBJ Temp = new OPERATOR();
	*Temp = *this;
	return Temp;
}

OPOBJ& OPERATOR::operator=(const OPOBJ& OtherOp) {
	OperatorType = OtherOp.GetOperatorType();
	const OPERATOR* Other = dynamic_cast<const OPERATOR*>(&OtherOp);
	Distance = Other ? Other->Distance : (INT)DefaultDistance;
	Synonym = Other ? Other->Synonym : GDT_FALSE;
	return *this;
}

INT OPERATOR::GetOperatorType() const {
	return OperatorType;
}

OPERATOR::~OPERATOR() {
}

GDT_BOOLEAN OPERATOR::IsNear(const STRING& Token, INT* Distance) {
	CHR Text[16];
	if (Token.GetLength() >= (STRINGINDEX)sizeof(Text))
		return GDT_FALSE;
	Token.GetCString(Text, sizeof(Text));
	INT Number = DefaultDistance;
	if (Text[0] == '\0' || StrNCaseCmp(Text, "NEAR", 4) != 0)
		return GDT_FALSE;
	const char* Rest = (const char*)Text + 4;
	if (*Rest == '/') {
		const char* p = Rest + 1;
		Number = 0;
		do {
			if (!isdigit((unsigned char)*p) || Number > 100000)
				return GDT_FALSE;
			Number = Number * 10 + (*p - '0');
		} while (*++p);
	} else if (*Rest) {
		return GDT_FALSE;
	}
	if (Distance)
		*Distance = Number;
	return GDT_TRUE;
}
