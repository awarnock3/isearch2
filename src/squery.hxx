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
File:		squery.hxx
Version:	1.00
Description:	Class SQUERY - Search Query
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef SQUERY_HXX
#define SQUERY_HXX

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
#include "iresult.hxx"
#include "opobj.hxx"
#include "operand.hxx"
#include "termobj.hxx"
#include "sterm.hxx"
#include "rset.hxx"
#include "irset.hxx"
#include "opstack.hxx"
#include "operator.hxx"
#include "tokengen.hxx"
#include "thesaurus.hxx"

/// A parsed/parseable boolean search query (an OPSTACK of operators and
/// terms), with optional synonym expansion via an owned THESAURUS
/// (see OpenThesaurus()/CloseThesaurus()/ExpandQuery()). Copying an
/// SQUERY (via the copy constructor or operator=) always starts the
/// copy with no thesaurus of its own -- there's no defined meaning for
/// sharing or duplicating another SQUERY's open synonym-file state (see
/// BUGFIX #1).
class SQUERY {
public:
  SQUERY();
  // BUGFIX #1 (docs/BUG_CATALOG.md#srcsqueryhxx): SQUERY owns a
  // heap-allocated `Thesaurus` (via OpenThesaurus()) but declared no
  // copy constructor at all -- the compiler-generated one shallow-
  // copied `Thesaurus`, confirmed to cause a heap-use-after-free (ASan)
  // once both the original and the copy call CloseThesaurus(). The
  // existing operator= had the identical bug (see its definition in
  // squery.cxx). Fixed by adding a real copy constructor and by fixing
  // operator= to match: both copy Opstack/c_kwaqs_term but leave the
  // target's Thesaurus null rather than aliasing the source's.
  SQUERY(const SQUERY& OtherSquery);
  /// Copies the query, but not its synonyms.
  SQUERY& operator=(const SQUERY& OtherSquery);
  /// Sets the query as a stack of words and operators.
  void SetOpstack(const OPSTACK& NewOpstack);
  /// The query as a stack of words and operators.
  void GetOpstack(POPSTACK OpstackBuffer) const;
  void SetRpnTerm(const STRING& NewTerm);
  void SetTerm(const STRING& NewTerm);	// old style
  /// The words of the query with a space between them, without the
  /// operators.
  void GetTerm(PSTRING StringBuffer) const;	// old style
  /// Sets the text of the query as it was typed.
  void SetKWAQSTerm(STRING & kwaqs_string);
  /// The text of the query as it was typed.
  void GetKWAQSTerm(STRING *kstr) const;
  void OpenThesaurus(const STRING& Path, const STRING& Name,
		     const LETTERFOLD Fold = FOLD_STROKES);
  void CloseThesaurus();
  void ExpandQuery();
  ~SQUERY();

private:
  OPSTACK Opstack;
  STRING c_kwaqs_term;
  THESAURUS *Thesaurus;
};

typedef SQUERY* PSQUERY;

#endif
