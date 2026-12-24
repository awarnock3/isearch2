// $Id: infix2rpn.hxx,v 1.7 1998/05/12 16:49:08 cnidr Exp $
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery and
Retrieval, 1995. 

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

#ifndef INFIX2RPN_HXX
#define INFIX2RPN_HXX

#include "gdt.h"
#include "defs.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "strlist.hxx"
#include "strstack.hxx"
#include "tokengen.hxx"

#define MAX_OP_LEN 8

// Translates a query with operators between the terms (AND, OR, ANDNOT, NEAR
// and parentheses) into RPN, as SQUERY::SetRpnTerm() takes it: "a and (b or
// c)" becomes "a b c OR AND". The query syntax was known as KWAQS, Kevin's
// Wacky Assed Query Syntax.
//
//   query    = operand { [operator] operand }
//   operand  = term | "(" query ")"
//   operator = AND | && | OR | || | ANDNOT | AND NOT | &! | NEAR | NEAR/n
//
// It is read from left to right: no operator goes before another. Where there
// is no operator, the default one is meant. The words may be in any case; in
// quotes they are terms.
class INFIX2RPN {

public:
  /// A parser whose default operator is "and".
  INFIX2RPN();
  /// The same, which calls Parse() at once.
  INFIX2RPN(const STRING &StrInput, STRING *StrOutput);
  /// Op is the default operator, see SetDefaultOp().
  INFIX2RPN(const STRING &StrInput, STRING *StrOutput, const CHR *Op);
  // StrOutput is empty if the query has an error.
  /// Turns a query such as "a or (b and c)" into RPN, "a b c AND OR".
  /// StrOutput is empty if the query has an error.
  void        Parse(const STRING &StrInput, STRING *StrOutput);
  /// True if the last Parse() found no error.
  GDT_BOOLEAN InputParsedOK(void);
  /// What was wrong, for the user. It may repeat words of the query: escape
  /// it before you put it in HTML or XML. GDT_FALSE if nothing was.
  GDT_BOOLEAN GetErrorMessage(STRING *Error) const;
  /// Op longer than MAX_OP_LEN-1 (7) characters falls back to "AND"
  /// rather than truncating or overflowing DefaultOp.
  void        SetDefaultOp(const CHR *Op);
  /// Caller-owned buffer; must be at least MAX_OP_LEN bytes.
  void        GetDefaultOp(CHR *Op);

private:
  /// Keeps the message for GetErrorMessage().
  void        RegisterError(const STRING &Error);
  GDT_BOOLEAN ParsedOK;
  STRING      ErrorMessage;
  CHR         DefaultOp[MAX_OP_LEN];
};


#endif //INFIX2RPN_HXX
