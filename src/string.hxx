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
File:		string.hxx
Version:	1.01
Description:	Class STRING
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/
// ISEARCH2-CLEANUP: processed 2026-08-05
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef STRING_HXX
#define STRING_HXX

#include <string.h>
#include <iostream>
#include "gdt.h"
#include "defs.hxx"

#ifdef METRICS
#include <sys/types.h>
#include <time.h>
#endif

using namespace std;

extern CHR *transcode (CHR *buffer, const CHR *const *transarray);

typedef size_t STRINGINDEX;
typedef STRINGINDEX* PSTRINGINDEX;

// A growable byte-string with a heap-allocated buffer it owns and
// manages itself (allocation policy lives in StrBuffAlloc/Copy). Unlike
// STL strings, several methods here are 1-based (GetChr/SetChr, Search's
// return value, EraseBefore/EraseAfter's Index) -- see each method below.
class STRING {
public:
  STRING();
  STRING(const STRING& OtherString);
  STRING(const CHR* CString);
  STRING(const UCHR* CString);
  STRING(const CHR* NewBuffer, const STRINGINDEX BufferLength);
  STRING(const UCHR* NewBuffer, const STRINGINDEX BufferLength);
  STRING(const INT IntValue);
  STRING&     operator=(const CHR* CString);
  STRING&     operator=(const GDT_BOOLEAN BoolValue);
  STRING&     operator=(const INT IntValue);
  STRING&     operator=(const LONG LongValue);
  STRING&     operator=(const DOUBLE DoubleValue);
  STRING&     operator=(const STRING& OtherString);
  operator    const char *() const;
  operator    const unsigned char *() const;
  STRING&     operator+=(const UCHR Character);
  STRING&     operator+=(const CHR* CString);
  STRING&     operator+=(const STRING& OtherString);
  INT         operator==(const STRING& OtherString) const;
  INT         operator==(const CHR* CString) const;
  INT         operator!=(const STRING& OtherString) const;
  INT         operator!=(const CHR* CString) const;
  INT         operator^=(const STRING& OtherString) const;
  INT         operator^=(const CHR* CString) const;
  //  void STRING::Set(const UCHR* NewBuffer, const STRINGINDEX BufferLength);
  void        Set(const UCHR* NewBuffer, const STRINGINDEX BufferLength);
  INT         Equals(const STRING& OtherString) const;
  INT         Equals(const CHR* CString) const;
  INT         CaseEquals(const STRING& OtherString) const;
  INT         CaseEquals(const CHR* CString) const;
  void        Print() const;
  void        Print(PFILE FilePointer) const;
  friend      ostream& operator<<(ostream& os, const STRING& str);
  friend      istream& operator>>(istream& os, STRING& str);
  INT         GetInt() const;
  LONG        GetLong() const;
  DOUBLE      GetFloat() const;
  GDT_BOOLEAN FGet(PFILE FilePointer, const STRINGINDEX MaxCharacters);
  GDT_BOOLEAN FGetMultiLine(PFILE FilePointer, 
			    const STRINGINDEX MaxCharacters);
  STRINGINDEX GetLength() const;
  // 1-based: GetChr(1) is the first character. Returns 0 for an
  // out-of-range Index rather than raising an error.
  UCHR        GetChr(STRINGINDEX Index) const;
  // 1-based, like GetChr. Index beyond the current length pads with
  // spaces up to Index-1 before setting NewChr, growing the string.
  void        SetChr(const STRINGINDEX Index, const UCHR NewChr);
  void        Cat(const UCHR Character);
  void        Cat(const CHR* CString);
  void        Cat(const CHR* CString, STRINGINDEX CLength);
  void        Cat(const STRING& OtherString);
  // 1-based: InsertionPoint=1 inserts before the first character.
  void        Insert(const STRINGINDEX InsertionPoint,
		     const STRING& OtherString);
  // Returns the 1-based position of the first match, or 0 if not found.
  STRINGINDEX Search(const CHR* CString) const;
  STRINGINDEX Search(const UCHR Character) const;
  // Returns the 1-based position of the last match, or 0 if not found.
  STRINGINDEX SearchReverse(const CHR* CString) const;
  STRINGINDEX SearchReverse(const UCHR Character) const;
  // Replaces every occurrence of CStringSearch and returns the count
  // replaced. CStringSearch must be non-empty (an empty search string
  // would never advance and would loop forever -- see BUGFIX #3).
  INT         Replace(const CHR* CStringSearch, const CHR* CStringReplace);
  INT         Replace(const CHR* CStringSearch, const STRING& CStringReplace);
  // Drops every character before the 1-based Index, so Index itself
  // becomes the new first character. Index <= 1 is a no-op.
  void        EraseBefore(const STRINGINDEX Index);
  // Truncates to the first Index characters (1-based, inclusive).
  // Index >= GetLength() is a no-op.
  void        EraseAfter(const STRINGINDEX Index);
  void        UpperCase();
  // Copies up to BufferSize-1 characters plus a null terminator into
  // CStringBuffer, truncating silently if this string is longer.
  void        GetCString(CHR* CStringBuffer, const INT BufferSize) const;
  CHR*        NewCString() const;	// Remember to delete [] !!
  UCHR*       NewUCString() const;	// Remember to delete [] !!
  void        WriteFile(const STRING& FileName) const;
  // Replaces this string's contents with FileName's contents. Returns
  // GDT_FALSE (leaving this string untouched) if FileName doesn't exist;
  // see BUGFIX #1 for why untouched-on-failure matters here.
  GDT_BOOLEAN ReadFile(const STRING& FileName);
  GDT_BOOLEAN ReadFile(const CHR* FileName);
  GDT_BOOLEAN IsNumber();
  GDT_BOOLEAN IsPrint();
  void        MakePrintable();
  // Escapes XML special characters (&, <, >, ", ') via transcode(),
  // after first un-escaping any existing entities so re-escaping only
  // touches the delimiter characters themselves, not entities already
  // present. See BUGFIX #2 for a transcode() sizing fix this depends on.
  void        XmlCleanup();
  void        Trim();
  void        TrimLeading();
#ifdef METRICS
  INT         GetNumTimesConstructed(void) ;
  INT         GetNumTimesCopied(void) ;
  INT         GetNumTimesExpanded(void) ;
  INT         GetNumTimesDeleted(void) ;
  INT         GetTotalNumStrings(void) ;
  STRINGINDEX GetTotalStringLength(void) ;
  INT         GetNumNullStrings(void) ;
  INT         GetTotalStringExpns(void);
  DOUBLE      GetAvgCopiedStrLen(void) ;
  INT         GetTotalTimesShrunk(void) ;
  DOUBLE      GetAvgTotalStrLen(void) ;
  //  DOUBLE STRING::GetAvgTotalStringExpns(void);
  DOUBLE      GetAvgTotalStringExpns(void);
  time_t      GetHowLong(void) ;
  void        WriteMetrics(FILE *fp) ;
  void        PrintMetrics(void) ;
#endif
  void        SetMinInitBufLen(STRINGINDEX InitBufLen);
  void        SetBufLenIncr(STRINGINDEX BufLenIncr);
  void        SetDoDoubleBufLen(GDT_BOOLEAN DoDoubling);
  void        StrBuffAlloc(STRINGINDEX BufferSizeRequest);
  // strcmp()-style: negative/zero/positive, not a boolean equality test.
  INT         Cmp(const STRING& OtherString);
  ~STRING();
private:
  //  void STRING::Copy(const UCHR *CString, STRINGINDEX CLength);
  void                Copy(const UCHR *CString, STRINGINDEX CLength);

  STRINGINDEX         Length;
  UCHR               *Buffer;
  // What Buffer points to in a string that has never held anything, with
  // BufferSize 0, so that creating one allocates nothing. Most strings are
  // created empty, millions of them in an indexing run. Only ever a '\0'.
  static UCHR         EmptyBuffer[1];
  static void         FreeBuffer(UCHR* OldBuffer);
  static STRINGINDEX  InitialBufferLength;
  static STRINGINDEX  BufferLengthIncr;
  static GDT_BOOLEAN  DoubleBufferOnCopy;
  STRINGINDEX         BufferSize;
#ifdef METRICS
  static INT          NumTimesConstructed;
  static INT          NumTimesCopied;
  static INT          NumTimesExpanded;
  static INT          NumNullStrings;
  static INT          NumTimesDeleted;
  static STRINGINDEX  TotalStringLength;
  static INT          TotalNumStrings;
  static INT          TotalStringExpns;
  static time_t       HowLong;
#endif
  //	static EREG ereg;
};

typedef STRING* PSTRING;

//PFILE fopen(const STRING& FileName, const CHR* Type);
INT StrUnlink(const STRING& FileName);
INT StrCaseCmp(const CHR* s1, const CHR* s2);
INT StrCaseCmp(const UCHR* s1, const UCHR* s2);
INT StrNCaseCmp(const CHR* s1, const CHR* s2, const size_t n);
INT StrNCaseCmp(const UCHR* s1, const UCHR* s2, const size_t n);

//INT StrNCmp(const CHR* s1, const CHR* s2, const INT4 n);
//INT StrNCmp(const UCHR* s1, const UCHR* s2, const INT4 n);
//void perror(const STRING &s);

#endif /* STRING_HXX */
