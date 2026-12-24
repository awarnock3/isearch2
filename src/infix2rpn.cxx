/* $Id: infix2rpn.cxx,v 1.11 1998/05/12 16:49:08 cnidr Exp $ */
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery
and Retrieval, 1995.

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
File:		infix2rpn.cxx
Version:	1.02
$Revision: 1.11 $
Description:	Class INFIX2RPN - translates an INFIX query to RPN
Author:
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include <string.h>

#include "infix2rpn.hxx"
#include "operator.hxx"


// BUGFIX #1 (docs/BUG_CATALOG.md#srcinfix2rpncxx): this left the result of
// InputParsedOK() uninitialized.
INFIX2RPN::INFIX2RPN() : ParsedOK(GDT_FALSE) {
  strcpy(DefaultOp,"AND");
}


INFIX2RPN::INFIX2RPN(const STRING &StrInput, STRING *StrOutput) {
  strcpy(DefaultOp,"AND");
  Parse(StrInput, StrOutput);
}


INFIX2RPN::INFIX2RPN(const STRING &StrInput, STRING *StrOutput,
		     const CHR *Op) {
  // BUGFIX #2: this used to strcpy(DefaultOp, Op) directly, with no
  // length check against DefaultOp's fixed MAX_OP_LEN (8) bytes --
  // confirmed a real stack-buffer-overflow with a standalone repro
  // (an Op longer than 7 characters overflows DefaultOp). SetDefaultOp()
  // already has the correct bounds check (falls back to "AND" if Op is
  // too long); just delegate to it instead of duplicating/skipping the
  // check. See docs/BUG_CATALOG.md#srcinfix2rpncxx.
  SetDefaultOp(Op);
  Parse(StrInput, StrOutput);
}


// The standard name of an operator, or "" if Token is something else.
/// The name of an operator, such as AND for "&&", or an empty string if
/// Token is not one.
static STRING
OperatorName(const STRING &Token) {
  if ( (Token ^= "AND") || (Token == "&&") )
    return "AND";
  if ( (Token ^= "OR") || (Token == "||") )
    return "OR";
  if ( (Token ^= "ANDNOT") || (Token == "&!") )
    return "ANDNOT";
  if (OPERATOR::IsNear(Token))
    return Token;	// it may have a distance: near/5
  return "";
}


// Moves the operators since the last "(" from Stack to Output.
/// Moves the operators from the stack to the output, down to the last open
/// parenthesis.
static void
PopOperators(STRSTACK *Stack, STRING *Output) {
  STRING Op;
  while (Stack->Examine(&Op) && Op != "(") {
    Stack->Pop(&Op);
    *Output += " ";
    *Output += Op;
  }
}


// BUGFIX #3 (docs/BUG_CATALOG.md#srcinfix2rpncxx): written again. The only
// check was that there was one operator less than there were terms, and there
// was no operator between a term and a "(": "a (b or c)" was (a AND b) OR c.
void 
INFIX2RPN::Parse(const STRING &StrInput, STRING *StrOutput) {
  TOKENGEN Tokens(StrInput);
  STRSTACK Stack;		// operators and "(" that wait for their turn
  STRING   Token, Last, Output, Error, Name, Tmp;
  GDT_BOOLEAN WantOperand = GDT_TRUE;
  INT      Depth = 0;		// of parentheses

  *StrOutput = "";
  ErrorMessage = "";
  ParsedOK = GDT_FALSE;

  const INT Size = Tokens.GetTotalEntries();
  for (INT i = 1; i <= Size; i++, Last = Token) {
    Tokens.GetEntry(i, &Token);
    Name = OperatorName(Token);

    if (Name != "") {
      if (WantOperand) {
	Error = "There must be a word before \"";
	Error += Token;
	Error += "\".";
	RegisterError(Error);
	return;
      }
      PopOperators(&Stack, &Output);
      Stack.Push(Name);
      WantOperand = GDT_TRUE;
      continue;
    }

    if (Token == ")") {
      if (Depth == 0) {
	RegisterError("There is a \")\" without a \"(\".");
	return;
      }
      if (WantOperand) {
	Error = "There must be a word between \"";
	Error += Last;
	Error += "\" and \")\".";
	RegisterError(Error);
	return;
      }
      PopOperators(&Stack, &Output);
      Stack.Pop(&Tmp);		// the "("
      Depth--;
      continue;
    }

    // "a and not b" looked for the word "not".
    if ( (Token ^= "NOT") && OperatorName(Last) == "AND" ) {
      Stack.Pop(&Tmp);
      Stack.Push("ANDNOT");
      continue;
    }

    if (Token == "!") {
      RegisterError("For \"but not\", write andnot. "
		    "Put other text with a \"!\" in quotes.");
      return;
    }
    if (Last == ")" && Token.GetChr(1) == ':') {
      RegisterError("A weight goes with one word or phrase, "
		    "not with parentheses.");
      return;
    }

    if (!WantOperand) {
      // Two operands in a row
      PopOperators(&Stack, &Output);
      Stack.Push(DefaultOp);
    }
    if (Token == "(") {
      Stack.Push("(");
      Depth++;
      WantOperand = GDT_TRUE;
      continue;
    }
    if (Token.GetChr(Token.GetLength()) == '/') {
      Error = "There must be a word or a phrase right after \"";
      Error += Token;
      Error += "\".";
      RegisterError(Error);
      return;
    }
    if (Output != "")
      Output += " ";
    Output += Token;
    WantOperand = GDT_FALSE;
  }

  if (Size == 0) {
    RegisterError("The query is empty.");
    return;
  }
  if (WantOperand) {
    Error = "There must be a word after \"";
    Error += Last;
    Error += "\".";
    RegisterError(Error);
    return;
  }
  if (Depth > 0) {
    RegisterError("There is a \"(\" without a \")\".");
    return;
  }
  PopOperators(&Stack, &Output);
  *StrOutput = Output;
  ParsedOK = GDT_TRUE;
}


GDT_BOOLEAN 
INFIX2RPN::InputParsedOK(void) {
  return ParsedOK;
}


void 
INFIX2RPN::RegisterError(const STRING &Error) {
  ErrorMessage = Error;
}


GDT_BOOLEAN 
INFIX2RPN::GetErrorMessage(STRING *Error) const {
  if (ErrorMessage != "") {
    *Error = ErrorMessage;
    return GDT_TRUE;
  }
  else
    return GDT_FALSE;
}


void 
INFIX2RPN::SetDefaultOp(const CHR *Op) {
  if (strlen(Op) < MAX_OP_LEN)
    strcpy(DefaultOp,Op);
  else
    strcpy(DefaultOp,"AND");
  return;
}


void 
INFIX2RPN::GetDefaultOp(CHR *Op) {
  strcpy(Op,DefaultOp);
  return;
}
