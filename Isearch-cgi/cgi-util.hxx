// $Id: cgi-util.hxx,v 1.3 1998/05/12 16:48:06 cnidr Exp $
/***********************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery and
Retrieval, 1996. 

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
File:          	cgi-util.hxx
Version:        1.04
$Revision: 1.3 $
Description:    CGI utilities
Authors:        Kevin Gamiel, kgamiel@cnidr.org
		Tim Gemma, stone@k12.cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-16
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef _CGIUTIL_HXX
#define _CGIUTIL_HXX

#include "gdt.h"
#include "string.hxx"
#include "common.hxx"
#include <stdio.h>
#include <stdlib.h>
#include <iostream>
#include <string>

#define CGI_MAXENTRIES 100
#define POST 0
#define GET 1

// Parses CGI form input (GET's QUERY_STRING or POST's stdin body,
// picked via REQUEST_METHOD) into up to CGI_MAXENTRIES name/value
// pairs at construction time, decoding %XX escapes and '+'-as-space
// along the way. See docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx for
// the confirmed, externally-reachable faults fixed in GetInput()
// (a client fully controls REQUEST_METHOD, CONTENT_LENGTH,
// QUERY_STRING, and the POST body).
class CGIAPP {
  PCHR name[CGI_MAXENTRIES];
  PCHR value[CGI_MAXENTRIES];
  INT entry_count;
  INT Method;
  /// Reads the fields of the form from the URL or the standard input.
  void GetInput();
  /// Splits the text of a form or of a URL into names and values.
  void AddFields(const std::string& Text, const bool IsQuery);

public:
  /// Reads the request. Ends the program if REQUEST_METHOD is missing or
  /// not known.
  CGIAPP();
  /// Prints all fields, to look for mistakes.
  void Display();
  /// The i'th field (from 0) in the order it was sent, or nullptr after the
  /// last. A field without a value ("a=") has an empty name, and its name as
  /// the value.
  PCHR GetName(INT4 i);
  /// The value of the i'th field, from 0, or null after the last.
  PCHR GetValue(INT4 i);
  /// The value of the first field with this name, or null.
  PCHR GetValueByName(const CHR *name);
  /// Frees the fields.
  ~CGIAPP();

};

/// Reads a POST body from stdin: CONTENT_LENGTH bytes if the web server gives
/// a length, otherwise everything up to end of file. Returns 0, or the HTTP
/// status with an Error for the user: 413 if there are more bytes than
/// ISEARCH_MAX_BODY says (1048576 if it is not set), 400 if CONTENT_LENGTH is no
/// number or if there are fewer.
INT ReadRequestBody(std::string* Body, STRING* Error);

/// Turns each "+" into a space, in place.
void plustospace(PCHR p);
/// Turns each "%41" or the like into its character, in place.
void unescape_url(PCHR p);
// BUGFIX note (docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx): out has no
// size parameter, so its caller must independently know this can write
// up to 3x strlen(url) bytes (every non-alnum, non-space input byte
// becomes a 3-byte %XX escape) -- easy to get wrong, and fixing it
// needs a signature change this turn left alone since there are
// currently no callers anywhere in the tree to get it wrong yet.
/// Writes url to out with "+" for spaces and "%41" or the like for all but
/// letters and digits. out needs room for three times the length.
void escape_url(PCHR url, PCHR out);
/// Turns each space into a "+", in place.
void spacetoplus(PCHR str);
/// The character for two hexadecimal digits.
CHR x2c(PCHR p);

/// Encodes Text for use in a URL's query string.
STRING UrlEncode(const STRING& Text);

// Path parameter extraction
/// Part number paramIndex, from 0, of the path in a URL, or an empty
/// string.
STRING ExtractPathParam(const CHR *pathInfo, INT paramIndex);

/// Encodes the path of a URL, or a part of what follows "ifetch?": all but
/// letters, digits and -._~/ become %41 or the like.
STRING UrlPath(const STRING& Text);

/// The number in Text, but not less than Lowest and not more than Highest.
/// Default if Text is null. 0 if it is not a number, unless Lowest is more.
INT NumberIn(const CHR *Text, INT Default, INT Lowest, INT Highest);

/// A button in a page of results, for the next page or the one before.
struct PAGEBUTTON {
  /// The program that the button calls, "isearch" or "ihtml".
  const CHR *Program;
  /// The folder of the programs in the URL, such as "cgi-bin".
  STRING CgiDir;
  /// The query, the element set and the database.
  STRING Query, ElementSet, Database;
  /// The kind of query: "SIMPLE" or "ADVANCED".
  const CHR *SearchType;
  /// Whether all words must be in a document.
  GDT_BOOLEAN All;
  /// The first result of the page, and how many are on a page.
  INT Start, MaxHits;
  /// The text of the button.
  STRING Label;
  /// Writes the button.
  void Print() const;
};

/// The path in the URL of a file below DOCUMENT_ROOT, such as /docs/a.html,
/// or null for any other file. It points into file.
const CHR *UrlOfFile(const CHR *file);

#endif
