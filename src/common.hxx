// $Id: common.hxx,v 1.13 2000/04/01 23:38:14 cnidr Exp $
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
File:		common.hxx
Version:	$Revision: 1.13 $
Description:	Common functions
Author:		Nassib Nassar, nrn@cnidr.org
Notes:          Added RemoveFileExtension - aw3
                Added macros for max and min - aw3
		Moved rename(STRING, STRING) here
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef COMMON_HXX
#define COMMON_HXX

#include <string>
#include <vector>

#include "defs.hxx"
#include "string.hxx"

// Free-function grab bag used tree-wide: filesystem path helpers
// (AddTrailingSlash/RemovePath/RemoveFileName/RemoveFileExtension/
// ExpandFileSpec), file/db existence and size checks (GetFileSize/
// IsFile/DBExists), endianness helpers (GpSwab/IsBigEndian), and a
// handful of string/date utilities (IsAlnum/trimWhitespace/
// ParseIsoDate). No class here, no state -- every function is
// independently callable given just its arguments.

// #ifndef max
// #define max(a,b) (((a) > (b)) ? (a) : (b))
// #endif
//
// #ifndef min
// #define min(a,b) (((a) < (b)) ? (a) : (b))
// #endif

// PANIC is a combination of the definitions from Firewall class and
// the macro from "POSIX Programmer's Guide" by Lewin
#ifdef __GNUC__
#ifndef HAS__FUNC__
#define HAS__FUNC__
#endif
#endif

//
// __HERE__ has to be a preprocessor macro
//
#ifndef __HERE__
#ifdef HAS__FUNC__
#define __HERE__ __FILE__, __LINE__, __FUNCTION__
#else
#define __HERE__ __FILE__, __LINE__
#endif
#endif

#ifndef PANIC
#define PANIC panic(__HERE__);
#endif

#ifdef HAS__FUNC__
void        panic(const char *filename, const char *func, long line);
#else
/// Prints where the program went wrong, and the last error of the system,
/// and ends it with abort().
void        panic(const char *filename, long line);
#endif

/// Appends DIR_SLASH ('/' on UNIX) unless PathName is empty or already
/// ends in one.
void        AddTrailingSlash(STRING* PathName);
/// Keeps only the last path component: erases everything up to and
/// including the last DIR_SLASH. A no-op if there's no DIR_SLASH.
void        RemovePath(STRING* FileName);
/// Keeps only the directory prefix (through the last DIR_SLASH,
/// inclusive): the complement of RemovePath(). No DIR_SLASH means no
/// directory, so the result is the empty string, not the input
/// unchanged -- see RemovePath() for the case that IS a no-op.
void        RemoveFileName(STRING* PathName);
/// Erases everything after the last '.' (the dot itself is kept). A
/// no-op if PathName has no '.'.
void        RemoveFileExtension(STRING* PathName);

// Some documents, such as books in EPUB, are ZIP files. Their text is unpacked
// to the folder <database>.unpacked, with the path of the document below that.
/// The folder for the text of the documents in the folder PathName, for the
/// database whose files begin with DbStem.
STRING      UnpackedPath(const STRING& DbStem, const STRING& PathName);
/// If this file has the text of a document, changes PathName and FileName to
/// those of the document. Returns whether it did.
GDT_BOOLEAN OriginalFile(STRING* PathName, STRING* FileName);
/// Such a path as it is in the document table: without the place of the
/// database, so that the database can be moved. Others stay as they are.
STRING      StoredPath(const STRING& DbStem, const STRING& PathName);
/// The opposite of StoredPath().
STRING      FullPath(const STRING& DbStem, const STRING& Stored);
/// If this file has the text of a document, says what is wrong when that
/// document has changed since or is not there. Otherwise "".
STRING      OutdatedText(const STRING& PathName, const STRING& FileName);
/// Deletes the unpacked text of a database.
void        RemoveUnpacked(const STRING& DbStem);
/// Deletes the unpacked text in one file, and the folders that are empty then.
void        RemoveUnpackedFile(const STRING& DbStem, const STRING& FullName);

#ifdef _WIN32
typedef long off_t;
#define true 1
#endif

/// The size of a file in bytes, or -1 if there is no such file.
off_t       GetFileSize(const STRING FileName);
/// The same with a C string as the name.
off_t       GetFileSize(const CHR* FileName);
/// The same for an open file.
off_t       GetFileSize(FILE* FilePointer);
/// GDT_TRUE iff FileName exists and stat() reports it as a regular file
/// (not a directory, device, etc).
GDT_BOOLEAN IsFile(const STRING FileName);
/// The same with a C string as the name.
GDT_BOOLEAN IsFile(const CHR* FileName);
/// Rewrites a relative FileSpec into an absolute path against the
/// current working directory, resolving "./" and "../" components.
/// A no-op if FileSpec is already absolute.
void        ExpandFileSpec(STRING* FileSpec);
/// Turns the bytes of a GPTYPE around in place, for databases that another
/// kind of machine has made.
void        GpSwab(PGPTYPE GpPtr);
/// Whether this machine puts the highest byte of a number first.
GDT_BOOLEAN IsBigEndian();
/// GDT_TRUE iff FileSpec has a matching ".dbi" or ".vdb" file on disk.
GDT_BOOLEAN DBExists(const STRING FileSpec);
/// Shadows the C library's ::rename(const char*, const char*); unlike
/// it, first removes an existing To on MSDOS/WIN32, where rename()
/// alone wouldn't replace it.
INT         rename(const STRING From, const STRING To);
// GDT_TRUE for any character that isn't whitespace, control, or
// punctuation, plus '_' -- a Unicode-tolerant alternative to isalnum().
// IsAlnum() of every character, and what each one becomes in the text that
// is indexed: lower case, or a space if it is not a letter or digit.
// Indexing asks this billions of times. Built at the first use, so call
// setlocale() before that; every program does so when it starts.
struct CHARTABLE {
  UCHR Alnum[256];
  UCHR Clean[256];
  /// Fills both tables from the rules for letters and digits.
  CHARTABLE();
};

/// The one table that all callers share.
inline const CHARTABLE& CharTable() {
  static const CHARTABLE Table;
  return Table;
}

/// Whether c is a letter, a digit or an underscore. For a byte, not for a
/// whole UTF-8 character.
inline GDT_BOOLEAN IsAlnum(int c) {
  return CharTable().Alnum[(UCHR)c] ? GDT_TRUE : GDT_FALSE;
}
/// Puts spaces in place of the UTF-8 characters that are neither letters nor
/// digits, such as dashes and curly quotes. IsAlnum() takes each of their bytes
/// for a letter. The length stays the same. At the end, half of such a
/// character is enough. Bytes that are no UTF-8 are taken for Windows-1252.
/// Ends says that nothing follows Text, so that no character can be cut off.
void        BlankMarks(CHR* Text, const size_t Length,
		       const GDT_BOOLEAN Ends = GDT_FALSE);
/// Text in UTF-8. If it is not that already, as in the files of older programs, it
/// is taken for Windows-1252.
std::string ToUtf8(const std::string& Text);
/// What letters are compared as in a database. The databases made before
/// December 31, 2026 have no more than FOLD_ACCENTS.
enum LETTERFOLD {
  FOLD_NOTHING,			// as they are
  FOLD_ACCENTS,			// without accents, and "oe", "ae" and "ss" for
				// the letters that stand for these two
  FOLD_STROKES			// the same, and the letters with a stroke, as in
				// Polish and Danish, as those without
};
/// Adds Text to Result with its letters as they are compared: without accents,
/// capitals as small letters unless they are ASCII, and "ss" for a sharp s. The
/// result is UTF-8. Bytes that are none are taken for Windows-1252. Fold is not
/// FOLD_NOTHING.
void        FoldLetters(const CHR* Text, const size_t Length,
			const LETTERFOLD Fold, std::string* Result);
/// The first StringCompLength bytes of a text after BlankMarks() and
/// FoldLetters(), or fewer at the end of its file. Read(Buffer, Bytes) reads the
/// text from its start, as many bytes as Bytes says, and returns how many there
/// were.
template <class READ> std::string
FoldedKey(READ Read, const LETTERFOLD Fold) {
  std::string Text, Result;
  // An accent can take bytes of its own, so this may need any number of them.
  // What is cut off at the end is not in the part that counts.
  for (INT Bytes = 4 * StringCompLength; ; Bytes *= 2) {
    Text.resize((size_t)Bytes + 1);
    const INT Length = Read(&Text[0], Bytes);
    if (Length <= 0) return "";
    BlankMarks(&Text[0], (size_t)Length, GDT_TRUE);
    Result.clear();
    FoldLetters(Text.data(), (size_t)Length, Fold, &Result);
    if (Length < Bytes || Result.size() >= (size_t)StringCompLength + 4 ||
	Bytes > 1000000)
      break;
  }
  Result.resize(std::min(Result.size(), (size_t)StringCompLength));
  return Result;
}
/// Whether there is nothing but ASCII in Text.
GDT_BOOLEAN IsAscii(const CHR* Text, const size_t Length);
/// The number of bytes of the UTF-8 character at Text, which has Length bytes,
/// or 0 if there is none.
INT         Utf8Length(const CHR* Text, const size_t Length);
/// Adds a character to Text in UTF-8.
void        AppendUtf8(const UINT4 Character, std::string* Text);
/// A letter with an accent, or 0 if there is no such character. Sign is the
/// accent as TeX writes it, such as "^", "=" or "c" for a cedilla.
UINT4       AccentedLetter(const char Sign, const char Letter);
/// The character that a byte stands for in Windows-1252, which has all the
/// letters of ISO 8859-1 and a few more, such as the French oe.
UINT4       Windows1252(const UCHR Byte);
/// Value as a string in JSON, with its quotes. Bytes that are not UTF-8 are taken
/// for Windows-1252, since JSON has to be UTF-8.
std::string JsonQuoted(const STRING& Value);
/// Reads the digits after a backslash and u in JSON, and adds the character to Text in UTF-8.
/// Returns how many characters it read: 4, or 10 for two halves of one
/// character. 0 if it is not valid.
INT         ReadJsonEscape(const CHR* Digits, const size_t Length,
			   std::string* Text);
/// A piece of a document that stands for other text, such as "\u00e9" in JSON
/// for an accented letter. Start and Length are in bytes, and Text is UTF-8.
/// Text is never longer than the piece, in which a byte that is no UTF-8 counts
/// as two.
struct TEXTESCAPE {
  INT         Start, Length;
  std::string Text;
};
/// Reads a code at Text such as "&eacute;", "&#233;" or "&#xE9;", as in HTML, and
/// adds what it stands for to Letters in UTF-8. Returns the length of the code. If
/// there is none, or it is not known, that is 0.
INT         ReadHtmlCode(const CHR* Text, const size_t Length,
			 std::string* Letters);
/// Finds the codes in a text in HTML or SGML. See DOCTYPE::FindEscapes().
void        FindHtmlCodes(const CHR* Text, const size_t Length,
			  std::vector<TEXTESCAPE>* Escapes);
/// Puts blanks in the place of these codes, so that their names are no words.
void        BlankHtmlCodes(CHR* Text, const size_t Length);
/// Text for a web page: < > & and quotes become codes such as &lt;. Everything
/// that comes from a request or a file goes through this.
STRING      HtmlText(const STRING& Text);
/// Trims leading and trailing whitespace from s in place.
void        trimWhitespace(char* s);
/// Parses an ISO-8601 date/time (YYYY-MM-DD, optionally "T"hh:mm:ss"Z")
/// into a fractional-day DOUBLE (integer part is the date, fractional
/// part is the time of day). Returns 0.0 for an empty DateString and
/// -99999999.0 if the date portion isn't digits.
DOUBLE      ParseIsoDate(const STRING DateString);

/// Where the next line of a file begins, after fgets() has read Line at
/// Position. Line can have zero bytes in it, which strlen() stops at.
GPTYPE      AfterLine(FILE* Fp, const CHR* Line, const GPTYPE Position);

#endif
