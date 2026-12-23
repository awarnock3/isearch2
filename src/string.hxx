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

/// A copy of buffer in which every character that has an entry in
/// transarray is replaced by an entity, such as &lt;. The caller deletes it
/// with delete [].
extern CHR *transcode (CHR *buffer, const CHR *const *transarray);

typedef size_t STRINGINDEX;
typedef STRINGINDEX* PSTRINGINDEX;

// A growable byte-string with a heap-allocated buffer it owns and
// manages itself (allocation policy lives in StrBuffAlloc/Copy). Unlike
// STL strings, several methods here are 1-based (GetChr/SetChr, Search's
// return value, EraseBefore/EraseAfter's Index) -- see each method below.
class STRING {
public:
  /// An empty string.
  STRING();
  /// A copy of another string.
  STRING(const STRING& OtherString);
  /// A copy of a C string.
  STRING(const CHR* CString);
  /// A copy of a C string of unsigned characters.
  STRING(const UCHR* CString);
  /// A copy of BufferLength bytes, which may contain 0 bytes.
  STRING(const CHR* NewBuffer, const STRINGINDEX BufferLength);
  /// The same for unsigned characters.
  STRING(const UCHR* NewBuffer, const STRINGINDEX BufferLength);
  /// A number written in decimal.
  STRING(const INT IntValue);
  /// Copies a C string.
  STRING&     operator=(const CHR* CString);
  /// Writes 1 or 0.
  STRING&     operator=(const GDT_BOOLEAN BoolValue);
  /// Writes the number in decimal.
  STRING&     operator=(const INT IntValue);
  /// Writes the number in decimal.
  STRING&     operator=(const LONG LongValue);
  /// Writes the number with six digits after the point.
  STRING&     operator=(const DOUBLE DoubleValue);
  /// Copies another string.
  STRING&     operator=(const STRING& OtherString);
  /// The text as a C string. It belongs to this object and is valid until
  /// the string changes.
  operator    const char *() const;
  /// The same as unsigned characters.
  operator    const unsigned char *() const;
  /// Adds one character at the end.
  STRING&     operator+=(const UCHR Character);
  /// Adds a C string at the end.
  STRING&     operator+=(const CHR* CString);
  /// Adds another string at the end.
  STRING&     operator+=(const STRING& OtherString);
  /// True if both are the same, byte for byte.
  INT         operator==(const STRING& OtherString) const;
  /// The same for a C string.
  INT         operator==(const CHR* CString) const;
  /// True if they are not the same.
  INT         operator!=(const STRING& OtherString) const;
  /// The same for a C string.
  INT         operator!=(const CHR* CString) const;
  /// True if both are the same apart from capital and small letters.
  INT         operator^=(const STRING& OtherString) const;
  /// The same for a C string.
  INT         operator^=(const CHR* CString) const;
  //  void STRING::Set(const UCHR* NewBuffer, const STRINGINDEX BufferLength);
  /// Copies BufferLength bytes, which may contain 0 bytes.
  void        Set(const UCHR* NewBuffer, const STRINGINDEX BufferLength);
  /// True if both are the same, byte for byte.
  INT         Equals(const STRING& OtherString) const;
  /// The same for a C string.
  INT         Equals(const CHR* CString) const;
  /// True if both are the same apart from capital and small letters. It
  /// compares byte by byte, so it knows no accented letters in UTF-8.
  INT         CaseEquals(const STRING& OtherString) const;
  /// The same for a C string.
  INT         CaseEquals(const CHR* CString) const;
  /// Prints the text to standard output, up to the first 0 byte.
  void        Print() const;
  /// Writes the whole text to a file, with any 0 bytes.
  void        Print(PFILE FilePointer) const;
  friend      ostream& operator<<(ostream& os, const STRING& str);
  friend      istream& operator>>(istream& os, STRING& str);
  /// The number at the start of the text, or 0.
  INT         GetInt() const;
  /// The number at the start of the text as a LONG, or 0.
  LONG        GetLong() const;
  /// The number at the start of the text as a DOUBLE, or 0.
  DOUBLE      GetFloat() const;
  /// Reads a line of at most MaxCharacters, without the end of the line.
  /// Returns false at the end of the file.
  GDT_BOOLEAN FGet(PFILE FilePointer, const STRINGINDEX MaxCharacters);
  /// The same, but a line that ends in a backslash goes on in the next one.
  GDT_BOOLEAN FGetMultiLine(PFILE FilePointer, 
			    const STRINGINDEX MaxCharacters);
  /// The number of bytes.
  STRINGINDEX GetLength() const;
  /// 1-based: GetChr(1) is the first character. Returns 0 for an
  /// out-of-range Index rather than raising an error.
  UCHR        GetChr(STRINGINDEX Index) const;
  /// 1-based, like GetChr. Index beyond the current length pads with
  /// spaces up to Index-1 before setting NewChr, growing the string.
  void        SetChr(const STRINGINDEX Index, const UCHR NewChr);
  /// Adds one character at the end.
  void        Cat(const UCHR Character);
  /// Adds a C string at the end.
  void        Cat(const CHR* CString);
  /// Adds CLength bytes at the end.
  void        Cat(const CHR* CString, STRINGINDEX CLength);
  /// Adds another string at the end.
  void        Cat(const STRING& OtherString);
  /// Puts OtherString into this one. 1-based: InsertionPoint=1 inserts
  /// before the first character.
  void        Insert(const STRINGINDEX InsertionPoint,
		     const STRING& OtherString);
  /// Returns the 1-based position of the first match, or 0 if not found.
  STRINGINDEX Search(const CHR* CString) const;
  /// The same for one character.
  STRINGINDEX Search(const UCHR Character) const;
  /// Returns the 1-based position of the last match, or 0 if not found.
  STRINGINDEX SearchReverse(const CHR* CString) const;
  /// The same for one character.
  STRINGINDEX SearchReverse(const UCHR Character) const;
  /// Replaces every occurrence of CStringSearch and returns the count
  /// replaced. CStringSearch must be non-empty (an empty search string
  /// would never advance and would loop forever -- see BUGFIX #3).
  INT         Replace(const CHR* CStringSearch, const CHR* CStringReplace);
  /// The same with a STRING as the new text.
  INT         Replace(const CHR* CStringSearch, const STRING& CStringReplace);
  /// Drops every character before the 1-based Index, so Index itself
  /// becomes the new first character. Index <= 1 is a no-op.
  void        EraseBefore(const STRINGINDEX Index);
  /// Truncates to the first Index characters (1-based, inclusive).
  /// Index >= GetLength() is a no-op.
  void        EraseAfter(const STRINGINDEX Index);
  /// Makes all letters capital, byte by byte.
  void        UpperCase();
  /// Copies up to BufferSize-1 characters plus a null terminator into
  /// CStringBuffer, truncating silently if this string is longer.
  void        GetCString(CHR* CStringBuffer, const INT BufferSize) const;
  /// A copy as a C string. The caller deletes it with delete [].
  CHR*        NewCString() const;	// Remember to delete [] !!
  /// The same as unsigned characters.
  UCHR*       NewUCString() const;	// Remember to delete [] !!
  /// Writes the text to a file, in place of what is in it. If that fails,
  /// it only prints a message.
  void        WriteFile(const STRING& FileName) const;
  /// Replaces this string's contents with FileName's contents. Returns
  /// GDT_FALSE (leaving this string untouched) if FileName doesn't exist;
  /// see BUGFIX #1 for why untouched-on-failure matters here.
  GDT_BOOLEAN ReadFile(const STRING& FileName);
  /// The same with a C string as the name.
  GDT_BOOLEAN ReadFile(const CHR* FileName);
  /// True if all characters are digits, points or signs, so also for an
  /// empty string.
  GDT_BOOLEAN IsNumber();
  /// True if all characters can be printed.
  GDT_BOOLEAN IsPrint();
  /// Puts a space in place of each character that cannot be printed.
  void        MakePrintable();
  /// Escapes XML special characters (&, <, >, ", ') via transcode(),
  /// after first un-escaping any existing entities so re-escaping only
  /// touches the delimiter characters themselves, not entities already
  /// present. See BUGFIX #2 for a transcode() sizing fix this depends on.
  void        XmlCleanup();
  /// Removes white space at the end.
  void        Trim();
  /// Removes white space at the start.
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
  /// For all strings: how many bytes to reserve for a new one.
  void        SetMinInitBufLen(STRINGINDEX InitBufLen);
  /// For all strings: by how many bytes to enlarge one that has become too
  /// small.
  void        SetBufLenIncr(STRINGINDEX BufLenIncr);
  /// For all strings: whether to reserve twice what is needed when one has
  /// become too small.
  void        SetDoDoubleBufLen(GDT_BOOLEAN DoDoubling);
  /// Makes sure that there is room for that many bytes. If it has to make
  /// new room, the text is lost.
  void        StrBuffAlloc(STRINGINDEX BufferSizeRequest);
  /// strcmp()-style: negative/zero/positive, not a boolean equality test.
  INT         Cmp(const STRING& OtherString);
  /// Frees the text.
  ~STRING();
private:
  //  void STRING::Copy(const UCHR *CString, STRINGINDEX CLength);
  /// Copies CLength bytes into this string. All constructors and
  /// assignments use it.
  void                Copy(const UCHR *CString, STRINGINDEX CLength);

  STRINGINDEX         Length;
  UCHR               *Buffer;
  // What Buffer points to in a string that has never held anything, with
  // BufferSize 0, so that creating one allocates nothing. Most strings are
  // created empty, millions of them in an indexing run. Only ever a '\0'.
  static UCHR         EmptyBuffer[1];
  /// Frees a buffer, unless it is the one that all empty strings share.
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
/// Deletes a file. Returns 0 if that went well.
INT StrUnlink(const STRING& FileName);
/// Compares two C strings without regard to capital and small letters.
/// Returns 0 if they are the same, and like strcmp() otherwise.
INT StrCaseCmp(const CHR* s1, const CHR* s2);
/// The same for unsigned characters.
INT StrCaseCmp(const UCHR* s1, const UCHR* s2);
/// The same for at most n characters.
INT StrNCaseCmp(const CHR* s1, const CHR* s2, const size_t n);
/// The same for at most n unsigned characters.
INT StrNCaseCmp(const UCHR* s1, const UCHR* s2, const size_t n);

//INT StrNCmp(const CHR* s1, const CHR* s2, const INT4 n);
//INT StrNCmp(const UCHR* s1, const UCHR* s2, const INT4 n);
//void perror(const STRING &s);

#endif /* STRING_HXX */
