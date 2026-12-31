// $Id: common.cxx,v 1.21 2001/01/31 21:15:16 cnidr Exp $
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery
and Retrieval, 1994.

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
File:		common.cxx
Version:	$Revision: 1.21 $
Description:	Common functions
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/
// ISEARCH2-CLEANUP: processed 2026-08-10
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/types.h>
#include <sys/stat.h>

#if (defined(_MSDOS) || defined(_WIN32)) && !defined(UNIX)
#include <direct.h>
#define DIR_SLASH '\\'
#endif

#ifdef UNIX
#include <unistd.h>
#define DIR_SLASH '/'
#endif

#include <filesystem>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "common.hxx"
#include "fold.hxx"
#include "htmlcodes.hxx"

#ifdef HAS__FUNC__
void
panic(const char *filename, const char *func, long line)
#else
void
panic(const char *filename, long line)
#endif
{
  cerr << endl << "?Panic in line " << line
       << " of file " << filename
#ifdef HAS__FUNC__
       << "[" << func << "()]"
#endif
       << endl;
  (void)perror("Unexpected error condition");
  abort();
}


// BUGFIX #7 (docs/BUG_CATALOG.md#srccommoncxx): found 2026-08-10 while
// processing Isearch-cgi/api_search.hxx (a pending file, not part of
// this file's original turn) -- the length guard was `> 1`, so a
// single-character path like "." (a very ordinary "use the current
// directory" value -- e.g. Isearch-cgi/api_search.cxx's own
// ExecuteSearch() falls back to it when ISEARCH_DB_PATH isn't
// configured) never got a trailing slash appended at all. Confirmed
// with a standalone repro: AddTrailingSlash(".") left it as "." (not
// "./"), while AddTrailingSlash("/tmp") correctly produced "/tmp/".
// Concatenating a database filename onto the un-slashed result
// (".mydb.mdt" instead of "./mydb.mdt") makes every database lookup
// against a "." path fail even when the database genuinely exists --
// confirmed live via Isearch-cgi/api_search.cxx's own JSON API path.
// Fixed by changing the guard to `> 0`, so only a truly empty path (for
// which appending a slash would change "no path" into "root
// directory", a real, deliberate behavior difference) is left alone.
void
AddTrailingSlash(STRING* PathName)
{
  STRINGINDEX x;
  if ( ((x=PathName->GetLength()) > 0) &&
       (PathName->GetChr(x) != DIR_SLASH) ) {
    PathName->Cat(DIR_SLASH);
  }
}


void 
RemovePath(STRING* FileName) 
{
  STRINGINDEX x;
  if ((x=FileName->SearchReverse(DIR_SLASH)) != 0) {
    FileName->EraseBefore(x+1);
  }
}


void 
RemoveFileName(STRING* PathName) 
{
  STRINGINDEX x;
  x = PathName->SearchReverse(DIR_SLASH);
  PathName->EraseAfter(x);
}


void
RemoveFileExtension(STRING* PathName)
{
  STRINGINDEX x;
  // BUGFIX #4: SearchReverse returns 0 when there's no '.', and
  // EraseAfter(0) truncates to zero characters -- so a file with no
  // extension had its whole name wiped instead of being left alone,
  // unlike the analogous no-op guard in RemovePath() above.
  if ((x = PathName->SearchReverse('.')) != 0) {
    PathName->EraseAfter(x);
  }
}


// What a path in the document table begins with if it is in the folder for
// unpacked text.
static const std::string StoredMark = "*.unpacked/";

/// The name of the folder for unpacked text, with a "/" at its end.
static std::string
UnpackedFolder(const STRING& DbStem) {
  std::string Stem = (const CHR*)DbStem;
  // MdtConvert() makes the new table under this name.
  const size_t End = Stem.size() < 4 ? 0 : Stem.size() - 4;
  if (Stem.compare(End, 4, ".cnv") == 0) Stem.resize(End);
  return Stem + DbExtUnpacked + "/";
}


STRING
UnpackedPath(const STRING& DbStem, const STRING& PathName) {
  // A path of its own may not lead out of the folder, and Windows allows no
  // ":" in a name.
  const std::string Path = (const CHR*)PathName;
  std::string Result = UnpackedFolder(DbStem);
  for (size_t x = 0; x < Path.size(); x++) {
    const bool AtStart = (x == 0 || Path[x-1] == '/' || Path[x-1] == DIR_SLASH);
    if (AtStart && Path.compare(x, 2, "..") == 0 &&
	(x + 2 == Path.size() || Path[x+2] == '/' || Path[x+2] == DIR_SLASH)) {
      Result += "%2E%2E";
      x++;
    } else if (Path[x] == '%') {
      Result += "%25";
    } else if (Path[x] == ':') {
      Result += "%3A";
    } else {
      Result += Path[x];
    }
  }
  return STRING(Result.c_str());
}


GDT_BOOLEAN
OriginalFile(STRING* PathName, STRING* FileName) {
  const std::string Path = (const CHR*)*PathName, File = (const CHR*)*FileName;
  const std::string Folder = std::string(DbExtUnpacked) + "/";
  const std::string End = UnpackedExtension;
  const size_t Found = Path.find(Folder);
  if (Found == std::string::npos || File.size() <= End.size() ||
      File.compare(File.size() - End.size(), End.size(), End) != 0)
    return GDT_FALSE;
  std::string Result;
  for (size_t x = Found + Folder.size(); x < Path.size(); x++) {
    const std::string Code = Path.substr(x, 3);
    const char Letter = (Code == "%2E") ? '.' : (Code == "%25") ? '%'
      : (Code == "%3A") ? ':' : '\0';
    Result += Letter ? Letter : Path[x];
    if (Letter) x += 2;
  }
  *PathName = Result.c_str();
  *FileName = File.substr(0, File.size() - End.size()).c_str();
  return GDT_TRUE;
}


STRING
StoredPath(const STRING& DbStem, const STRING& PathName) {
  const std::string Path = (const CHR*)PathName;
  const std::string Folder = UnpackedFolder(DbStem);
  if (Path.compare(0, Folder.size(), Folder) != 0) return PathName;
  return STRING((StoredMark + Path.substr(Folder.size())).c_str());
}


STRING
FullPath(const STRING& DbStem, const STRING& Stored) {
  const std::string Path = (const CHR*)Stored;
  if (Path.compare(0, StoredMark.size(), StoredMark) != 0) return Stored;
  return STRING((UnpackedFolder(DbStem) + Path.substr(StoredMark.size())).c_str());
}


/// Deletes the files with unpacked text in a folder and in those below it, and
/// the folders that are empty then.
static void
RemoveUnpackedFolder(const std::filesystem::path& Folder) {
  std::error_code Problem;
  if (!std::filesystem::is_directory(std::filesystem::symlink_status(Folder, Problem)))
    return;
  std::filesystem::directory_iterator Entries(Folder, Problem);
  for (const auto& Entry : Entries) {
    if (std::filesystem::is_directory(Entry.symlink_status(Problem)))
      RemoveUnpackedFolder(Entry.path());
    else if (Entry.path().extension() == UnpackedExtension)
      std::filesystem::remove(Entry.path(), Problem);
  }
  std::filesystem::remove(Folder, Problem);
}


void
RemoveUnpacked(const STRING& DbStem) {
  std::string Folder = UnpackedFolder(DbStem);
  Folder.pop_back();
  RemoveUnpackedFolder(Folder);
}


void
RemoveUnpackedFile(const STRING& DbStem, const STRING& FullName) {
  // Not lexically_normal(): the "//" in "D.unpacked//books" is no folder either.
  const std::string Folder = UnpackedFolder(DbStem);
  std::string Path = (const CHR*)FullName;
  if (Path.compare(0, Folder.size(), Folder) != 0 ||
      std::filesystem::path(Path).extension() != UnpackedExtension)
    return;
  std::error_code Problem;
  std::filesystem::remove(Path, Problem);
  // Only empty folders can be removed like this.
  for (size_t Slash; (Slash = Path.rfind('/')) != std::string::npos &&
	 Slash + 1 >= Folder.size(); ) {
    Path.resize(Slash);
    if (Path.back() == '/') continue;
    if (!std::filesystem::remove(Path, Problem)) break;
  }
}


STRING
OutdatedText(const STRING& PathName, const STRING& FileName) {
  STRING Path = PathName, File = FileName;
  if (!OriginalFile(&Path, &File)) return "";
  Path.Cat(File);
  const std::filesystem::path Original((const CHR*)Path);
  std::error_code Problem;
  const std::filesystem::file_status Status =
    std::filesystem::status(Original, Problem);
  if (Status.type() == std::filesystem::file_type::not_found)
    return "The file is not there any more. This is its text as it was indexed.";
  const auto Changed = std::filesystem::last_write_time(Original, Problem);
  if (Problem) return "";
  STRING Copy = PathName;
  Copy.Cat(FileName);
  const auto Indexed =
    std::filesystem::last_write_time((const CHR*)Copy, Problem);
  if (Problem || Changed <= Indexed) return "";
  return "The file has changed since it was indexed. This is its old text.";
}


off_t
GetFileSize(const STRING FileName) 
{
  struct stat status;
  if (stat(FileName,&status) != 0) {
    return (off_t)-1;
  }
  return status.st_size;
}


off_t
GetFileSize(const CHR* FileName) 
{
  struct stat status;
  if (stat(FileName,&status) != 0) {
    return (off_t)-1;
  }
  return status.st_size;
}


off_t
GetFileSize(FILE* FilePointer) 
{
  /*
    LONG Position, Size;
    Position = Ftell64(FilePointer);
    Fseek64(FilePointer, 0L, SEEK_END);
    Size = Ftell64(FilePointer);
    Fseek64(FilePointer, Position, SEEK_SET);
    return Size;
  */
  struct stat status;
  if (fstat(fileno(FilePointer),&status) != 0) {
    return (off_t)-1;
  }
  return status.st_size;

}


// Returs GDT_TRUE if it is a regular file
GDT_BOOLEAN
IsFile(const STRING FileName)
{
#if (defined(_MSDOS) || defined(_WIN32)) && !defined(UNIX)
  struct _stat status;
  if (_stat(FileName,&status) != 0) 
#else
  struct stat status;
  if (stat(FileName,&status) != 0) 
#endif
    {
      return GDT_FALSE;
    }

#if (defined(_MSDOS) || defined(_WIN32)) && !defined(UNIX)
  // BUGFIX #1: was `_S_IFREG && status.st_mode` -- a nonzero constant
  // logically ANDed with the mode word, which is true for anything
  // stat() could report (directories included), not just regular
  // files. Needs the actual bitwise AND against the file-type bits.
  if (status.st_mode & _S_IFREG)
#else
  if (S_ISREG(status.st_mode))
#endif
    {
      return GDT_TRUE;
    }

  return GDT_FALSE;
}


GDT_BOOLEAN
IsFile(const CHR* FileName)
{
#if (defined(_MSDOS) || defined(_WIN32)) && !defined(UNIX)
  struct _stat status;
  if (_stat(FileName,&status) != 0) 
#else
  struct stat status;
  if (stat(FileName,&status) != 0) 
#endif
    {
      return GDT_FALSE;
    }

#if (defined(_MSDOS) || defined(_WIN32)) && !defined(UNIX)
  // BUGFIX #1: was `_S_IFREG && status.st_mode` -- a nonzero constant
  // logically ANDed with the mode word, which is true for anything
  // stat() could report (directories included), not just regular
  // files. Needs the actual bitwise AND against the file-type bits.
  if (status.st_mode & _S_IFREG)
#else
  if (S_ISREG(status.st_mode))
#endif
    {
      return GDT_TRUE;
    }

  return GDT_FALSE;
}


void 
ExpandFileSpec(STRING* FileSpec) 
{
#if defined(_MSDOS) || defined(_WIN32)
  if ( FileSpec->GetLength() >= 3 &&
       isalpha(FileSpec->GetChr(1)) &&
       FileSpec->GetChr(2) == ':' &&
       FileSpec->GetChr(3) == DIR_SLASH) {
    return;
  }
#endif
  if (FileSpec->GetChr(1) == DIR_SLASH) {
    return;
  }
  STRING OldFileSpec;
  STRING NewFileSpec;
  STRINGINDEX p, p2;
  STRING s;
  INT Special;
  CHR Cwd[1024];
  if (!getcwd(Cwd, 1022)) {
    strcpy(Cwd, ".");
  }
  NewFileSpec = Cwd;
  AddTrailingSlash(&NewFileSpec);
  OldFileSpec = *FileSpec;
  while ( (p=OldFileSpec.Search(DIR_SLASH)) != 0) {
    Special = 0;
    s = OldFileSpec;
    s.EraseAfter(p);

#if defined (_MSDOS) || defined (_WIN32)
    if ( (s.Equals(".\\")) || (s.Equals("\\")) ) 
#else
    if ( (s.Equals("./")) || (s.Equals("/")) ) 
#endif
      {
	Special = 1;
      }

#if defined (_MSDOS) || defined (_WIN32)
    if (s.Equals("..\\")) 
#else
    if (s.Equals("../")) 
#endif
      {
	Special = 1;
	p2 = NewFileSpec.SearchReverse(DIR_SLASH);
	if (p2 > 1) {
	  NewFileSpec.EraseAfter(p2-1);
	}
	p2 = NewFileSpec.SearchReverse(DIR_SLASH);
	NewFileSpec.EraseAfter(p2);
      }
    if (!Special) {
      NewFileSpec.Cat(s);
    }
    OldFileSpec.EraseBefore(p+1);
  }
  NewFileSpec.Cat(OldFileSpec);
  *FileSpec = NewFileSpec;
}


void
GpSwab(PGPTYPE GpPtr)
{
  // BUGFIX #2: the old body read an uninitialized `GPTYPE Gp;` into
  // the word-swap below whenever CROSS_PLATFORM isn't defined -- true
  // everywhere in this build (see docs/BUG_CATALOG.md#srccommoncxx) --
  // producing stack garbage instead of a byte-swapped value. Simply
  // seeding Gp from *GpPtr isn't enough to fix it either: the
  // word-swap alone only reverses GpPtr's two 16-bit halves, not its
  // 4 individual bytes. A full reversal (the behavior every real
  // caller relies on -- see FC::FlipBytes()/MDTREC::FlipBytes(), only
  // ever invoked when the on-disk data's endianness doesn't match the
  // host's) only happened when CROSS_PLATFORM was defined, because
  // swab() additionally byte-swapped each half before the word-swap
  // ran. Replaced with a direct, unconditional 4-byte reversal that's
  // correct regardless of CROSS_PLATFORM or swab() availability.
  PUCHR p = (PUCHR)GpPtr;
  UCHR tmp;
  for (size_t i = 0; i < sizeof(GPTYPE) / 2; i++) {
    tmp = p[i];
    p[i] = p[sizeof(GPTYPE) - 1 - i];
    p[sizeof(GPTYPE) - 1 - i] = tmp;
  }
}


GDT_BOOLEAN 
IsBigEndian() 
{
  UINT2 Test = 1;
  return (*((PUCHR)(&Test)) == 0) ? GDT_TRUE : GDT_FALSE;
}


GDT_BOOLEAN 
DBExists(const STRING FileSpec) 
{
  struct stat info;
  GDT_BOOLEAN exists=GDT_FALSE;
  CHR *CheckName1;
  CHR *CheckName2;
  STRING IndexFile;
  STRING VirtualFile;

  IndexFile = FileSpec;
  IndexFile.Cat(".dbi");
  CheckName1 = IndexFile.NewCString();

  VirtualFile = FileSpec;
  VirtualFile.Cat(".vdb");
  CheckName2 = VirtualFile.NewCString();

  if (stat(CheckName1, &info) ==0) {
    exists = GDT_TRUE;
  } else if (stat(CheckName2, &info) ==0) {
    exists = GDT_TRUE;
  }

  delete [] CheckName1;
  delete [] CheckName2;
  
  return(exists);

}


INT 
rename(const STRING From, const STRING To) {

#if defined(_MSDOS) || defined(_WIN32)

  // MSDOS / WIN32 rename does not remove an existing file so
  // we have to do it ourselves.
  remove(To);
#endif

  // BUGFIX #3: `rename(From, To)` here was an exact-match call to this
  // very overload -- STRING needs a user-defined conversion to reach
  // the C library's rename(const char*, const char*), and overload
  // resolution always prefers an exact match, so every call recursed
  // into itself until the stack overflowed. Casting to const char*
  // first makes the C library overload the exact match instead.
  return rename((const char*)From, (const char*)To);
}

// From Ahti "Ade" Nevalainen <c72092@UWasa.Fi> to handle non-latin chars
/// The rule behind IsAlnum(): neither white space, nor a control character,
/// nor punctuation, except for an underscore.
static GDT_BOOLEAN
SlowIsAlnum(int c)
{
  if ( !(isspace(c)) && !(iscntrl(c)) && !(ispunct(c) )) { 
    return GDT_TRUE;
  } else if (c == '_') {
    return GDT_TRUE;
  }
  return GDT_FALSE;
}

CHARTABLE::CHARTABLE()
{
  INT c;
  for (c=0; c<256; c++) {
    const INT Lower = tolower(c);
    Alnum[c] = (SlowIsAlnum(c) == GDT_TRUE) ? 1 : 0;
    Clean[c] = (SlowIsAlnum(Lower) == GDT_TRUE) ? (UCHR)Lower : ' ';
  }
}

/// The letters with an accent: the sign for it in TeX, and for each letter that
/// can have it, the character for both.
static const std::map<char, std::map<char, UINT4> > Accents = {
  { '\'', { {'A',0xC1}, {'E',0xC9}, {'I',0xCD}, {'O',0xD3}, {'U',0xDA},
      {'Y',0xDD}, {'C',0x106}, {'G',0x1F4}, {'K',0x1E30}, {'L',0x139},
      {'M',0x1E3E}, {'N',0x143}, {'P',0x1E54}, {'R',0x154}, {'S',0x15A},
      {'W',0x1E82}, {'Z',0x179}, {'a',0xE1}, {'e',0xE9}, {'i',0xED},
      {'o',0xF3}, {'u',0xFA}, {'y',0xFD}, {'c',0x107}, {'g',0x1F5},
      {'k',0x1E31}, {'l',0x13A}, {'m',0x1E3F}, {'n',0x144}, {'p',0x1E55},
      {'r',0x155}, {'s',0x15B}, {'w',0x1E83}, {'z',0x17A} } },
  { '`', { {'A',0xC0}, {'E',0xC8}, {'I',0xCC}, {'O',0xD2}, {'U',0xD9},
      {'Y',0x1EF2}, {'N',0x1F8}, {'W',0x1E80}, {'a',0xE0}, {'e',0xE8},
      {'i',0xEC}, {'o',0xF2}, {'u',0xF9}, {'y',0x1EF3}, {'n',0x1F9},
      {'w',0x1E81} } },
  { '^', { {'A',0xC2}, {'E',0xCA}, {'I',0xCE}, {'O',0xD4}, {'U',0xDB},
      {'Y',0x176}, {'C',0x108}, {'G',0x11C}, {'H',0x124}, {'J',0x134},
      {'S',0x15C}, {'W',0x174}, {'Z',0x1E90}, {'a',0xE2}, {'e',0xEA},
      {'i',0xEE}, {'o',0xF4}, {'u',0xFB}, {'y',0x177}, {'c',0x109},
      {'g',0x11D}, {'h',0x125}, {'j',0x135}, {'s',0x15D}, {'w',0x175},
      {'z',0x1E91} } },
  { '"', { {'A',0xC4}, {'E',0xCB}, {'I',0xCF}, {'O',0xD6}, {'U',0xDC},
      {'Y',0x178}, {'H',0x1E26}, {'W',0x1E84}, {'X',0x1E8C}, {'a',0xE4},
      {'e',0xEB}, {'i',0xEF}, {'o',0xF6}, {'u',0xFC}, {'y',0xFF},
      {'h',0x1E27}, {'t',0x1E97}, {'w',0x1E85}, {'x',0x1E8D} } },
  { '~', { {'A',0xC3}, {'E',0x1EBC}, {'I',0x128}, {'O',0xD5}, {'U',0x168},
      {'Y',0x1EF8}, {'N',0xD1}, {'V',0x1E7C}, {'a',0xE3}, {'e',0x1EBD},
      {'i',0x129}, {'o',0xF5}, {'u',0x169}, {'y',0x1EF9}, {'n',0xF1},
      {'v',0x1E7D} } },
  { '=', { {'A',0x100}, {'E',0x112}, {'I',0x12A}, {'O',0x14C}, {'U',0x16A},
      {'Y',0x232}, {'G',0x1E20}, {'a',0x101}, {'e',0x113}, {'i',0x12B},
      {'o',0x14D}, {'u',0x16B}, {'y',0x233}, {'g',0x1E21} } },
  { '.', { {'A',0x226}, {'E',0x116}, {'I',0x130}, {'O',0x22E}, {'Y',0x1E8E},
      {'B',0x1E02}, {'C',0x10A}, {'D',0x1E0A}, {'G',0x120}, {'H',0x1E22},
      {'M',0x1E40}, {'N',0x1E44}, {'P',0x1E56}, {'R',0x1E58}, {'S',0x1E60},
      {'T',0x1E6A}, {'W',0x1E86}, {'X',0x1E8A}, {'Z',0x17B}, {'a',0x227},
      {'e',0x117}, {'o',0x22F}, {'y',0x1E8F}, {'b',0x1E03}, {'c',0x10B},
      {'d',0x1E0B}, {'g',0x121}, {'h',0x1E23}, {'m',0x1E41}, {'n',0x1E45},
      {'p',0x1E57}, {'r',0x1E59}, {'s',0x1E61}, {'t',0x1E6B}, {'w',0x1E87},
      {'x',0x1E8B}, {'z',0x17C} } },
  { 'u', { {'A',0x102}, {'E',0x114}, {'I',0x12C}, {'O',0x14E}, {'U',0x16C},
      {'G',0x11E}, {'a',0x103}, {'e',0x115}, {'i',0x12D}, {'o',0x14F},
      {'u',0x16D}, {'g',0x11F} } },
  { 'v', { {'A',0x1CD}, {'E',0x11A}, {'I',0x1CF}, {'O',0x1D1}, {'U',0x1D3},
      {'C',0x10C}, {'D',0x10E}, {'G',0x1E6}, {'H',0x21E}, {'K',0x1E8},
      {'L',0x13D}, {'N',0x147}, {'R',0x158}, {'S',0x160}, {'T',0x164},
      {'Z',0x17D}, {'a',0x1CE}, {'e',0x11B}, {'i',0x1D0}, {'o',0x1D2},
      {'u',0x1D4}, {'c',0x10D}, {'d',0x10F}, {'g',0x1E7}, {'h',0x21F},
      {'j',0x1F0}, {'k',0x1E9}, {'l',0x13E}, {'n',0x148}, {'r',0x159},
      {'s',0x161}, {'t',0x165}, {'z',0x17E} } },
  { 'H', { {'O',0x150}, {'U',0x170}, {'o',0x151}, {'u',0x171} } },
  { 'r', { {'A',0xC5}, {'U',0x16E}, {'a',0xE5}, {'u',0x16F}, {'y',0x1E99},
      {'w',0x1E98} } },
  { 'c', { {'E',0x228}, {'C',0xC7}, {'D',0x1E10}, {'G',0x122}, {'H',0x1E28},
      {'K',0x136}, {'L',0x13B}, {'N',0x145}, {'R',0x156}, {'S',0x15E},
      {'T',0x162}, {'e',0x229}, {'c',0xE7}, {'d',0x1E11}, {'g',0x123},
      {'h',0x1E29}, {'k',0x137}, {'l',0x13C}, {'n',0x146}, {'r',0x157},
      {'s',0x15F}, {'t',0x163} } },
  { 'k', { {'A',0x104}, {'E',0x118}, {'I',0x12E}, {'O',0x1EA}, {'U',0x172},
      {'a',0x105}, {'e',0x119}, {'i',0x12F}, {'o',0x1EB}, {'u',0x173} } },
  { 'd', { {'A',0x1EA0}, {'E',0x1EB8}, {'I',0x1ECA}, {'O',0x1ECC},
      {'U',0x1EE4}, {'Y',0x1EF4}, {'B',0x1E04}, {'D',0x1E0C}, {'H',0x1E24},
      {'K',0x1E32}, {'L',0x1E36}, {'M',0x1E42}, {'N',0x1E46}, {'R',0x1E5A},
      {'S',0x1E62}, {'T',0x1E6C}, {'V',0x1E7E}, {'W',0x1E88}, {'Z',0x1E92},
      {'a',0x1EA1}, {'e',0x1EB9}, {'i',0x1ECB}, {'o',0x1ECD}, {'u',0x1EE5},
      {'y',0x1EF5}, {'b',0x1E05}, {'d',0x1E0D}, {'h',0x1E25}, {'k',0x1E33},
      {'l',0x1E37}, {'m',0x1E43}, {'n',0x1E47}, {'r',0x1E5B}, {'s',0x1E63},
      {'t',0x1E6D}, {'v',0x1E7F}, {'w',0x1E89}, {'z',0x1E93} } },
  { 'b', { {'B',0x1E06}, {'D',0x1E0E}, {'K',0x1E34}, {'L',0x1E3A},
      {'N',0x1E48}, {'R',0x1E5E}, {'T',0x1E6E}, {'Z',0x1E94}, {'b',0x1E07},
      {'d',0x1E0F}, {'h',0x1E96}, {'k',0x1E35}, {'l',0x1E3B}, {'n',0x1E49},
      {'r',0x1E5F}, {'t',0x1E6F}, {'z',0x1E95} } }
};


UINT4
AccentedLetter(const char Sign, const char Letter) {
  const auto Accent = Accents.find(Sign);
  if (Accent == Accents.end()) return 0;
  const auto Both = Accent->second.find(Letter);
  return (Both == Accent->second.end()) ? 0 : Both->second;
}


/// Whether a character is a mark, as FTS5 sees it: neither a letter nor a
/// digit. Only for the parts of Unicode where BlankMarks() looks.
static bool
IsMark(const UINT4 c) {
  if (c < 0x100)
    return c < 0xAA || (c > 0xAA && c < 0xB2) || c == 0xB4 ||
      (c > 0xB5 && c < 0xB9) || c == 0xBB || c == 0xBF || c == 0xD7 || c == 0xF7;
  return (c >= 0x2000 && c < 0x2070) ||		// dashes, quotes, spaces
    (c >= 0x20A0 && c < 0x20C1) ||		// currencies
    c == 0x2116 || c == 0x2117 || (c >= 0x2120 && c <= 0x2123) ||	// TM
    (c >= 0x2190 && c < 0x2460) ||		// arrows, formulas
    (c >= 0x2500 && c < 0x2776) || (c >= 0x2794 && c < 0x2C00) ||	// signs
    (c >= 0x2E00 && c < 0x2E2F) || (c > 0x2E2F && c < 0x2E80) ||
    (c >= 0x3000 && c < 0x3004) || (c >= 0x3008 && c < 0x3021) || c == 0x3030 ||
    c == 0xFEFF || c == 0xFFFD ||		// the start of a file; unreadable
    (c > 0xFF00 && c < 0xFF10) || (c > 0xFF19 && c < 0xFF21) ||
    (c > 0xFF3A && c < 0xFF41) || (c > 0xFF5A && c < 0xFF66) ||
    (c >= 0x1F000 && c < 0x1FB00);		// pictures
}


void
BlankMarks(CHR* Text, const size_t Length, const GDT_BOOLEAN Ends) {
  UCHR* const p = (UCHR*)Text;
  for (size_t x = 0; x < Length; ) {
    const UCHR First = p[x];
    if (First < 0x80) {
      x++;
      continue;
    }
    const size_t Bytes = First < 0xC2 || First > 0xF4 ? 1 :
      First < 0xE0 ? 2 : First < 0xF0 ? 3 : 4;
    UINT4 Character = First & (0xFF >> (Bytes + 1));
    size_t n;
    for (n = 1; n < Bytes && x + n < Length && (p[x+n] & 0xC0) == 0x80; n++)
      Character = (Character << 6) | (p[x+n] & 0x3F);
    bool Mark;
    if (n < Bytes && x + n == Length && !Ends)	// the rest may follow
      Mark = First == 0xC2 || First == 0xE2 || First == 0xEF || First == 0xF0;
    else if (Bytes > 1 && n == Bytes)
      Mark = IsMark(Character);
    else {
      // No UTF-8. Older files have such quotes and dashes in Windows-1252.
      n = 1;
      Mark = IsMark(Windows1252(First));
    }
    if (Mark) memset(p + x, ' ', n);
    x += n;
  }
}


/// What each character up to U+FFFF is compared as: a table for all of them
/// made from the short one in fold.hxx.
static const std::vector<UINT2>&
Folded() {
  static const std::vector<UINT2> Table = []() {
    std::vector<UINT2> Result(0x10000);
    for (size_t x = 0; x < Result.size(); x++) Result[x] = (UINT2)x;
    for (const auto& Entry : FoldTable) Result[Entry.From] = Entry.To;
    return Result;
  }();
  return Table;
}


std::string
ToUtf8(const std::string& Text) {
  for (size_t x = 0; x < Text.size(); ) {
    const INT Size = Utf8Length(Text.data() + x, Text.size() - x);
    if (Size == 0) {
      std::string Result;
      for (const CHR c : Text) AppendUtf8(Windows1252((UCHR)c), &Result);
      return Result;
    }
    x += (size_t)Size;
  }
  return Text;
}


/// The ASCII letters for one that has a stroke, or that is written like that, or
/// null. Unicode does not take these for letters with an accent.
static const char*
WithoutStroke(const UINT4 Character) {
  switch (Character) {
    case 0xD0: case 0xF0:			// eth
    case 0x110: case 0x111: return "d";
    case 0xD8: case 0xF8: return "o";
    case 0xDE: case 0xFE: return "th";		// thorn
    case 0x126: case 0x127: return "h";
    case 0x131: return "i";			// without a dot
    case 0x141: case 0x142: return "l";
    case 0x166: case 0x167: return "t";
    default: return nullptr;
  }
}


void
FoldLetters(const CHR* Text, const size_t Length, const LETTERFOLD Fold,
	    std::string* Result) {
  const std::vector<UINT2>& Table = Folded();
  for (size_t x = 0; x < Length; ) {
    const UCHR First = (UCHR)Text[x];
    if (First < 0x80) {
      *Result += (char)First;
      x++;
      continue;
    }
    size_t Bytes = (size_t)Utf8Length(Text + x, Length - x);
    UINT4 Character;
    if (Bytes == 0) {
      Bytes = 1;
      Character = Windows1252(First);
    } else {
      Character = First & (0xFF >> (Bytes + 1));
      for (size_t n = 1; n < Bytes; n++)
	Character = (Character << 6) | ((UCHR)Text[x+n] & 0x3F);
    }
    const char* const Plain =
      (Fold == FOLD_STROKES) ? WithoutStroke(Character) : nullptr;
    if (Plain) *Result += Plain;
    else switch (Character) {
      case 0x152: case 0x153: *Result += "oe"; break;
      case 0xC6: case 0xE6: *Result += "ae"; break;
      case 0xDF: case 0x1E9E: *Result += "ss"; break;
      default:
	if (Character < Table.size()) Character = Table[Character];
	if (Character != 0) AppendUtf8(Character, Result);
    }
    x += Bytes;
  }
}


GDT_BOOLEAN
IsAscii(const CHR* Text, const size_t Length) {
  for (size_t x = 0; x < Length; x++)
    if ((UCHR)Text[x] >= 0x80) return GDT_FALSE;
  return GDT_TRUE;
}


  /*
    INT 
    IsAlnum(int c)
    {
    if ( !(isspace(c)) && !(iscntrl(c)) && !(ispunct(c) )) { 
    return 1;
    return 0;
    }
    */

INT
Utf8Length(const CHR* Text, const size_t Length) {
  const UCHR* p = (const UCHR*)Text;
  if (Length == 0)
    return 0;
  INT Bytes;
  UCHR Low = 0x80, High = 0xBF;		// of the second byte
  if (p[0] < 0x80) return 1;
  else if (p[0] >= 0xC2 && p[0] <= 0xDF) Bytes = 2;
  else if (p[0] >= 0xE0 && p[0] <= 0xEF) Bytes = 3;
  else if (p[0] >= 0xF0 && p[0] <= 0xF4) Bytes = 4;
  else return 0;
  if (p[0] == 0xE0) Low = 0xA0;		// has a shorter form
  if (p[0] == 0xED) High = 0x9F;	// half of a UTF-16 pair
  if (p[0] == 0xF0) Low = 0x90;
  if (p[0] == 0xF4) High = 0x8F;	// more than Unicode has
  if (Length < (size_t)Bytes || p[1] < Low || p[1] > High)
    return 0;
  for (INT x = 2; x < Bytes; x++)
    if ((p[x] & 0xC0) != 0x80)
      return 0;
  return Bytes;
}


void
AppendUtf8(const UINT4 Character, std::string* Text) {
  if (Character < 0x80) {
    *Text += (char)Character;
  } else if (Character < 0x800) {
    *Text += (char)(0xC0 | (Character >> 6));
    *Text += (char)(0x80 | (Character & 0x3F));
  } else if (Character < 0x10000) {
    *Text += (char)(0xE0 | (Character >> 12));
    *Text += (char)(0x80 | ((Character >> 6) & 0x3F));
    *Text += (char)(0x80 | (Character & 0x3F));
  } else {
    *Text += (char)(0xF0 | (Character >> 18));
    *Text += (char)(0x80 | ((Character >> 12) & 0x3F));
    *Text += (char)(0x80 | ((Character >> 6) & 0x3F));
    *Text += (char)(0x80 | (Character & 0x3F));
  }
}


UINT4
Windows1252(const UCHR Byte) {
  // 0x80 to 0x9F. The five that mean nothing stay as they are.
  static const UINT2 Table[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
  };
  return (Byte >= 0x80 && Byte < 0xA0) ? Table[Byte - 0x80] : Byte;
}


std::string
JsonQuoted(const STRING& Value) {
  // BUGFIX #9 (docs/BUG_CATALOG.md#srccommoncxx): here and in HtmlText(), a text
  // ended at the first zero byte.
  const CHR* const Text = Value;
  const CHR* const End = Text + Value.GetLength();
  std::string Result = "\"";
  for (const CHR* p = Text; p < End; ) {
    const UCHR c = (UCHR)*p;
    if (c >= 0x80) {
      const INT Bytes = Utf8Length(p, End - p);
      if (Bytes == 0)
	AppendUtf8(Windows1252(c), &Result);
      else
	Result.append(p, Bytes);
      p += Bytes ? Bytes : 1;
      continue;
    }
    switch (c) {
      case '"':  Result += "\\\""; break;
      case '\\': Result += "\\\\"; break;
      case '\b': Result += "\\b"; break;
      case '\f': Result += "\\f"; break;
      case '\n': Result += "\\n"; break;
      case '\r': Result += "\\r"; break;
      case '\t': Result += "\\t"; break;
      default:
	if (c < 0x20) {
	  CHR Buffer[8];
	  snprintf(Buffer, sizeof(Buffer), "\\u%04x", (unsigned)c);
	  Result += Buffer;
	} else {
	  Result += (char)c;
	}
    }
    p++;
  }
  return Result + "\"";
}


/// The number that four hexadecimal digits stand for, or -1.
static INT4
FourDigits(const CHR* Digits, const size_t Length) {
  if (Length < 4)
    return -1;
  INT4 Result = 0;
  for (INT x = 0; x < 4; x++) {
    const UCHR c = (UCHR)Digits[x];
    if (!isxdigit(c))
      return -1;
    Result = Result * 16 + (isdigit(c) ? c - '0' : tolower(c) - 'a' + 10);
  }
  return Result;
}


INT
ReadJsonEscape(const CHR* Digits, const size_t Length, std::string* Text) {
  INT4 Character = FourDigits(Digits, Length);
  INT Read = 4;
  if (Character >= 0xD800 && Character < 0xDC00) {
    // The first half of a character beyond 0xFFFF.
    if (Length < 10 || Digits[4] != '\\' || Digits[5] != 'u')
      return 0;
    const INT4 Second = FourDigits(Digits + 6, Length - 6);
    if (Second < 0xDC00 || Second > 0xDFFF)
      return 0;
    Character = 0x10000 + ((Character - 0xD800) << 10) + (Second - 0xDC00);
    Read = 10;
  } else if (Character >= 0xDC00 && Character <= 0xDFFF) {
    return 0;
  }
  if (Character <= 0)		// a STRING here cannot have a zero in it
    return 0;
  AppendUtf8((UINT4)Character, Text);
  return Read;
}


/// The characters by their names in HTML.
static const std::unordered_map<std::string, UINT4>&
HtmlNames() {
  static const std::unordered_map<std::string, UINT4> Names = []() {
    std::unordered_map<std::string, UINT4> Result;
    const char* p = HtmlCodes;
    while (*p != '\0') {
      const char* const Blank = strchr(p, ' ');
      char* End;
      const unsigned long Character = strtoul(Blank + 1, &End, 10);
      Result.emplace(std::string(p, Blank - p), (UINT4)Character);
      p = End + 1;
    }
    return Result;
  }();
  return Names;
}


INT
ReadHtmlCode(const CHR* Text, const size_t Length, std::string* Letters) {
  const size_t MaxCode = 12;	// the longest is &thetasym;
  if (Length < 3 || Text[0] != '&') return 0;
  size_t End = 1;
  const bool Digits = Text[1] == '#';
  const bool Hex = Digits && (Text[2] == 'x' || Text[2] == 'X');
  if (Digits) End += Hex ? 2 : 1;
  const size_t Start = End;
  while (End < Length && End < MaxCode &&
	 (!Digits ? isalnum((UCHR)Text[End]) :
	  Hex ? isxdigit((UCHR)Text[End]) : isdigit((UCHR)Text[End]))) End++;
  if (End == Start || End == Length || Text[End] != ';') return 0;
  const std::string Name((const char*)Text + Start, End - Start);
  unsigned long Character;
  if (Digits) {
    Character = strtoul(Name.c_str(), nullptr, Hex ? 16 : 10);
    // Older pages mean Windows-1252 with these, and browsers do too.
    if (Character >= 0x80 && Character < 0xA0)
      Character = Windows1252((UCHR)Character);
    if (Character == 0 || Character > 0x10FFFF ||
	(Character >= 0xD800 && Character < 0xE000)) return 0;
  } else {
    const auto Found = HtmlNames().find(Name);
    if (Found == HtmlNames().end()) return 0;
    Character = Found->second;
  }
  // A soft hyphen only says where a word can be divided.
  if (Character != 0xAD) AppendUtf8((UINT4)Character, Letters);
  return (INT)End + 1;
}


void
FindHtmlCodes(const CHR* Text, const size_t Length,
	      std::vector<TEXTESCAPE>* Escapes) {
  const CHR* const End = Text + Length;
  const CHR* p = Text;
  while (p < End &&
	 (p = (const CHR*)memchr(p, '&', (size_t)(End - p))) != nullptr) {
    TEXTESCAPE Code = { (INT)(p - Text), 0, "" };
    Code.Length = ReadHtmlCode(p, (size_t)(End - p), &Code.Text);
    if (Code.Length > 0) Escapes->push_back(Code);
    p += std::max((INT)1, Code.Length);
  }
}


void
BlankHtmlCodes(CHR* Text, const size_t Length) {
  std::vector<TEXTESCAPE> Codes;
  FindHtmlCodes(Text, Length, &Codes);
  for (const TEXTESCAPE& Code : Codes)
    memset(Text + Code.Start, ' ', (size_t)Code.Length);
}


void 
trimWhitespace(char* s) {
  // trim off end space
  char* p = s + strlen(s) - 1;
  while ( (p >= s) && (isspace(*p)) ) {
    p--;
  }
  *(p+1) = '\0';
  // trim off beginning space
       p = s;
  while ( (*p != '\0') && (isspace(*p)) ) {
    p++;
  }
  memmove(s, p, strlen(p) + 1);
}


// BUGFIX #8 (docs/BUG_CATALOG.md#srccommoncxx): the mail types added strlen(),
// so that a zero byte moved all documents after it.
GPTYPE
AfterLine(FILE* Fp, const CHR* Line, const GPTYPE Position) {
  const size_t Length = strlen(Line);
  // Only then can there be a zero byte. Ftell64() is slower.
  if (Length == 0 || Line[Length-1] != '\n') return (GPTYPE)Ftell64(Fp);
  return Position + (GPTYPE)Length;
}


DOUBLE
ParseIsoDate(const STRING DateString) {
  // Now, parse out the ISO-8601 date and convert to fractional day
  STRINGINDEX ptr;
  STRING TmpDate,TmpTime;
  INT len;
  INT YYYY,MM,DD;
  INT hh,mm;
  FLOAT ss;
  // BUGFIX #5: both left uninitialized and read by the final `return`
  // below whenever the input doesn't match the sub-format each is set
  // in -- no '-' in the date portion, or a 'T' present but no ':' in
  // the time portion.
  DOUBLE date_val = 0.0, time_val = 0.0;

  TmpDate = DateString;

  if (TmpDate.GetLength() == 0)
    return 0.0;

  ptr = TmpDate.Search('T');
  if (ptr) {
    TmpDate.EraseAfter(ptr-1);
    TmpTime = DateString;
    TmpTime.EraseBefore(ptr+1);
    len = TmpTime.Search('Z');
    TmpTime.EraseAfter(len-1);

    //    cout << "Split " << DateString << " into " << TmpDate << " and " << TmpTime << endl;
  } else {
    TmpDate = DateString;
    time_val = 0.0;
    //    cout << "Date is " << TmpDate << endl;
  }

  // Now, we have the date and time in separate strings, so convert them
  // each to numeric values
  //
  // First, the date
  ptr = TmpDate.Search('-');
  if (ptr) {
    // The format is YYYY-MM-DD
    CHR *tDate;
    tDate = TmpDate.NewCString();
    if (isdigit(tDate[0])) {
      // We might have to look explictly for - if the formatting is bad
      sscanf(tDate,"%4d-%2d-%2d",&YYYY,&MM,&DD);
      snprintf(tDate, TmpDate.GetLength() + 1, "%04d%02d%02d", YYYY, MM, DD);
      TmpDate = tDate;
      date_val = TmpDate.GetFloat();
    } else {
      // BUGFIX #6: this early return used to skip the delete [] below,
      // leaking tDate on every non-digit date. Confirmed with
      // LeakSanitizer via tests/src/test_common.cxx's non-digit-date
      // test.
      delete [] tDate;
      return -99999999.0;
    }
    delete [] tDate;
  }

  ptr = TmpTime.Search(':');
  if (ptr) {
    CHR *tTime;
    tTime = TmpTime.NewCString();
    
    // We might have to look explictly for : if the formatting is bad
    sscanf(tTime,"%2d:%2d:%f",&hh,&mm,&ss);
    time_val = (((ss/60.0) + mm)/60.0 + hh)/24.0;
    delete [] tTime;
  }
  
  return (date_val + time_val);
}


// See BUGFIX #8 in docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx: the web programs
// wrote what came with a request into their pages as it was.
STRING HtmlText(const STRING& Text) {
  std::string out;
  const CHR *text = Text;
  for (STRINGINDEX i = 0; i < Text.GetLength(); i++) {
    switch (text[i]) {
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '&': out += "&amp;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += text[i];
    }
  }
  return STRING(out.data(), out.length());
}
