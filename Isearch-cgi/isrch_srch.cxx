/* $Id: isrch_srch.cxx,v 1.13 2001/02/28 11:44:34 cnidr Exp $ */
/***********************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery
and Retrieval, 1996, 1997, 1998.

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
File:          	isrch_srch.cxx
Version:        1.04
$Revision: 1.13 $
Description:    CGI app that searches against Iindex-ed databases
Authors:        Kevin Gamiel, kgamiel@cnidr.org
		Tim Gemma, stone@k12.cnidr.org
		Monty Walls, mwalls@castor.oktax.state.ok.us
		Archie Warnock, warnock@clark.net
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-16
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include <iostream>
#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <string.h>
#ifdef UNIX
#include <sys/time.h>
#else
#include <time.h>
#endif

#include <locale.h>

#include "gdt.h"
#include "isearch.hxx"

#include "common.hxx"
#include "infix2rpn.hxx"
#include "dtreg.hxx"
#include "rcache.hxx"
#include "index.hxx"
#include "fprec.hxx"
#include "fpt.hxx"
#include "registry.hxx"
#include "idb.hxx"
#include "vidb.hxx"
#include "tokengen.hxx"
#include "infix2rpn.hxx"
#include "config.hxx"
#include "cgi-util.hxx"

#define SEARCH_TYPE(n)		((n) & SEARCH_TYPE_MASK)
#define SEARCH_CLASS(n)		((n) & SEARCH_CLASS_MASK)

#define SEARCH_TYPE_MASK	0xf0
#define SEARCH_CLASS_MASK	0x0f

#define SIMPLE 			0x10
#define ADVANCED 		0x20
#define BOOLEAN 		0x30

#define BOOLEAN_AND		0x01

/// The next word or quoted phrase of input, or of the last text if input is
/// null. Changes the text. Null at the end.
PCHR gettok(PCHR input);
/// Adds what is in TERM_t of the form to the query, with FIELD_t, WEIGHT_t
/// and PHRASE_t, and gives the three texts to show. Returns how many words
/// or phrases it added.
INT get_term(INT t, STRING &PrintTerm, STRING &PrintField, STRING &PrintWeight);
/// The field of the form whose name is fmt with the number n in it, such as
/// TERM_1, or null.
PCHR get_field(const CHR *fmt, INT n);

/// Searches the database and prints the results as a web page or as JSON.
INT Search(PCHR DBPath, PCHR DBName, STRING& query_str, STRING& ESName,
	INT Start, INT MaxHits, INT TYPE, INT ScoreScale,
	const STRING& RequestId, GDT_BOOLEAN IncludeUrl,
	GDT_BOOLEAN IncludeHeadline, GDT_BOOLEAN IncludeRecordKey,
	GDT_BOOLEAN JsonOutput);
/// Prints the HTTP header for a web page or for JSON.
void  PutHTTPHeader(GDT_BOOLEAN JsonOutput);
/// Prints the head of the page.
void  PutHTMLHead(void);
/// Prints the start of the page.
void  PutHTMLBodyStart(void);
/// Prints the end of the page.
void  PutHTMLBodyEnd(void);
/// Prints a string as JSON, with its quotes.
void  PrintJsonEscaped(const STRING& Value);
/// Prints an error as JSON.
void  PrintJsonError(const CHR* Message);
/// Whether the form asks for JSON, with OUTPUT or FORMAT.
GDT_BOOLEAN WantsJsonOutput(void);

#define MAXHIT_DEFAULT 50
#define MAXSTR	1024
// More would not fit into an INT when two are added.
#define MAXNUMBER 1000000000

CGIAPP *cgidata;
STRING query;
// Randy.Wood@nau.edu
PCHR cgiDir;

// BUGFIX #7 (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx): the "next" and
// "prev" links of the JSON output had no query in them, and pointed at
// /v1/api. This is the request again, with another START.
/// The URL of another page of the same results.
static STRING PageLink(const INT Start, const INT MaxHits)
{
  const CHR *script = getenv("SCRIPT_NAME");
  const CHR *path = getenv("PATH_INFO");
  STRING Link = script ? script : "";
  Link.Cat(path ? path : "");
  Link.Cat("?");
  for (INT4 i = 0; cgidata->GetName(i) != nullptr; i++) {
    const CHR *name = cgidata->GetName(i);
    if (*name == '\0' || strcmp(name, "START") == 0 ||
	strcmp(name, "MAXHITS") == 0)
      continue;
    Link.Cat(UrlEncode(name));
    Link.Cat("=");
    Link.Cat(UrlEncode(cgidata->GetValue(i)));
    Link.Cat("&");
  }
  CHR num[64];
  snprintf(num, sizeof(num), "START=%d&MAXHITS=%d", Start, MaxHits);
  Link.Cat(num);
  return Link;
}

/// Searches with the fields of a form.
INT main(int argc, char **argv)
{
  CHR *db, *term, *field, *weight, *p;
  STRING ESName;
  CHR temp[MAXSTR+1];
  INT Start, MaxHits, i, type, x, y, z, terms;
  STRING PrintQuery, PrintTerm, PrintField, PrintWeight;
  STRING RequestId;
  GDT_BOOLEAN IncludeUrl, IncludeHeadline, IncludeRecordKey;
  INT ScoreScale;

  if (!setlocale(LC_CTYPE,"")) {
    cerr << "Warning: Failed to set the locale!" << endl;
  }

  cgidata = new CGIAPP();
  GDT_BOOLEAN JsonOutput = WantsJsonOutput();

  // Write the preliminary stuff out - these can be customzied
  PutHTTPHeader(JsonOutput);
  if (!JsonOutput) {
    PutHTMLHead();
    PutHTMLBodyStart();
  }

  // Good for debugging form values
  // cgidata->Display();
  // exit(0);

  // Try path parameter extraction first (/{database}/search)
  STRING pathDb = ExtractPathParam(getenv("PATH_INFO"), 0);
  if (pathDb.GetLength() > 0) {
    db = (CHR *)(const CHR *)pathDb;
  } else {
    db = cgidata->GetValueByName("DATABASE");
  }

  if (db == nullptr || *db == '\0') {
    if (JsonOutput) {
      PrintJsonError("You must specify a database name.");
    } else {
      cout << "<B>You must specify a database name.</B>" << endl;
      PutHTMLBodyEnd();
    }
    delete cgidata;
    exit(0);
  }

  // Randy.Wood@nau.edu
  // if cgi-bin was specified by the web form, use it instead of cgi-bin
  if ((cgiDir = cgidata->GetValueByName("CGI_BIN")) == nullptr) {
    cgiDir = new CHR[10];
    strcpy(cgiDir,"cgi-bin");
  }

  // Which result set record number should be displayed first?

  Start = NumberIn(cgidata->GetValueByName("START"), 1, 0, MAXNUMBER);
  if (Start < 1) {
    if (JsonOutput) {
      PrintJsonError("START must be at least 1.");
    } else {
      cout << "<B>START must be at least 1.</B>" << endl;
      PutHTMLBodyEnd();
    }
    delete cgidata;
    exit(0);
  }

  // How many result set records should be displayed?
  MaxHits = NumberIn(cgidata->GetValueByName("MAXHITS"), MAXHIT_DEFAULT, 0,
		     MAXNUMBER);
  if (MaxHits < 1 || MaxHits > 1000) {
    if (JsonOutput) {
      PrintJsonError("MAXHITS must be between 1 and 1000.");
    } else {
      cout << "<B>MAXHITS must be between 1 and 1000.</B>" << endl;
      PutHTMLBodyEnd();
    }
    delete cgidata;
    exit(0);
  }

  // What element set to return
  // "B" = brief.
  // "F" = fulltext.
  ESName = (p = cgidata->GetValueByName("ELEMENT_SET")) ? p: "B";
  query = "";

  // Output control flags
  IncludeUrl = (p = cgidata->GetValueByName("INCLUDE_URL")) ? 
    (StrCaseCmp(p, "false") != 0 && StrCaseCmp(p, "0") != 0) : GDT_TRUE;
  IncludeHeadline = (p = cgidata->GetValueByName("INCLUDE_HEADLINE")) ?
    (StrCaseCmp(p, "false") != 0 && StrCaseCmp(p, "0") != 0) : GDT_TRUE;
  IncludeRecordKey = (p = cgidata->GetValueByName("INCLUDE_RECORD_KEY")) ?
    (StrCaseCmp(p, "false") != 0 && StrCaseCmp(p, "0") != 0) : GDT_TRUE;
  
  // Score scale for normalization
  ScoreScale = NumberIn(cgidata->GetValueByName("SCORE_SCALE"), 100, 0, MAXNUMBER);
  if (ScoreScale < 1) {
    if (JsonOutput) {
      PrintJsonError("SCORE_SCALE must be at least 1.");
    } else {
      cout << "<B>SCORE_SCALE must be at least 1.</B>" << endl;
      PutHTMLBodyEnd();
    }
    delete cgidata;
    exit(0);
  }

  RequestId = (p = cgidata->GetValueByName("REQUEST_ID")) ? p : "";
  if (RequestId.Equals("")) {
    CHR reqbuf[32];
    snprintf(reqbuf, sizeof(reqbuf), "req-%ld", (long)time(nullptr));
    RequestId = reqbuf;
  }

  // assume simple search type until told otherwise
  type = SIMPLE;
  if ((p = cgidata->GetValueByName("SEARCH_TYPE")))
    if (StrCaseCmp(p, "ADVANCED") == 0)
      type = ADVANCED;
    else if (StrCaseCmp(p, "BOOLEAN") == 0)
      type = BOOLEAN;

  if (SEARCH_TYPE(type) == ADVANCED) {
    // BUGFIX #1 (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx): same
    // defect as Isearch-cgi/isrch_html.cxx's own BUGFIX #1 (this file
    // and that one share a common ancestor -- isrch_html.cxx's header
    // comment says as much). GetValueByName() returns nullptr when
    // ISEARCH_TERM wasn't submitted; assigning that straight into a
    // STRING calls STRING::operator=(const CHR*), which dereferences
    // it unconditionally via strlen(). Confirmed with the real binary:
    // SEARCH_TYPE=ADVANCED with no ISEARCH_TERM segfaulted before this
    // fix. Fixed the same way: guard with the ternary-default idiom
    // already used for every other field in this function.
    p = cgidata->GetValueByName("ISEARCH_TERM");
    query = p ? p : "";
    PrintQuery = query;
  }
  else if (SEARCH_TYPE(type) == BOOLEAN) {
    STRING TempQuery;
    terms = 0;

    // BUGFIX #2 (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx): same
    // defect as isrch_html.cxx's own BUGFIX #2 -- p was left nullptr
    // when OPERATOR wasn't submitted, then reused unconditionally in
    // every StrCaseCmp(p, ...)/Cat(p) call below for the 2nd and later
    // terms. Confirmed with the real binary: a BOOLEAN search with 2
    // terms and no OPERATOR field segfaulted before this fix.
    // Defaulted to "OR" (matching this file's own documented "implied
    // OR" convention for the SIMPLE branch below) so p is never null
    // going into the loop.
    if ((p = cgidata->GetValueByName("OPERATOR")))
      type = (StrCaseCmp(p, "AND") == 0) ? type | BOOLEAN_AND: type;
    else
      p = (PCHR)"OR";

    // Build up the infix query from the components
    // Might as well make a nice printable version, too
    for (i=1; get_term(i,PrintTerm,PrintField,PrintWeight) > 0; ++i) {
      if (i>1) {
	if (StrCaseCmp(p, "AND") == 0) {
	  PrintQuery.Cat(" and ");
	  TempQuery.Cat(" and ");
	} else if (StrCaseCmp(p, "ANDNOT") == 0) {
	  PrintQuery.Cat(" and not ");
	  TempQuery.Cat(" andnot ");
	} else if (StrCaseCmp(p, "OR") == 0) {
	  PrintQuery.Cat(" or ");
	  TempQuery.Cat(" or ");
	} else if (StrCaseCmp(p, "NEAR") == 0) {
	  PrintQuery.Cat(" is near ");
	  TempQuery.Cat(" near ");
	} else {
	  PrintQuery.Cat(" ");
	  PrintQuery.Cat(p);
	  PrintQuery.Cat(" ");
	  
	  TempQuery.Cat(" ");
	  TempQuery.Cat(p);
	  TempQuery.Cat(" ");
	}
      }

      PrintQuery.Cat(PrintTerm);
      if (PrintField.GetLength()>0) {
	PrintQuery.Cat(" in ");
	PrintQuery.Cat(PrintField);
	TempQuery.Cat(PrintField);
	TempQuery.Cat("/");
      }
      TempQuery.Cat(PrintTerm);
      if (PrintWeight.GetLength()>0) {
	TempQuery.Trim();
	TempQuery.Cat(":");
	TempQuery.Cat(PrintWeight);
      }
      
    }
    query = TempQuery;
    type = ADVANCED;
  }
  else {
     // only SIMPLE searches get here 
    terms = 0;

    // only 1 OPERATOR is possible = AND otherwise is an implied OR
    if ((p = cgidata->GetValueByName("OPERATOR")))
      type = (StrCaseCmp(p, "AND") == 0) ? type | BOOLEAN_AND: type;

    for (i=1; get_term(i,PrintTerm,PrintField,PrintWeight) > 0; ++i) {
      // since we know that logic is either "AND" or "OR" just insert
      if (i>1) {
	if (SEARCH_CLASS(type) == BOOLEAN_AND)
	  PrintQuery.Cat(" and ");
	else
	  PrintQuery.Cat(" or ");     
      }
      PrintQuery.Cat(PrintTerm);
      if (PrintField.GetLength()>0) {
        PrintQuery.Cat(" in ");
        PrintQuery.Cat(PrintField);
      }
    }
  }

  if (query.Equals("")) {
    /*
     * cout << "<B>You must enter a query term</B>" << endl;
     * PutHTMLBodyEnd();
     * exit(0);
     */

    // From Monty Walls. This is a page of results after the first, or the first
    // again.
    if ((p = cgidata->GetValueByName("ISEARCH_TERM")) && *p) {
      // BUGFIX #1, continued (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx):
      // same missing-field-crash shape as above -- a "next page"
      // request (Start>1) with no ISEARCH_TERM field crashed here
      // identically.
      p = cgidata->GetValueByName("ISEARCH_TERM");
      query = p ? p : "";
      PrintQuery = query;
      // only 1 OPERATOR is possible, or get implied OR
      if ((p=cgidata->GetValueByName("OPERATOR")))
	type = (StrCaseCmp(p,"AND") == 0) ? type|BOOLEAN_AND:type;
    } else {
      if (!JsonOutput) {
        cout << "<B>You must enter a query term</B>" << endl;
        PutHTMLBodyEnd();
      }
      else {
	PrintJsonError("You must enter a query term.");
      }
      delete cgidata;
      exit(0);
    }
  }

  if (!JsonOutput) {
    cout << "<H2>Operation Summary</H2>" << endl;
    cout << "<B>Query:</B> <CODE>" << endl;
    cout << HtmlText(PrintQuery) << "</CODE><P>" << endl;
  }

  INT nhits;
  nhits = Search(argv[1], db, query, ESName, Start, MaxHits, type,
                 ScoreScale, RequestId, IncludeUrl, IncludeHeadline,
                 IncludeRecordKey, JsonOutput);
  if ((nhits > 0) && (!JsonOutput)) {
    cout << "<HR>" << endl;
  }
  
  if (!JsonOutput) {
    PutHTMLBodyEnd();
  }
  delete cgidata;
  exit(0);
}

/*
 * slight variation in the traditional strtok
 * forces the delimiters to balance - good for
 * quotes
 *
 * based on Henry Spencers implementation of strtok.c
 */

PCHR
gettok(PCHR input)
{
  static PCHR last;
  CHR *pos, *tok;
  CHR lc;

  if (input == nullptr && last == nullptr)
    return (nullptr);

  pos = (input == nullptr)? last: input;
  
  for (lc = ' '; *pos != '\0'; ++pos) {
    if (*pos == ' ')
      continue;
    
    // either non-delimiter or '"'
    if (*pos != '"')
      lc = ' ';
    else {
      lc = '"';
      ++pos;
    }

    // found non-delimiter
    for (tok = pos; *pos; ++pos)
      if (*pos != lc)
	continue;
      else {
	*pos = '\0';
	last = ++pos;
	return (tok);
      }
    // loop ends on a null
    last = pos;
    return (tok);
  }
  return (nullptr);
}

PCHR
get_field(const CHR *f, INT n)
{
  PCHR bp;
  PCHR field;
  bp = new CHR[MAXSTR+1];

  snprintf(bp, MAXSTR+1, f, n);
  if ((field = cgidata->GetValueByName(bp))) {
    delete [] bp;
    return (field);
  }

  delete [] bp;
  return (nullptr);
}

INT
get_term(INT i, STRING &PrintTerm, STRING &PrintField, STRING &PrintWeight)
{
  PCHR buffer;
  PCHR s;
  PCHR argument;
  PCHR field;
  PCHR weight;
  PCHR entry;
  INT w, terms;
  PCHR phrase_term = nullptr;

  buffer = new CHR[MAXSTR+1];

  // See if the form included a button to request phrase searching
  PCHR phrase;
  GDT_BOOLEAN do_phrase=GDT_FALSE;
  if ((phrase = get_field("PHRASE_%i",i)) != nullptr) {
    if (StrCaseCmp(phrase,"YES") == 0) {
      do_phrase = GDT_TRUE;
    } else {
      do_phrase = GDT_FALSE;
    }
  }

  *buffer = '\0';
  terms = 0;

  if ((argument = get_field("TERM_%i", i)) == nullptr) {
    delete [] buffer;
    return (0);
  }

  // Even if there's no button, do phrase searching if the phrase is
  // in quotes
  if (argument[0] == '"')
    do_phrase=GDT_TRUE;

  // One other case to consider - no quotes, but the user has asked for
  // phrase searching via separate input.  Nest the query in quotes so
  // that gettok handles it correctly, and so it gets passed to the
  // TOKENGEN routines.

  if ((do_phrase) && (argument[0] != '"')) {
    phrase_term = new CHR[strlen(argument)+3];
    strcpy(phrase_term,"\"");
    strcat(phrase_term,argument);
    strcat(phrase_term,"\"");
    argument = phrase_term;
  }

  if ((field = get_field("FIELD_%i", i)) != nullptr) {
    if (StrCaseCmp(field, "FULLTEXT") == 0) {
      strcpy(field,"");
    }
  }

  // BUGFIX #4 (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx): same
  // defect as isrch_html.cxx's own BUGFIX #4 -- field stays nullptr
  // when FIELD_%i wasn't submitted (an entirely normal "search all
  // fields" request), and this assigned it straight into a STRING
  // unconditionally. Confirmed with the real binary.
  PrintField = field ? field : "";

  if ((weight = get_field("WEIGHT_%i", i)) != nullptr) {
    w = atoi(weight);
    PrintWeight = weight;
  }
  else {
    w = 0;
    PrintWeight = "";
  }

  PrintTerm = argument;

  while ((s = gettok(argument)) != nullptr) {
    argument = nullptr;

    entry = (PCHR)&buffer[0];

    if (do_phrase) {
      if ((field != nullptr) && (strlen(field) > 0)) {
        if (w > 0)
          snprintf(entry, MAXSTR+1, "%.128s/\"%.256s\":%d", field, s, w);
        else
          snprintf(entry, MAXSTR+1, "%.128s/\"%.256s\"", field, s);
      }
      else {
        if (w > 0)
          snprintf(entry, MAXSTR+1, "\"%.256s\":%d", s, w);
        else
          snprintf(entry, MAXSTR+1, "\"%.256s\"", s);
      }

    } else {
      if ((field != nullptr) && (strlen(field) > 0)) {
        if (w > 0)
          snprintf(entry, MAXSTR+1, "%.128s/%.256s:%d", field, s, w);
        else
          snprintf(entry, MAXSTR+1, "%.128s/%.256s", field, s);
      }
      else {
        if (w > 0)
          snprintf(entry, MAXSTR+1, "%.256s:%d", s, w);
        else
          snprintf(entry, MAXSTR+1, "%.256s", s);
      }
    }

    if (!query.Equals(""))
      query.Cat(" ");

    query.Cat(entry);
    ++terms;
  }
  delete [] buffer;
  if (phrase_term != nullptr) {
    delete [] phrase_term;
  }
  return (terms);
}

/*
  Path    = full path to directory where database files reside, 
            e.g. "/usr/dbs".
  Name    = root database name, e.g. "MYDB".
  Field   = field in which to search.  NULL means full text search.
  Term    = term(s) for which to search.
  ESName  = field to display as headline.  NULL will choose whatever is 
            available.
  MaxHits = maximum number of hits to display

  Returns number of hits on success, -1 on failure
*/

INT Search(PCHR DBPath, PCHR DBName, STRING& query_str, STRING& ESName,
	INT Start, INT MaxHits, INT type, INT ScoreScale,
	const STRING& RequestId, GDT_BOOLEAN IncludeUrl,
	GDT_BOOLEAN IncludeHeadline, GDT_BOOLEAN IncludeRecordKey,
	GDT_BOOLEAN JsonOutput)
{
  PRSET prset;
  PIRSET pirset;
  STRING DBPathName;
  STRING DBRootName;
  SQUERY query;
  VIDB *pdb;
  INT HitCount, FieldCount, i;
  DFDT dfdt, rec_dfdt;
  DFD dfd;
  time_t StartTime, EndTime;


  if (ESName.Equals(""))
    ESName = "B";

  switch (SEARCH_TYPE(type)) {
  case ADVANCED: {
    // break the query string into tokens.
    STRLIST PhraseList;
    STRING StrTerm;
    TOKENGEN TokenGen(query_str);

    // this loop processes each term.
    query_str = "";
    INT IsBool=0;
    INT TotalPhrases = TokenGen.GetTotalEntries();
    for (i=1;i <= TotalPhrases;i++) {
      TokenGen.GetEntry(i, &StrTerm);
      if ( (StrTerm ^= "AND") 
	   || (StrTerm ^= "OR") 
	   || (StrTerm ^= "ANDNOT") 
	   || (StrTerm == "||") 
	   || (StrTerm == "&&") ) {
	IsBool = 1;
      }
      //rebuild the query
      query_str += StrTerm;
      if (i < TotalPhrases)
	query_str += ' ';
    }
    if (IsBool) {
      STRING ProcessedQuery;
      INFIX2RPN Parser;

      Parser.SetDefaultOp("AND");
      Parser.Parse(query_str, &ProcessedQuery);
      
      if (!Parser.InputParsedOK()) {
	if (JsonOutput) {
	  STRING Message;
	  Parser.GetErrorMessage(&Message);
	  PrintJsonError(Message);
	  return -1;
	}
	cout << "The Query <i>" << HtmlText(query_str) << "</i>\n";
	cout << "was unparseable. If you think this is an error in this\n";
	cout << "gateway, send mail to <a href=\"mailto:isite@cnidr.org\">";
	cout << "CNIDR's Isite Technical Support</a>. Please include all relevant\n";
	cout << "information, including the URL of the page you're searching\n";
	cout << "in and the query that you entered.\n";
	exit(0);
      } else {
	query.SetRpnTerm(ProcessedQuery);
      }
    } else
      query.SetTerm(query_str);
    break;
  }
  case SIMPLE: {
    query.SetTerm(query_str); 
    break;
  }

  }

  // Open database
  DBPathName=DBPath;
  DBRootName=DBName;

  if ((pdb = new VIDB(DBPathName, DBRootName)) == nullptr) {
    printf("Failed to open database [%s]\n", DBName);
    return -1;
  }

  // Is the database valid?
  if (pdb->GetTotalRecords() <= 0) {
    // BUGFIX #10 (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx): this was plain
    // text, also with OUTPUT=JSON.
    STRING Message = "Database ";
    Message.Cat(DBRootName);
    Message.Cat(" does not exist or is corrupted");
    if (JsonOutput)
      PrintJsonError(Message);
    else
      cout << HtmlText(Message) << endl;
    return -1;
  }

  // BUGFIX #6 (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx): NEAR gave an empty list.
  STRING QueryError;
  if (!pdb->CheckQuery(query, &QueryError)) {
    if (JsonOutput)
      PrintJsonError(QueryError);
    else
      cout << "<B>" << HtmlText(QueryError) << "</B>" << endl;
    delete pdb;
    return -1;
  }

  // Execute the search
  time(&StartTime);
  if (SEARCH_CLASS(type) == BOOLEAN_AND)
    pirset=pdb->AndSearch(query);
  else
    pirset=pdb->Search(query);
  time(&EndTime);

  // BUGFIX #3 (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx): no null
  // check on pirset before dereferencing it. pdb here is a VIDB* --
  // the exact class src/Isearch.cxx's own BUGFIX #1 already confirmed
  // returns nullptr from Search()/AndSearch() when there are no usable
  // sub-databases ("Bail out if no databases"), and (per
  // isrch_html.cxx's BUGFIX #3, traced one level deeper) also whenever
  // the query tokenizes to zero real search terms. Fixed the same way
  // Isearch.cxx was: check and bail before dereferencing.
  if (!pirset) {
    STRING Error;
    pdb->GetSearchError(&Error);
    const CHR* Message = Error.GetLength() ? (const CHR*)Error :
      "Unable to process query.";
    if (JsonOutput) {
      PrintJsonError(Message);
    } else {
      cout << "<B>" << Message << "</B>" << endl;
    }
    delete pdb;
    return -1;
  }

  pirset->SortByScore();

  // How many hits?
  HitCount = pirset->GetTotalEntries();
//  pdb->BeginRsetPresent(RecordSyntax);

  INT FetchCount = 0;
  if (Start <= HitCount) {
    FetchCount = HitCount > (Start + MaxHits - 1) ? MaxHits : (HitCount - Start + 1);
  }

  // Look up only the documents on this page, not every match.
  const INT First = Start - 1;
  prset=pirset->GetRset(First,First + FetchCount);
  pirset->Fill(First,First + FetchCount,prset);
  prset->SetScoreRange(pirset->GetMaxScore(),
		       pirset->GetMinScore());

  if (JsonOutput) {
    cout << "{";
    cout << "\"request_id\":";
    PrintJsonEscaped(RequestId);
    cout << ",";
    cout << "\"matching_record_count\":" << HitCount << ",";
    cout << "\"total_retrieved\":" << FetchCount << ",";
    cout << "\"interpreted_query\":";
    PrintJsonEscaped(query_str);
    cout << ",\"total_database_records\":" << pdb->GetTotalRecords() << ",";
    cout << "\"query_time_seconds\":" << (EndTime - StartTime) << ",";
    cout << "\"start\":" << Start << ",";
    cout << "\"max_hits\":" << MaxHits << ",";
    cout << "\"links\":{";
    cout << "\"next\":";
    if (Start + MaxHits <= HitCount) {
      PrintJsonEscaped(PageLink(Start + MaxHits, MaxHits));
    } else {
      cout << "null";
    }
    cout << ",\"prev\":";
    if (Start > 1) {
      INT PrevStart = Start - MaxHits;
      if (PrevStart < 1) PrevStart = 1;
      PrintJsonEscaped(PageLink(PrevStart, MaxHits));
    } else {
      cout << "null";
    }
    cout << "},";
    cout << "\"results\":[";
  }

  if (!JsonOutput) {
    cout << "<i>Matching Record Count:</i> " << HitCount << "<br>\n";
    cout << "<i>Total Retrieved:</i> " << FetchCount << "<br>\n";
    cout << "<i>Interpreted Query:</i> " << HtmlText(query_str) << "<br>\n";
    cout << "<i>Total Database Records:</i> " << pdb->GetTotalRecords();
    cout << "<br>\n";
    cout << "<i>Query Time:</i> " << (EndTime - StartTime);
    cout << " seconds<br>" << endl;
  }

  if (HitCount == 0) {
    if (JsonOutput) {
      cout << "]}" << endl;
    } else {
      cout << "<p>\n<b>No matches found.</b>\n<p>" << endl;
    }
    return 0;
  } else if (!JsonOutput) cout << "<HR>";

  pdb->GetDfdt(&dfdt);
  FieldCount = dfdt.GetTotalEntries();

  // Build the HTML output.  You'll probably want to customize here
  RESULT RsRecord;
  STRING File, RecordKey, Headline, Field, Fullname;
  DOUBLE Score;
  INT j, x, y;
  const CHR *url;
  CHR *name;


  for (i=Start;i <= (Start + FetchCount - 1);i++) {
    // Fetch the first hit
    prset->GetEntry(i - First, &RsRecord);
    // Construct a headline for this hit in HTML
    //    pdb->Present(RsRecord, ESName, &Headline);
    pdb->Present(RsRecord, ESName,
		 JsonOutput ? SutrsRecordSyntax : HtmlRecordSyntax, &Headline);

    // Get the name of the file
    RsRecord.GetPathName(&Fullname);
    RsRecord.GetFileName(&File);
    const STRING Warning = OutdatedText(Fullname, File);
    OriginalFile(&Fullname, &File);
    Fullname.Cat(File);
    name=Fullname.NewCString();

    // Find the url
    url=UrlOfFile(name);

    // Get the unique database key for this record to be use
    // in subsequent retrieval when URL is clicked.
    RsRecord.GetKey(&RecordKey);

    Score = prset->GetScaledScore(RsRecord.GetScore(),ScoreScale);

    if (JsonOutput) {
      // BUGFIX #5 (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx):
      // IncludeUrl/IncludeHeadline/IncludeRecordKey were computed from
      // the INCLUDE_URL/INCLUDE_HEADLINE/INCLUDE_RECORD_KEY CGI
      // parameters (matching api_request.hxx's identically-named,
      // correctly-wired fields) but never actually used anywhere --
      // every hit always included the real headline/record_key/url
      // regardless of what the client asked to exclude. Fixed to match
      // the rest of the JSON API family's own convention exactly (see
      // Isearch-cgi/api_response.cxx's WriteSearchHit()): the key stays
      // present either way, the value becomes "" (headline/record_key)
      // or null (url) when excluded.
      if (i > Start) cout << ",";
      cout << "{";
      cout << "\"match_number\":" << i << ",";
      cout << "\"score\":" << Score << ",";
      cout << "\"filename\":";
      PrintJsonEscaped(File);
      cout << ",\"headline\":";
      if (IncludeHeadline) {
        PrintJsonEscaped(Headline);
      } else {
        PrintJsonEscaped("");
      }
      cout << ",\"record_key\":";
      if (IncludeRecordKey) {
        PrintJsonEscaped(RecordKey);
      } else {
        PrintJsonEscaped("");
      }
      cout << ",\"url\":";
      if (IncludeUrl && url) {
	STRING UrlString = url;
	PrintJsonEscaped(UrlString);
      } else {
	cout << "null";
      }
      if (Warning.GetLength() > 0) {
	cout << ",\"warning\":";
	PrintJsonEscaped(Warning);
      }
      cout << "}";
    } else {
      // Construct the URL
      cout << "<b>Filename:</b> ";
      if (url)
	cout << "<a href=\"" << UrlPath(url) << "\">";
      cout << HtmlText(File);
      if (url)
	cout << "</a>";
      cout << "<br>" << endl;
      cout << "<b>Match Number:</b> " << i << " of " << HitCount 
	   << "<br>" << endl;
      cout << "<b>Score:</b> " << Score << "<br>";
      if (Warning.GetLength() > 0)
	cout << "<i>" << HtmlText(Warning) << "</i><br>" << endl;
      if (!ESName.Equals("F")) {
	cout << "<b>Headline Field [";
	cout << HtmlText(ESName);
	cout << "]:</b> ";
      }
      cout << Headline;

      STRING TempDbName;
      if (!ESName.Equals("F")) {
	pdb->GetRecordDfdt(RecordKey, &rec_dfdt);
	FieldCount = rec_dfdt.GetTotalEntries();

	cout << "<br><b>Select:</b> ";

	/* Files not within the given WWW path must be accessed with ifetch
	   for their full text */
	if (url==nullptr) {
#if defined(_WIN32) || defined (MSDOS)
	  cout << "<a href=\"ifetch.cmd?";
#else
	  cout << "<a href=\"ifetch?";
#endif
	  // From Rami Heinisuo <rami@eduix.com>
	  //        cout << DBRootName;
	  pdb->GetDbNameByNumber(RsRecord.GetDbNum(),&TempDbName);
	  cout << UrlPath(TempDbName);
	  cout << "+";
	  cout << UrlPath(RecordKey);
	  cout << "+F\">[<i>Full</i>]</a>  " << endl;
	} else 		// Just print the URL
	  cout << "<a href=\"" << UrlPath(url) << "\">[<i>Full</i>]</a>  " << endl;

	// Provide optional retrieval of each field we know about
	for(j=1;j <= FieldCount;j++) {
	  rec_dfdt.GetEntry(j, &dfd);
	  dfd.GetFieldName(&Field);
	  cout << "<a href=\"ifetch?";

	  // From Rami Heinisuo <rami@eduix.com>
	  //        cout << DBRootName;
	  pdb->GetDbNameByNumber(RsRecord.GetDbNum(),&TempDbName);
	  cout << UrlPath(TempDbName);

	  cout << "+";
	  cout << UrlPath(RecordKey);
	  cout << "+";
	  cout << UrlPath(Field);
	  cout << "\">[<i>";
	  cout << HtmlText(Field);
	  cout << "</i>]</a> " << endl;
	}
      }
      if ((i + 1) <= HitCount)
	cout << "<HR>";
    }
    delete [] name;
  }

  if (JsonOutput) {
    cout << "]}" << endl;
    return HitCount;
  }

  // BUGFIX #9 (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx): these buttons lost phrases
  // in quotes and OPERATOR=AND, and there was no way back to the first page.
  PAGEBUTTON Button;
  Button.Program = "isearch";
  Button.CgiDir = cgiDir;
  Button.Query = query_str;
  Button.ElementSet = ESName;
  Button.Database = DBName;
  Button.SearchType = SEARCH_TYPE(type) == ADVANCED ? "ADVANCED" : "SIMPLE";
  Button.All = SEARCH_CLASS(type) == BOOLEAN_AND;
  Button.MaxHits = MaxHits;

  if (Start > 1) {
    Button.Start = Start > MaxHits ? Start - MaxHits : 1;
    Button.Label = "Retrieve Previous ";
    Button.Label.Cat(STRING(MaxHits));
    Button.Print();
  }
  const INT Remaining = HitCount - (Start + MaxHits - 1);
  if (Remaining > 0) {
    Button.Start = Start + MaxHits;
    Button.Label = "Retrieve Next ";
    Button.Label.Cat(STRING(Remaining < MaxHits ? Remaining : MaxHits));
    Button.Print();
  }

  return HitCount;
}

void  PutHTTPHeader(GDT_BOOLEAN JsonOutput)
{
  if (JsonOutput) {
    cout << "Content-type: application/json\n\n";
  } else {
    cout << "Content-type: text/html\n\n";
  }
}

void  PutHTMLHead()
{
  cout << "<html>\n<head>" << endl;
  cout << "<title>Isearch Results</title>" << endl;
  cout << "</head>" << endl;
}

void  PutHTMLBodyStart()
{
  cout << "<body>" << endl;
  cout << "<a href=\"http://www.cnidr.org/\"><i>CNIDR</a> Isearch-cgi ";
  cout << IsearchVersion << "</i><p>" << endl;
}

void  PutHTMLBodyEnd()
{
  cout << "</body></html>" << endl;
}

// BUGFIX #8 (docs/BUG_CATALOG.md#isearch-cgiisrch_srchcxx): the output was not
// valid for documents that are not in UTF-8.
void PrintJsonEscaped(const STRING& Value)
{
  cout << JsonQuoted(Value);
}

void PrintJsonError(const CHR* Message)
{
  cout << "{\"error\":";
  STRING Error = Message ? Message : "Unknown error";
  PrintJsonEscaped(Error);
  cout << "}" << endl;
}

GDT_BOOLEAN WantsJsonOutput(void)
{
  PCHR Output = cgidata->GetValueByName("OUTPUT");
  if (Output && ((StrCaseCmp(Output, "JSON") == 0) ||
		 (StrCaseCmp(Output, "APPLICATION/JSON") == 0))) {
    return GDT_TRUE;
  }
  Output = cgidata->GetValueByName("FORMAT");
  if (Output && (StrCaseCmp(Output, "JSON") == 0)) {
    return GDT_TRUE;
  }
  return GDT_FALSE;
}
