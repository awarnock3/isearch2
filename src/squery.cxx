/* $Id: squery.cxx,v 1.10 2001/02/23 16:57:33 cnidr Exp $ */
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery
and Retrieval, 1994-1999.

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
File:		squery.cxx
Version:	1.00
$Revision: 1.10 $
Description:	Class SQUERY - Search Query
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include <ctype.h>
#include "squery.hxx"

#include <memory>
#include <vector>

/// Constructs an empty query with no synonym thesaurus open.
SQUERY::SQUERY() {
  Thesaurus = nullptr;
}


/// Copy-constructs Opstack/c_kwaqs_term from OtherSquery; the copy
/// starts with no thesaurus of its own (see BUGFIX #1) regardless of
/// whether OtherSquery has one open.
SQUERY::SQUERY(const SQUERY& OtherSquery) {
  Opstack = OtherSquery.Opstack;
  c_kwaqs_term = OtherSquery.c_kwaqs_term;
  Thesaurus = nullptr;
}


SQUERY&
SQUERY::operator=(const SQUERY& OtherSquery) {
  Opstack = OtherSquery.Opstack;
  // BUGFIX #1, continued: c_kwaqs_term was never copied at all here
  // (only Opstack and the buggy Thesaurus alias below were) -- found
  // while fixing the copy constructor above; a real, separate
  // incomplete-copy bug, confirmed by inspection (SetKWAQSTerm()/
  // GetKWAQSTerm() are real, meaningful accessors for this member, not
  // dead code).
  c_kwaqs_term = OtherSquery.c_kwaqs_term;
  // BUGFIX #1, continued: this used to be `Thesaurus =
  // OtherSquery.Thesaurus;`, aliasing the source's pointer -- both
  // objects then shared one THESAURUS* that only one CloseThesaurus()
  // call could safely free (confirmed heap-use-after-free under ASan),
  // and `this`'s own previous Thesaurus (if any) was silently leaked by
  // the overwrite. Matches the copy constructor's "starts with no
  // thesaurus" semantics: free this's own previous one first, then
  // leave it null rather than sharing the source's.
  if (Thesaurus)
    delete Thesaurus;
  Thesaurus = nullptr;
  return *this;
}


void 
SQUERY::SetOpstack(const OPSTACK& NewOpstack) {
  Opstack = NewOpstack;
}


void 
SQUERY::GetOpstack(POPSTACK OpstackBuffer) const {
  *OpstackBuffer = Opstack;
}


// Removes the quotes around a phrase. Returns GDT_FALSE, and changes
// nothing, if there is not one at each end.
/// Takes off the quotes around a term. False if it has none.
static GDT_BOOLEAN
StripQuotes(STRING *Term) {
  const STRINGINDEX Length = Term->GetLength();
  if (Length < 2 || Term->GetChr(1) != '"' || Term->GetChr(Length) != '"')
    return GDT_FALSE;
  Term->EraseAfter(Length - 1);
  Term->EraseBefore(2);
  return GDT_TRUE;
}


// Moves the weight at the end of a word or a phrase, as in apple:5 and
// "a b":-1, to Weight. Returns GDT_FALSE, and changes nothing, if there is none.
// BUGFIX #8 (docs/BUG_CATALOG.md#srcsquerycxx): anything after a colon was a
// weight, so "re:invent" looked for "re"; and a phrase could not have a
// negative one.
/// Takes a weight such as ":2" off the end of a term. False if it has none.
static GDT_BOOLEAN
SplitWeight(STRING *Term, STRING *Weight) {
  const STRINGINDEX Length = Term->GetLength();
  const STRINGINDEX Colon = Term->SearchReverse(':');
  if (Colon < 2)
    return GDT_FALSE;
  STRINGINDEX i = Colon + 1;
  if (Term->GetChr(i) == '-' || Term->GetChr(i) == '+')
    i++;
  if (i > Length)
    return GDT_FALSE;
  for (; i <= Length; i++)
    if (!isdigit((unsigned char)Term->GetChr(i)))
      return GDT_FALSE;
  *Weight = *Term;
  Weight->EraseBefore(Colon + 1);
  Term->EraseAfter(Colon - 1);
  return GDT_TRUE;
}


// Reads one term of a query: [field/]word[*][:weight], where word may be a
// phrase in quotes.
/// Reads a word of a query, such as "title/cat*:2", with its field, its
/// star and its weight.
static void
ParseTerm(STRING Text, STERM *Sterm) {
  ATTRLIST Attributes;
  STRING   Weight;

  // Not the colon in a phrase: "a:5"
  if (Text.GetChr(Text.GetLength()) != '"' && SplitWeight(&Text, &Weight))
    Attributes.AttrSetTermWeight(Weight);

  // BUGFIX #5 (docs/BUG_CATALOG.md#srcsquerycxx): the closing quote was
  // left on here.
  if (StripQuotes(&Text)) {
    Attributes.AttrSetExact();
  } else {
    // Only the first / is for a field.
    // BUGFIX #7 (docs/BUG_CATALOG.md#srcsquerycxx): not in a quoted phrase:
    // "and/or" was a search for "or" in a field named "and".
    const STRINGINDEX Slash = Text.Search("/");
    if (Slash > 0) {
      STRING Field = Text;
      Field.EraseAfter(Slash - 1);
      Attributes.AttrSetFieldName(Field);
      Text.EraseBefore(Slash + 1);
    }
    if (StripQuotes(&Text))
      Attributes.AttrSetExact();
  }

  if (Text.GetChr(Text.GetLength()) == '*') {
    Attributes.AttrSetRightTruncation(GDT_TRUE);
    Text.EraseAfter(Text.GetLength() - 1);
  }
  Sterm->SetTerm(Text);
  Sterm->SetAttributes(Attributes);
}


/// Takes words and phrases without operators. A document matches if it has
/// any of them.
void 
SQUERY::SetTerm(const STRING& NewTerm) {
  TOKENGEN Tokens(NewTerm);
  STRING   Token;
  OPSTACK  Stack;
  OPERATOR Operator;

  Operator.SetOperatorType(OperatorOr);
  const INT Size = Tokens.GetTotalEntries();
  for (INT x = 1; x <= Size; x++) {
    STERM Sterm;
    Tokens.GetEntry(x, &Token);
    ParseTerm(Token, &Sterm);
    Stack << Sterm;
    if (x > 1)
      Stack << Operator;
  }
  SetOpstack(Stack);
}


/// Takes a query with each operator after its two operands: "a b OR c AND".
/// VIDB::CheckQuery() tells if the operators and terms do not add up.
void 
SQUERY::SetRpnTerm(const STRING& NewTerm) {
  TOKENGEN Tokens(NewTerm);
  STRING   Token;
  OPSTACK  Stack;

  const INT Size = Tokens.GetTotalEntries();
  for (INT x = 1; x <= Size; x++) {
    OPERATOR Operator;
    INT      Distance;
    Tokens.GetEntry(x, &Token);
    if (Token ^= "OR") {
      Operator.SetOperatorType(OperatorOr);
    } else if (Token ^= "AND") {
      Operator.SetOperatorType(OperatorAnd);
    } else if (Token ^= "ANDNOT") {
      Operator.SetOperatorType(OperatorAndNot);
    } else if (OPERATOR::IsNear(Token, &Distance)) {
      Operator.SetOperatorType(OperatorNear);
      Operator.SetDistance(Distance);
    } else {
      STERM Sterm;
      ParseTerm(Token, &Sterm);
      Stack << Sterm;
      continue;
    }
    Stack << Operator;
  }
  SetOpstack(Stack);
}


void 
SQUERY::GetTerm(PSTRING StringBuffer) const {
  *StringBuffer = "";
  OPSTACK Stack;
  GetOpstack(&Stack);
  // BUGFIX #10 (docs/BUG_CATALOG.md#srcsquerycxx): the last word came first.
  Stack.Reverse();
  POPOBJ OpPtr;
  ATTRLIST Attrlist;
  STRING S;
  INT Count = 0;
  while (Stack >> OpPtr) {
    if (OpPtr->GetOpType() == TypeOperand) {
      if (Count > 0) {
	StringBuffer->Cat(" ");
      }
      Count++;
      OpPtr->GetAttributes(&Attrlist);
      if (Attrlist.AttrGetFieldName(&S)) {
	if (S.GetLength() > 0) {
	  S += "/";
	  *StringBuffer += S;
	}
      }
      OpPtr->GetTerm(&S);
      if (Attrlist.AttrGetRightTruncation()) {
	S += "*";
      }
      if (S.Search(' ')) {
	S.Insert(1, "\"");
	S += "\"";
      }
      *StringBuffer += S;
      if (Attrlist.AttrGetTermWeight(&S)) {
	*StringBuffer += ":";
	*StringBuffer += S;
      }
    }
    delete OpPtr;
  }
}


void 
SQUERY::SetKWAQSTerm(STRING & kwaqs_string)
{
  c_kwaqs_term=kwaqs_string;
}


void 
SQUERY::GetKWAQSTerm(STRING *kwaqs_string) const
{
  *kwaqs_string=c_kwaqs_term;  
}


/// Opens (or replaces) this query's synonym thesaurus. Any previously
/// open thesaurus is freed first (see BUGFIX #4 -- calling this twice
/// without an intervening CloseThesaurus() used to leak the first one).
void
SQUERY::OpenThesaurus(const STRING& PathName, const STRING& FileName,
		      const LETTERFOLD Fold) {
  if (Thesaurus)
    delete Thesaurus;
  Thesaurus = new THESAURUS(PathName, FileName, Fold);
}


/// Closes and frees this query's thesaurus, if one is open; a no-op
/// otherwise.
void
SQUERY::CloseThesaurus() {
  // BUGFIX #3 (docs/BUG_CATALOG.md#srcsqueryhxx): Thesaurus was freed
  // but never reset to nullptr afterward, leaving it a dangling
  // pointer. This was already latent (a second CloseThesaurus() call,
  // or ExpandQuery()'s `if (!Thesaurus) return;` check, would then
  // operate on freed memory) but became load-bearing the moment
  // ~SQUERY() was fixed to free Thesaurus too (BUGFIX #2 below): every
  // normal OpenThesaurus()+CloseThesaurus()-paired SQUERY would
  // otherwise double-free at destruction.
  if (Thesaurus) {
    delete Thesaurus;
    Thesaurus = nullptr;
  }
}


namespace {

// A part of a query, in RPN order.
typedef std::vector<std::shared_ptr<OPOBJ>> RPNPART;

// Something that an operator can stand behind. A word has one part for itself
// and one for each synonym, so that a NEAR can go through them. Everything
// else has one part.
typedef std::vector<RPNPART> ALTERNATIVES;

void Append(RPNPART *Part, const RPNPART& Other) {
  Part->insert(Part->end(), Other.begin(), Other.end());
}

std::shared_ptr<OPOBJ> SynonymOr() {
  std::shared_ptr<OPERATOR> Or = std::make_shared<OPERATOR>();
  Or->SetOperatorType(OperatorOr);
  Or->SetSynonym(GDT_TRUE);
  return Or;
}

// All of them with an "or" between.
RPNPART Join(const ALTERNATIVES& Alternatives) {
  RPNPART Result;
  for (size_t x = 0; x < Alternatives.size(); x++) {
    Append(&Result, Alternatives[x]);
    if (x > 0)
      Result.push_back(SynonymOr());
  }
  return Result;
}

}  // namespace


/// Adds the synonyms of each word and phrase to the query, as if they were
/// written there with an "or" between and in parentheses. They get the field
/// and the weight of the word. A word with a * is left as it is.
// BUGFIX #9 (docs/BUG_CATALOG.md#srcsquerycxx): this used to make a list of
// words out of the query. Operators, phrases, weights and * were lost, and
// "-and" wanted all synonyms of a word at once.
void
SQUERY::ExpandQuery() {
  if (!Thesaurus)
    return;

  OPSTACK Stack;
  POPOBJ  Next;
  std::vector<ALTERNATIVES> Done;

  GetOpstack(&Stack);
  Stack.Reverse();
  while (Stack >> Next) {
    std::shared_ptr<OPOBJ> Op(Next);
    if (Op->GetOpType() == TypeOperator) {
      if (Done.size() < 2)
	return;		// VIDB::CheckQuery() says what is wrong.
      const ALTERNATIVES Right = Done.back();
      Done.pop_back();
      const ALTERNATIVES Left = Done.back();
      ALTERNATIVES Result;
      if (Op->GetOperatorType() == OperatorNear) {
	// It needs a word or a phrase on each side.
	for (const RPNPART& First : Left)
	  for (const RPNPART& Second : Right) {
	    RPNPART Part = First;
	    Append(&Part, Second);
	    Part.push_back(Op);
	    Result.push_back(Part);
	  }
      } else {
	RPNPART Part = Join(Left);
	Append(&Part, Join(Right));
	Part.push_back(Op);
	Result.push_back(Part);
      }
      Done.back() = Result;
      continue;
    }

    ALTERNATIVES Words(1, RPNPART(1, Op));
    ATTRLIST Attributes;
    if (Op->GetOperandType() == TypeTerm) {
      Op->GetAttributes(&Attributes);
      if (!Attributes.AttrGetRightTruncation()) {
	STRING  Word, Parent, Synonym;
	STRLIST Synonyms;
	Op->GetTerm(&Word);
	Thesaurus->GetParent(Word, &Parent);
	Thesaurus->GetChildren(Parent, &Synonyms);
	const INT Count = Synonyms.GetTotalEntries();
	for (INT x = 1; x <= Count; x++) {
	  Synonyms.GetEntry(x, &Synonym);
	  Synonym.Trim();
	  if (Synonym.GetLength() == 0 || Thesaurus->IsSame(Synonym, Word))
	    continue;
	  std::shared_ptr<STERM> Term = std::make_shared<STERM>();
	  ATTRLIST Own = Attributes;
	  if (Synonym.GetChr(Synonym.GetLength()) == '*') {
	    Own.AttrSetRightTruncation(GDT_TRUE);
	    Synonym.EraseAfter(Synonym.GetLength() - 1);
	  }
	  Term->SetTerm(Synonym);
	  Term->SetAttributes(Own);
	  Words.push_back(RPNPART(1, Term));
	}
      }
    }
    Done.push_back(Words);
  }

  OPSTACK Expanded;
  for (const ALTERNATIVES& Alternatives : Done)
    for (const std::shared_ptr<OPOBJ>& Op : Join(Alternatives))
      Expanded << *Op;
  SetOpstack(Expanded);
}


/// Frees Thesaurus if it's still open (see BUGFIX #2 -- a SQUERY that
/// called OpenThesaurus() and was destroyed without a matching
/// CloseThesaurus() used to leak it, and transitively its open file
/// handles). Safe to call after CloseThesaurus() too: Thesaurus is
/// nullptr in that case (BUGFIX #3), and `delete nullptr` is a no-op.
SQUERY::~SQUERY() {
  delete Thesaurus;
}
