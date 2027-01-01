/* $Id: Iindex.cxx,v 1.33 2001/03/06 04:14:16 cnidr Exp $ */
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery and
Retrieval, 1994-2001. 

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
File:		Iindex.cxx
Version:	1.03
$Revision: 1.33 $
Description:	Command-line indexer
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.
// NOTE: this is a `main()`-only CLI entry point (like src/Iget.cxx), so
// it cannot be linked into the shared Catch2 test binary (its `main()`
// would collide with catch_amalgamated.cpp's own), and AddFile() -- the
// one function with real logic worth testing in isolation -- only sinks
// into IDB::AddRecord(), which requires a fully constructed IDB backed
// by real on-disk index files (src/idb.cxx's IDB::Initialize()), a
// disproportionate fixture for a single per-file cleanup pass. At 913
// lines this is also the largest non-doctype file processed so far;
// the deep audit was scoped to AddFile() (the core per-file
// record-splitting logic) and the argument-parsing loop, with a lighter
// pass over the file-listing/GILS-generation tail of main(). Verified
// via compile-clean confirmation and manual trace-through instead of an
// automated test; see docs/BUG_CATALOG.md for the full note.

#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <locale.h>
#include <time.h>
#include <ctype.h>

#if defined(_MSDOS) || defined(_WIN32)
#include <direct.h>
#define NO_MMAP
#else
#include <unistd.h>
#include <glob.h>
#endif

#ifndef NO_MMAP
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>
#endif

#include "isearch.hxx"

#include "common.hxx"
#include "dtreg.hxx"
#include "rcache.hxx"
#include "index.hxx"
#include "fprec.hxx"
#include "fpt.hxx"
#include "registry.hxx"
#include "idb.hxx"
#include "thesaurus.hxx"
#include "iindex_prompt.hxx"
#include "dbcopy.hxx"
#include "dblock.hxx"
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <functional>
#include <set>
#include <system_error>
#include <strings.h>

class IDBC : public IDB {
public:
  /// Opens the database, as IDB does.
  IDBC(const STRING& NewPathName, const STRING& NewFileName, 
       const STRLIST& NewDocTypeOptions) 
    : IDB(NewPathName, NewFileName, NewDocTypeOptions) { };

protected:
  void IndexingStatus(const INT StatusMessage, const STRING *FileName,
		      const INT Count) const 
    {
      switch (StatusMessage) {
      case (IndexingStatusParsingFiles):
	printf("   Parsing files ...\n");
	break;
      case (IndexingStatusParsingDocument): {
	STRING Path = *FileName, File = *FileName;
	RemoveFileName(&Path);
	RemovePath(&File);
	OriginalFile(&Path, &File);
	printf("   Parsing ");
	Path.Print();
	File.Print();
	//	printf(" ...\n");
	break;
      }
      case (IndexingStatusIndexing):
	printf("   Indexing %i words ...\n", Count);
	break;
      case (IndexingStatusMerging):
	printf("   Merging index ...\n");
	break;
      case (IndexingStatusKeySet):
	printf(", key=");
	FileName->Print();
	printf("\n");
	break;
      }
    };
};

typedef IDBC* PIDBC;

STRING Separator;
STRING DocumentType;
// In megabytes. Every load makes one index part, and a search has to look
// in all of them.
UINT4 MemoryUsage = 32;

#if !defined(_MSDOS) && !defined(_WIN32)
/// Deletes the files whose names match a pattern such as "DB.*".
static void RemoveByPattern(const STRING& Pattern)
{
  CHR *pattern = Pattern.NewCString();
  glob_t matches;
  memset(&matches, 0, sizeof(matches));
  const int status = glob(pattern, 0, NULL, &matches);
  if (status == 0) {
    for (size_t i = 0; i < matches.gl_pathc; ++i) {
      if (unlink(matches.gl_pathv[i]) != 0 && errno != ENOENT) {
        perror(matches.gl_pathv[i]);
      }
    }
  } else if (status != GLOB_NOMATCH) {
    perror("glob");
  }
  globfree(&matches);
  delete [] pattern;
}
#endif

/// Whether Dir is the folder of a DBCOPY, where another program is working.
static bool IsCopy(const std::filesystem::path& Dir)
{
  if (Dir.extension() != DbExtUpdating) return false;
  const std::string Name = Dir.stem().string();
  std::error_code Error;
  std::filesystem::directory_iterator Entry(Dir, Error);
  for (; !Error && Entry != std::filesystem::directory_iterator();
       Entry.increment(Error)) {
    if (IsDatabaseFile(Name.c_str(), Entry->path().filename().c_str())) return true;
  }
  return false;
}


/// The files in directory Dir and below, in order of name. Visited holds the
/// directories already read: a symbolic link can lead back to one of them.
static void FilesBelow(const std::filesystem::path& Dir,
		       std::set<std::filesystem::path>& Visited,
		       std::vector<std::string>& Files)
{
  namespace fs = std::filesystem;
  std::error_code Error;
  const fs::path Real = fs::canonical(Dir, Error);
  if (Error || !Visited.insert(Real).second) {
    return;
  }
  std::vector<fs::path> Entries;
  fs::directory_iterator Entry(Dir, Error);
  for (; !Error && Entry != fs::directory_iterator(); Entry.increment(Error)) {
    Entries.push_back(Entry->path());
  }
  if (Error) {
    fprintf(stderr, "%s: %s\n", Dir.string().c_str(), Error.message().c_str());
  }
  std::sort(Entries.begin(), Entries.end());
  for (const fs::path& Path : Entries) {
    std::error_code Ignored;
    if (IsCopy(Path)) continue;
    if (fs::is_directory(Path, Ignored)) {
      FilesBelow(Path, Visited, Files);
    } else {
      Files.push_back(Path.string());
    }
  }
}


// BUGFIX #4 (docs/BUG_CATALOG.md#srciindexcxx): -r and quoted wildcards ran
// "find ... > DB.ii~" in a shell. A check for unsafe characters, added later,
// refused the "~" of that name, so both always failed. No shell is used now.
//
/// Expands Argument, a file, a directory or a pattern such as "*.txt", to the
/// names of files. A directory gives its files only if Recursive.
static std::vector<std::string> ExpandArgument(const CHR* Argument,
					       const GDT_BOOLEAN Recursive)
{
  namespace fs = std::filesystem;
  std::vector<std::string> Names;
  std::error_code Ignored;
  if (strpbrk(Argument, "*?") == nullptr || fs::exists(Argument, Ignored)) {
    Names.push_back(Argument);
  } else {
#if !defined(_MSDOS) && !defined(_WIN32)
    glob_t Matches;
    memset(&Matches, 0, sizeof(Matches));
    if (glob(Argument, 0, NULL, &Matches) == 0) {
      Names.assign(Matches.gl_pathv, Matches.gl_pathv + Matches.gl_pathc);
    }
    globfree(&Matches);
#else
    fprintf(stderr, "%s: wildcards are not supported here; use -r or -f.\n",
	    Argument);
#endif
  }
  std::vector<std::string> Files;
  for (const std::string& Name : Names) {
    if (!fs::is_directory(Name, Ignored)) {
      Files.push_back(Name);
    } else if (Recursive) {
      std::set<fs::path> Visited;
      FilesBelow(Name, Visited, Files);
    }
  }
  return Files;
}


/// Adds PathName/FileName to IdbPtr as one or more records. With no
/// Separator set, the whole file is one record. With a Separator set,
/// splits the file at each occurrence of Separator into multiple
/// records (mmap-backed on platforms with mmap, read()-based
/// otherwise), each spanning from just after the previous separator to
/// just before the next one.
void
AddFile(PIDB IdbPtr, STRING& PathName, STRING& FileName) {
  // The unpacked text of this database, or of another one, is no document.
  STRING OriginalPath = PathName, OriginalName = FileName;
  if (OriginalFile(&OriginalPath, &OriginalName)) return;
  RECORD Record;
  Record.SetPathName(PathName);
  Record.SetFileName(FileName);
  Record.SetDocumentType(DocumentType);
  STRING FullName;
  Record.GetFullFileName(&FullName);
  IdbPtr->RememberFile(FullName);
  if (Separator.Equals("")) {
    Record.SetRecordStart(0);
    Record.SetRecordEnd(0);
    IdbPtr->AddRecord(Record);
  } else {
#ifndef NO_MMAP
    STRING Fn;
    Record.GetFullFileName(&Fn);
    FILE* Fp = fopen(Fn, "rb");
    if (!Fp) {
      return;
    }
    LONG FileSize = GetFileSize(Fp);
    INT FileDesc = fileno(Fp);
    CHR* Buffer;
    
    Buffer = (CHR*) mmap((caddr_t)0, FileSize, PROT_READ, MAP_PRIVATE,
			 FileDesc, 0);
    // BUGFIX #1 (docs/BUG_CATALOG.md#srciindexcxx): mmap()'s return
    // value was never checked. On failure it returns MAP_FAILED
    // ((void*)-1), not nullptr, and the scanning loop below would
    // dereference that as a real address -- an almost-certain crash.
    // Reachable by simply indexing a genuinely empty file with a
    // separator set (mmap rejects a zero-length mapping with EINVAL), a
    // realistic scenario, not just a defensive guess.
    if (Buffer == (CHR*)MAP_FAILED) {
      perror("mmap");
      fclose(Fp);
      return;
    }
    Record.SetRecordStart(0);
    CHR* Position = Buffer;
    CHR* Found=(CHR*)NULL;
    GDT_BOOLEAN Done;
    CHR* EndOfBuffer = Buffer + FileSize;
    CHR* Sep = Separator.NewCString();
    CHR SepChar = Sep[0];
    GPTYPE Offset;
    SIZE_T SepLength = Separator.GetLength();
    
    do {
      Done = GDT_FALSE;
      while (Done == GDT_FALSE) {
	while ( (Position < EndOfBuffer) &&
		(*Position != SepChar) ) {
	  Position++;
	}
	if (Position >= EndOfBuffer) {
	  Done = GDT_TRUE;
	  Found = 0;
	} else {
	  if ((Position + SepLength) <= EndOfBuffer) {
	    if (strncmp(Sep, Position, SepLength) == 0) {
	      Found = Position;
	      Done = GDT_TRUE;
	    }
	  }
	}
	if (Done == GDT_FALSE) {
	  Position++;
	}
      }
      if (Found) {
	Offset = (GPTYPE)(Found - Buffer);
	/* the separator marks the beginning of the next 
	   record. (offset - 1), then marks the end of 
	   the current record. we must make sure that the
	   end of the current record is past the beginning 
	   of the current record.
	   
	   Don't do this for the start of the file where
	   Offset = 0, 'cause Offset is unsigned and you'll get
	   in big trouble when you compute Offset-1!
	*/
	if ( Offset == 0 )
	  Position++;
	else if ( (Offset - 1) > Record.GetRecordStart()) {
	  Record.SetRecordEnd(Offset -1);
	  IdbPtr->AddRecord(Record);
	  Record.SetRecordStart(Offset);
	  Position = Found + strlen(Sep);
	} else {
	  Position++;
	}
      }
    } while (Found);
    if ((FileSize - 1) > Record.GetRecordStart()) {
      //      Record.SetRecordEnd(FileSize);  // I think this is right - aw3
      Record.SetRecordEnd(FileSize-1);
      IdbPtr->AddRecord(Record);
    }
    delete [] Sep;
    // BUGFIX #2 (docs/BUG_CATALOG.md#srciindexcxx): Buffer was never
    // munmap()'d -- a real resource leak (unmapping the file page-cache
    // mapping) on every single file indexed with a separator set, which
    // for a large indexing run (Iindex's whole purpose) can mean
    // thousands of leaked mappings in one process lifetime.
    munmap(Buffer, FileSize);
    fclose(Fp);
#else
    GPTYPE Start = 0;
    GPTYPE Position = 0;
    GPTYPE SavePosition = 0;
    GPTYPE RecordEnd;
    GPTYPE C;
    STRING Fn;
    CHR Ch, Sch;
    STRINGINDEX Slen = Separator.GetLength();
    PCHR Buffer = new CHR[Slen+1];
    Sch = Separator.GetChr(1);
    Record.GetFullFileName(&Fn);
    PFILE Fp = fopen(Fn, "rb");
    if (!Fp) {
      return;
    }
    while (fread(&Ch, 1, 1, Fp) == 1) {
      SavePosition = Position;
      Position++;
      if (Ch == Sch) {
	*Buffer = Ch;
	C = fread(Buffer + 1, 1, Slen - 1, Fp);
	Position += C;
	Buffer[C+1] = '\0';
	if (Separator.Equals(Buffer)) {
	  Record.SetRecordStart(Start);
	  if (SavePosition == 0) {
	    RecordEnd = 0;
	  } else {
	    RecordEnd = SavePosition - 1;
	  }
	  if (RecordEnd > Start) {
	    Record.SetRecordEnd(RecordEnd);
	    IdbPtr->AddRecord(Record);
	    Start = SavePosition;
	  }
	} else {
	  // Rewind, so we won''t skip over
	  // the beginning of a separator string.
	  // (thanks to Jae W. Chang for this fix)
	  Position -= C;
	  //	  fseek(Fp, Position, 0);
	  Fseek64(Fp, Position, SEEK_SET);
	}
      }
    }
    Record.SetRecordStart(Start);
    if (SavePosition == 0) {
      RecordEnd = 0;
    } else {
      RecordEnd = Position - 1;
    }
    if (RecordEnd > Start) {
      Record.SetRecordEnd(RecordEnd);
      IdbPtr->AddRecord(Record);
    }
    fclose(Fp);
    delete [] Buffer;
#endif
  }
}



/// Reads the names of files from the file ListName, one on each line, or from
/// the standard input if it is "-". False if there is no such file.
// BUGFIX #6 (docs/BUG_CATALOG.md#srciindexcxx): a name with more than 1,022
// letters became two, and an empty line became a file as well.
static GDT_BOOLEAN
ReadFileList(const STRING& ListName, std::vector<std::string>* Files) {
  std::ifstream ListFile;
  const GDT_BOOLEAN Standard = ListName.Equals("-");
  if (!Standard) {
    ListFile.open((const CHR*)ListName);
    if (!ListFile) return GDT_FALSE;
  }
  std::istream& List = Standard ? std::cin : ListFile;
  std::string Name;
  while (std::getline(List, Name)) {
    Name.resize(strlen(Name.c_str()));
    if (!Name.empty()) Files->push_back(Name);
  }
  return GDT_TRUE;
}


/// A file to index, and its document type.
struct FILETOADD {
  std::string Name;
  STRING DocType;
};


/// For -update: compares the files in ToAdd with those in the database. Removes
/// the documents of files that have changed or are gone, and leaves only new and
/// changed files in ToAdd. Removed says whether documents were removed. If there
/// is something to change, BeforeChange is called first; it may open another
/// database as pdb. False if nothing could be done, with a message.
static GDT_BOOLEAN
BringUpToDate(PIDBC& pdb, std::vector<FILETOADD>* ToAdd, GDT_BOOLEAN* Removed,
	      const std::function<void()>& BeforeChange) {
  // The database has full names.
  std::vector<std::string> Names;
  for (const FILETOADD& File : *ToAdd) {
    STRING Path = File.Name.c_str(), Name = File.Name.c_str();
    RemovePath(&Name);
    RemoveFileName(&Path);
    // The unpacked text of a book, as in AddFile().
    STRING OriginalPath = Path, OriginalName = Name;
    if (OriginalFile(&OriginalPath, &OriginalName)) continue;
    RECORD Record;
    Record.SetPathName(Path);
    Record.SetFileName(Name);
    Record.GetFullFileName(&Name);
    Names.push_back((const CHR*)Name);
  }

  std::vector<std::string> New;
  INDEXEDFILES Changed, Gone;
  SIZE_T Kept;
  if (!pdb->CompareFiles(Names, &New, &Changed, &Gone, &Kept)) {
    fprintf(stderr,"ERROR: -update needs the newer table of documents. Convert it first with\n"
	    "Iutil -convert-mdt sqlite.\n");
    return GDT_FALSE;
  }
  SIZE_T GoneWithDocuments = 0;
  for (const auto& File : Gone)
    if (File.second.Documents > 0) GoneWithDocuments++;
  printf("%lu file(s) new, %lu changed, %lu gone.\n", (unsigned long)New.size(),
	 (unsigned long)Changed.size(), (unsigned long)GoneWithDocuments);
  if (GoneWithDocuments > 0 && Kept == 0 && New.empty()) {
    fprintf(stderr,"ERROR: None of the files in the database is there any more. Is a disk or a\n"
	    "folder missing? Nothing was changed. To delete the database, use Iutil -erase.\n");
    return GDT_FALSE;
  }

  std::set<std::string> Old;
  for (const auto& File : Changed) Old.insert(File.first);
  for (const auto& File : Gone) Old.insert(File.first);
  *Removed = GDT_FALSE;
  if (!Old.empty() || !New.empty()) BeforeChange();
  if (!Old.empty()) {
    pdb->RemoveFiles(Old);
    *Removed = GDT_TRUE;
  }

  // Without -t, a changed file keeps its type, and a new one gets that of the
  // database.
  const STRING Given = DocumentType;
  STRING Usual = Given;
  if (Usual.Equals("")) pdb->GetGlobalDocType(&Usual);
  ToAdd->clear();
  for (const std::string& Name : New) ToAdd->push_back({Name, Usual});
  for (const auto& File : Changed) {
    const std::string& Type = File.second.DocType;
    ToAdd->push_back({File.first, Given.Equals("") && !Type.empty() ?
		      STRING(Type.c_str()) : Usual});
  }
  if (ToAdd->empty()) printf("The database is up to date.\n");
  return GDT_TRUE;
}


/// Returns true for every flag Iindex understands.
static bool
IsKnownFlag(const STRING& Flag) {
  static const char *known[] = {
    "-o", "-d", "-f", "-t", "-s", "-merge", "-gils", "-meta", "-m", "-a",
    "-r", "-V", "-debug", "-erase", "-syn", "-engine",
    "-diacritics", "-stem", "-language", "-update", "-inplace", "-h", "--help", NULL
  };
  for (int i = 0; known[i]; i++) {
    if (Flag.Equals(known[i])) return true;
  }
  return false;
}

/// Prints the option summary and the list of registered document types.
static void
PrintUsage() {
    fprintf(stderr,"Copyright (c) 1995-2001 MCNC/CNIDR and A/WWW Enterprises\n");
    fprintf(stderr,"Run with no arguments on a terminal to be prompted for missing\n");
    fprintf(stderr,"values (database, document type, files).\n");
    fprintf(stderr,"-h      # Show this help.\n");
    fprintf(stderr,"-d (X)  # Use (X) as the root name for database files.\n");
    //cout << "       [-a]     // Add to existing database, instead of replacing it." << endl;
    fprintf(stderr,"-V  # Print the version number.\n");
    fprintf(stderr,"-m (X)  # Load (X) megabytes of data at a time for indexing\n");
    fprintf(stderr,"        # (default=32). More is used if a single record needs it.\n");
    fprintf(stderr,"-engine (X)  # Make the database for search engine (X):\n");
    fprintf(stderr,"        # isearch (default) or fts5, which has NEAR.\n");
    fprintf(stderr,"-diacritics  # Letters with and without accents are different. By\n");
    fprintf(stderr,"        # default a word is found with or without them.\n");
    fprintf(stderr,"-stem   # With -engine fts5: a word also finds its other forms, such as act\n");
    fprintf(stderr,"        # and acts, by the rules of -language. Not for rm.\n");
    fprintf(stderr,"-language (X)  # The language of the documents: de, en (default), fr,\n");
    fprintf(stderr,"        # it or rm, or several, such as de,fr. Searches ignore its most\n");
    fprintf(stderr,"        # common words.\n");
    fprintf(stderr,"-s (X)  # Treat (X) as a separator for multiple documents within\n");
    fprintf(stderr,"        # a single file.\n");
    fprintf(stderr,"-t (X)  # Index as files of document type (X).\n");
    fprintf(stderr,"-f (X)  # Read list of file names to be indexed from file (X).\n");
    fprintf(stderr,"-a      # Add to the database instead of replacing it.\n");
    fprintf(stderr,"-update # Bring the database up to date: index the files that are new or\n");
    fprintf(stderr,"        # have changed, and remove those that are gone.\n");
    fprintf(stderr,"-inplace  # Change the files of the database directly, not a copy of them.\n");
    fprintf(stderr,"        # It needs less space on the disk, but searches fail meanwhile.\n");
    fprintf(stderr,"-r      # Recursively descend subdirectories.\n");
    fprintf(stderr,"-meta (X)  # Read default metadata from XML file (X)\n");
    fprintf(stderr,"           # (default=./meta.xml).\n");
    fprintf(stderr,"-gils   # Create GILS metadata for the index.\n");
    fprintf(stderr,"-merge  # Merge subindexes now.\n");
    fprintf(stderr,"-syn (X)# File (X) contains term synonyms.\n");
    fprintf(stderr,"-o (X)  # Document type specific option.\n");
    fprintf(stderr,"(X) (Y) (...)  # Index files (X), (Y), etc.\n");
    fprintf(stderr,"Examples:  Iindex -d POETRY *.doc *.txt\n");
    fprintf(stderr,"           Iindex -d WEBPAGES -t SGMLTAG *.html\n");
    fprintf(stderr,"Document Types Supported:");
    DTREG dtreg(0);
    STRLIST DocTypeList;
    dtreg.GetDocTypeList(&DocTypeList);
    STRING s;
    INT x;
    INT y = DocTypeList.GetTotalEntries();
    for (x=1; x<=y; x++) {
      DocTypeList.GetEntry(x, &s);
      fprintf(stderr,"\t ");
      s.Print(stderr);
    }
    fprintf(stderr,"\n");
}

/// Collects the registered document type names.
static void
GetDocTypeNames(std::vector<std::string>& Names) {
  DTREG dtreg(0);
  STRLIST DocTypeList;
  dtreg.GetDocTypeList(&DocTypeList);
  STRING s;
  INT y = DocTypeList.GetTotalEntries();
  for (INT x=1; x<=y; x++) {
    DocTypeList.GetEntry(x, &s);
    Names.push_back(std::string((const char *)s));
  }
  std::sort(Names.begin(), Names.end(),
	    [](const std::string& a, const std::string& b) {
	      return strcasecmp(a.c_str(), b.c_str()) < 0;
	    });
}

/// Parses indexing flags (-d/-t/-s/-r/-f/-m/-meta/-gils/-merge/-syn/...),
/// builds or appends to the named database from the given files (or
/// file list / recursive glob), then indexes and flushes it.
/// Whether there is such a document type. No name is plain text.
static bool
IsDocumentType(const STRING& Name) {
  if (Name.Equals("")) return true;
  std::vector<std::string> Names;
  GetDocTypeNames(Names);
  return std::any_of(Names.begin(), Names.end(), [&](const std::string& Known) {
    return strcasecmp(Known.c_str(), Name) == 0; });
}


int
main(int argc, char** argv) {
  fprintf(stderr,"Iindex v%s\n", IsearchVersion);
  const bool Interactive = iindex_prompt::IsInteractive();
  if (argc < 2 && !Interactive) {
    PrintUsage();
    return 0;
  }

  if (!setlocale(LC_CTYPE,"")) {
    fprintf(stderr,"Warning: Failed to set the locale!\n");
  }

  STRLIST DocTypeOptions;
  STRING Flag;
  STRING DBName;
  STRING MetaFn;
  MetaFn = "./meta.xml";
  STRING FileList;
  INT DebugFlag = 0;
  INT Recursive = 0;
  INT AppendDb = 0;
  GDT_BOOLEAN Update=GDT_FALSE;
  GDT_BOOLEAN InPlace=GDT_FALSE;
  GDT_BOOLEAN Merge=GDT_FALSE;
  GDT_BOOLEAN GILS=GDT_FALSE;
  INT x = 0;
  INT LastUsed = 0;
  STRING SynonymFileName;
  STRING Engine, Language;
  GDT_BOOLEAN Diacritics=GDT_FALSE;
  GDT_BOOLEAN Stemming=GDT_FALSE;
  GDT_BOOLEAN Synonyms=GDT_FALSE;
	
  while (x < argc) {
    if (argv[x][0] == '-') {
      Flag = argv[x];
      if (Flag.Equals("-h") || Flag.Equals("--help")) {
	PrintUsage();
	return 0;
      }
      if (!IsKnownFlag(Flag)) {
	fprintf(stderr,"ERROR: Unknown option %s (use -h for help).\n", argv[x]);
	return 1;
      }
      if (Flag.Equals("-o")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No option specified after -o.\n\n");
	  RETURN_ERROR;
	}
	STRING S;
	S = argv[x];
	DocTypeOptions.AddEntry(S);
	LastUsed = x;
      }
      if (Flag.Equals("-d")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No database name specified after -d.\n\n");
	  RETURN_ERROR;
	}
	DBName = argv[x];
	LastUsed = x;
      }
      if (Flag.Equals("-f")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No file name specified after -f.\n\n");
	  RETURN_ERROR;
	}
	FileList = argv[x];
	LastUsed = x;
      }
      if (Flag.Equals("-t")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No document type name specified after -t.\n\n");
	  RETURN_ERROR;
	}
	DocumentType = argv[x];
	LastUsed = x;
      }
      if (Flag.Equals("-s")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No separator string specified after -s.\n\n");
	  RETURN_ERROR;
	}
	Separator = argv[x];
	LastUsed = x;
      }
      if (Flag.Equals("-merge")) {
	Merge=GDT_TRUE;
	LastUsed = x;
      }
      if (Flag.Equals("-gils")) {
	GILS=GDT_TRUE;
	LastUsed = x;
      }
      if (Flag.Equals("-meta")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No file name specified after -meta.\n");
	  RETURN_ERROR;
	}
	MetaFn = argv[x];
	LastUsed = x;
      }
      if (Flag.Equals("-m")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No memory usage specified after -m.\n\n");
	  RETURN_ERROR;
	}
	{
	  // More than this would overflow the buffer size, which is in bytes.
	  const long MaxMemoryUsage = MAXINDEXMEMORY / (1024*1024);
	  long Megabytes = strtol(argv[x], (PCHR*)NULL, 10);
	  if (Megabytes < 1)
	    Megabytes = 1;
	  if (Megabytes > MaxMemoryUsage) {
	    fprintf(stderr,"-m %ld is more than Iindex can use; using -m %ld.\n",
		    Megabytes, MaxMemoryUsage);
	    Megabytes = MaxMemoryUsage;
	  }
	  MemoryUsage = (UINT4)Megabytes;
	}
	LastUsed = x;
      }
			
      if (Flag.Equals("-a")) {
	AppendDb = 1;
	LastUsed = x;
      }
			
      if (Flag.Equals("-update")) {
	Update = GDT_TRUE;
	LastUsed = x;
      }

      if (Flag.Equals("-inplace")) {
	InPlace = GDT_TRUE;
	LastUsed = x;
      }

      if (Flag.Equals("-r")) {
	Recursive = 1;
	LastUsed = x;
      }

      if (Flag.Equals("-V")) {
	RETURN_ZERO;
      }
			
      if (Flag.Equals("-debug")) {
	DebugFlag = 1;
	LastUsed = x;
      }
			
      if (Flag.Equals("-erase")) {
	fprintf(stderr,"Please use Iutil for erasing databases; it is no longer supported in Iindex.\n");
	RETURN_ZERO;
      }
      if (Flag.Equals("-engine")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No search engine specified after -engine.\n\n");
	  RETURN_ERROR;
	}
	Engine = argv[x];
	if (!Engine.Equals(EngineIsearch) && !Engine.Equals(EngineFts5)) {
	  fprintf(stderr,"ERROR: Unknown search engine. It can be %s or %s.\n\n",
		  EngineIsearch, EngineFts5);
	  RETURN_ERROR;
	}
	LastUsed = x;
      }
      if (Flag.Equals("-diacritics")) {
	Diacritics = GDT_TRUE;
	LastUsed = x;
      }
      if (Flag.Equals("-stem")) {
	Stemming = GDT_TRUE;
	LastUsed = x;
      }
      if (Flag.Equals("-language")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No language specified after -language.\n\n");
	  RETURN_ERROR;
	}
	Language = argv[x];
	if (!INDEX::IsLanguage(Language)) {
	  fprintf(stderr,"ERROR: Unknown language. It can be de, en, fr, it or rm, or several\n"
		  "with commas between them.\n\n");
	  RETURN_ERROR;
	}
	LastUsed = x;
      }
      if (Flag.Equals("-syn")) {
        if (++x >= argc) {
          fprintf(stderr,
                  "ERROR: No synonym file name specified after -syn.\n\n");
          RETURN_ERROR;
        }
        SynonymFileName = argv[x];
        Synonyms = GDT_TRUE;
        LastUsed = x;
      }
    }
    x++;
  }
  
  x = LastUsed + 1;
  
  INT NumFiles = argc - x;

  // Interactive mode: ask for whatever required item is still missing.
  // Only when stdin/stderr are terminals; scripts keep the old behavior.
  std::vector<char*> PromptedArgv;
  std::vector<std::string> PromptedFiles;
  std::vector<std::string> ExpandedFiles;
  const bool NeedDb = DBName.Equals("");
  const bool NeedType = (DocumentType.GetLength() == 0);
  const bool NeedFiles = FileList.Equals("") && (NumFiles <= 0);
  // A missing -t is not by itself a reason to prompt: it means plain text.
  if (Interactive && (NeedDb || NeedFiles)) {
    using namespace iindex_prompt;
    FILE *in = stdin, *out = stderr;
    bool Cancelled = false;

    if (NeedType) {
      std::vector<std::string> Names;
      GetDocTypeNames(Names);
      std::string Answer;
      if (!PromptChoice(in, out, "Document types (press Enter for plain text):",
			Names, "", Answer)) {
	Cancelled = true;
      } else {
	DocumentType = Answer.c_str();
      }
    }
    if (!Cancelled && NeedDb) {
      std::string Answer;
      if (!PromptLine(in, out, "Database name (root path for index files)",
		      IsearchDefaultDbName, Answer)) {
	Cancelled = true;
      } else {
	DBName = Answer.c_str();
      }
    }
    if (!Cancelled && NeedFiles) {
      std::string Answer;
      if (!PromptLine(in, out,
	    "Files, directories or wildcards to index (separate with spaces)",
	    "", Answer) || Answer.empty()) {
	Cancelled = true;
      } else {
	bool AnyDir = false;
	size_t pos = 0;
	while (pos < Answer.size()) {
	  while (pos < Answer.size() && isspace((unsigned char)Answer[pos])) pos++;
	  size_t e = pos;
	  while (e < Answer.size() && !isspace((unsigned char)Answer[e])) e++;
	  if (e > pos) PromptedFiles.push_back(Answer.substr(pos, e - pos));
	  pos = e;
	}
	for (size_t i = 0; i < PromptedFiles.size(); i++) {
	  struct stat sb;
	  if (stat(PromptedFiles[i].c_str(), &sb) == 0 && S_ISDIR(sb.st_mode)) {
	    AnyDir = true;
	  }
	}
	if (AnyDir) {
	  bool Rec = true;
	  if (!PromptYesNo(in, out, "Descend into subdirectories?", true, Rec)) {
	    Cancelled = true;
	  } else if (Rec) {
	    Recursive = 1;
	  } else {
	    // Without -r a bare directory is skipped; index its immediate files.
	    for (size_t i = 0; i < PromptedFiles.size(); i++) {
	      struct stat sb;
	      if (stat(PromptedFiles[i].c_str(), &sb) == 0 && S_ISDIR(sb.st_mode)) {
		PromptedFiles[i] += "/*";
	      }
	    }
	  }
	}
      }
    }
    if (!Cancelled) {
      STRING Db = DBName;
      std::string DbStr((const char *)Db);
      // BUGFIX #3 (docs/BUG_CATALOG.md#srciindexcxx): this looked for .mdt
      // only, so a database with the SQLite document table was replaced
      // without asking.
      if (!AppendDb && !Update && MDT::Exists(Db)) {
	std::string Answer;
	if (!PromptChoice(in, out,
	      "Database " + DbStr + " already exists.",
	      std::vector<std::string>{"Replace", "Append", "Cancel"},
	      "Replace", Answer) || Answer == "Cancel") {
	  Cancelled = true;
	} else if (Answer == "Append") {
	  AppendDb = 1;
	}
      }
    }
    if (!Cancelled) {
      std::vector<std::string> Shown = PromptedFiles;
      if (!NeedFiles) {
	for (INT i = 0; i < NumFiles; i++) Shown.push_back(argv[x + i]);
      }
      if (!FileList.Equals("")) {
	Shown.clear();
      }
      std::string Cmd = BuildCommandLine((const char *)DBName,
					 (const char *)DocumentType,
					 AppendDb != 0, Recursive != 0, Shown);
      if (Update) Cmd += " -update";
      if (!FileList.Equals("")) {
	Cmd += " -f " + std::string((const char *)FileList);
      }
      fprintf(out, "\nAbout to run:\n  %s\n", Cmd.c_str());
      bool Go = true;
      if (!PromptYesNo(in, out, "Proceed?", true, Go) || !Go) {
	Cancelled = true;
      }
    }
    if (Cancelled) {
      fprintf(stderr, "Cancelled.\n");
      return 1;
    }
    if (NeedFiles) {
      // Expand wildcards here, as the shell would have for command-line args.
      for (size_t i = 0; i < PromptedFiles.size(); i++) {
	glob_t g;
#ifndef GLOB_TILDE
#define GLOB_TILDE 0  // not available on Cygwin; the shell expands ~ anyway
#endif
	if (glob(PromptedFiles[i].c_str(), GLOB_NOCHECK | GLOB_TILDE, NULL, &g) == 0) {
	  for (size_t j = 0; j < g.gl_pathc; j++) {
	    struct stat sb;
	    bool IsDir = (stat(g.gl_pathv[j], &sb) == 0 && S_ISDIR(sb.st_mode));
	    // A directory only survives when it was typed bare (recursive case).
	    if (IsDir && !Recursive) continue;
	    ExpandedFiles.push_back(g.gl_pathv[j]);
	  }
	}
	globfree(&g);
      }
      PromptedArgv.push_back(argv[0]);
      for (size_t i = 0; i < ExpandedFiles.size(); i++) {
	PromptedArgv.push_back((char *)ExpandedFiles[i].c_str());
      }
      argv = &PromptedArgv[0];
      argc = (int)PromptedArgv.size();
      x = 1;
      NumFiles = argc - x;
    }
  }

  if (DBName.Equals("")) {
    DBName = IsearchDefaultDbName;
  }

  INT z = x;
  
  if ( (FileList.Equals("")) && (NumFiles == 0) ) {
    fprintf(stderr,"ERROR: No files specified for indexing!\n");
    RETURN_ERROR;
  }
  
  if ( (!FileList.Equals("")) && (NumFiles != 0) ) {
    fprintf(stderr,"ERROR: Unable to handle -f and file names at the same time.\n");
    RETURN_ERROR;
  }
	
  // BUGFIX #7 (docs/BUG_CATALOG.md#srciindexcxx): two programs that changed one
  // database at the same time spoiled it, without a message. The lock is static
  // because some errors end the program with exit().
  static DBLOCK Lock;
  if (!Lock.TakeOrSay(DBName)) RETURN_ERROR;

  // BUGFIX #8 (docs/BUG_CATALOG.md#srciindexcxx): nobody could search while this
  // program worked, and if it failed, the old database was gone. Now searches go
  // on in the old files while it works on a copy. Static for the same reason; the lock is given back after the copy is deleted.
  static DBCOPY Copy;
  if (!DBCOPY::Recover(DBName)) RETURN_ERROR;

  // Without a database, the first update makes one.
  if (Update) AppendDb = MDT::Exists(DBName) ? 1 : 0;

  // The database is still untouched here.
  if (Stemming && !AppendDb && !Engine.Equals(EngineFts5)) {
    fprintf(stderr,"ERROR: -stem needs -engine %s. With -engine %s, a word never finds its\n"
	    "other forms.\n", EngineFts5, EngineIsearch);
    RETURN_ERROR;
  }
  if (Stemming && Language.Equals("rm")) {
    fprintf(stderr,"ERROR: There is no -stem for Romansh.\n");
    RETURN_ERROR;
  }

  //	RECLIST reclist;
  //	RECORD record;
  STRING PathName, FileName;
	
  printf("Building document list ...\n");
	
  // BUGFIX #5 (docs/BUG_CATALOG.md#srciindexcxx): the list of files was read
  // after the old database had been deleted, also if there was no such list.
  std::vector<std::string> Files;
  if (FileList.Equals("")) {
    for (z=0; z<NumFiles; z++) {
      for (const std::string& File : ExpandArgument(argv[z+x], Recursive))
	Files.push_back(File);
    }
  } else if (!ReadFileList(FileList, &Files)) {
    fprintf(stderr,"ERROR: Can't find file list (-f).\n");
    RETURN_ERROR;
  }

  // BUGFIX #9 (docs/BUG_CATALOG.md#srciindexcxx): a file that was not there was
  // skipped without a message. If it was the only one, an empty database took the
  // place of the old one.
  if (!Update) {
    std::vector<std::string> Found;
    for (const std::string& File : Files) {
      std::error_code Ignored;
      if (std::filesystem::exists(File, Ignored)) Found.push_back(File);
      else fprintf(stderr,"Warning: there is no file %s.\n", File.c_str());
    }
    Files = Found;
    if (Files.empty()) {
      fprintf(stderr,"ERROR: There are no files to index. Nothing was changed.\n");
      RETURN_ERROR;
    }
  }
  if (Synonyms && !IsFile(SynonymFileName)) {
    fprintf(stderr,"ERROR: Can't find the file of synonyms (-syn).\n");
    RETURN_ERROR;
  }
  if (!IsDocumentType(DocumentType)) {
    fprintf(stderr,"ERROR: Unknown document type specified.\n");
    RETURN_ERROR;
  }

  PIDBC pdb;
  STRING DBPathName, DBFileName, HomePathName;
  
  DBPathName = DBName;
  DBFileName = DBName;
  RemovePath(&DBFileName);
  RemoveFileName(&DBPathName);
  HomePathName = DBPathName;

  // The path and name of the files that this program writes
  STRING Target = DBName;
  if (!AppendDb && !InPlace && Copy.Start(DBName, GDT_FALSE)) {
    Target = Copy.GetStem();
    DBPathName = Target;
    RemoveFileName(&DBPathName);
  }
	
  if (!AppendDb && !Copy.IsStarted()) {
    STRING KillFile;
#if defined(_MSDOS) || defined(_WIN32)
    PCHR cKillFile;
#endif
		
    KillFile = DBName;
    KillFile.Cat(".dbi");
    StrUnlink(KillFile);
		
    KillFile = DBName;
    KillFile.Cat(DbExtFts);
    StrUnlink(KillFile);
    KillFile.Cat("-journal");
    StrUnlink(KillFile);

    KillFile = DBName;
    KillFile.Cat(".dfd");
    StrUnlink(KillFile);

    MDT::DeleteFiles(DBName);

    KillFile = DBName;
    KillFile.Cat(".num");
    StrUnlink(KillFile);
		
    KillFile = DBName;
    KillFile.Cat(".syn");
    StrUnlink(KillFile);
		
    KillFile = DBName;
    KillFile.Cat(".spx");
    StrUnlink(KillFile);
		
    KillFile = DBName;
    KillFile.Cat(".scx");
    StrUnlink(KillFile);
		
#if defined(_MSDOS) || defined(_WIN32)
    /*
     * For the moment you are out of luck if you have more then
     * 99 fields in an existing database.  You'll have to remove
     * the old database by hand before building the new database.
     */
    KillFile = "del ";
    KillFile.Cat(DBName);
    KillFile.Cat(".0*");
    cKillFile = KillFile.NewCString();
    if (system(cKillFile) != 0) {
      perror("system");
    }
    delete [] cKillFile;
    KillFile = "del ";
    KillFile.Cat(DBName);
    KillFile.Cat(".inx*");
    cKillFile = KillFile.NewCString();
    if (system(cKillFile) != 0) {
      perror("system");
    }
    delete [] cKillFile;
#else
    KillFile = DBName;
    KillFile.Cat(".[0-9]*");
    RemoveByPattern(KillFile);
    KillFile = DBName;
    KillFile.Cat(".inx*");
    RemoveByPattern(KillFile);
#endif
  }

  pdb = new IDBC(DBPathName, DBFileName, DocTypeOptions);
  

  std::vector<FILETOADD> ToAdd;
  for (const std::string& File : Files) {
    PathName = File.c_str();
    FileName = File.c_str();
    RemovePath(&FileName);
    RemoveFileName(&PathName);
    if (FileList.Equals("")) {
      std::error_code Ignored;
      const bool WithDatabase = std::filesystem::equivalent(
	PathName.Equals("") ? "." : (const CHR*)PathName,
	HomePathName.Equals("") ? "." : (const CHR*)HomePathName, Ignored);
      if ((WithDatabase && pdb->IsSystemFile(FileName)) ||
	  FileName.Equals("core")) {
	continue;
      }
    }
    ToAdd.push_back({File, DocumentType});
  }
	
  if (DebugFlag) {
    pdb->DebugModeOn();
  }

  if (!AppendDb) {
    pdb->KillAll();
    // The language first, because -stem depends on it
    if (Language.GetLength() > 0)
      pdb->SetLanguage(Language);
    if (Engine.GetLength() > 0 || Diacritics)
      pdb->SetEngine(Engine.GetLength() > 0 ? Engine : STRING(EngineIsearch),
		     Diacritics, Stemming);
  } else {
    STRING OldEngine;
    pdb->GetEngine(&OldEngine);
    if (Engine.GetLength() > 0 && !Engine.Equals(OldEngine)) {
      fprintf(stderr,"ERROR: The database was made with -engine %s. That can only be changed\n"
	      "by indexing all documents again, without -a.\n", (const char *)OldEngine);
      delete pdb;
      RETURN_ERROR;
    }
    STRING OldLanguage;
    pdb->GetLanguage(&OldLanguage);
    if (Language.GetLength() > 0 && !Language.Equals(OldLanguage)) {
      fprintf(stderr,"ERROR: The database was made with -language %s. That can only be changed\n"
	      "by indexing all documents again, without -a.\n", (const char *)OldLanguage);
      delete pdb;
      RETURN_ERROR;
    }
    if (Diacritics && !pdb->GetDiacritics()) {
      fprintf(stderr,"ERROR: The database was made without -diacritics. That can only be changed\n"
	      "by indexing all documents again, without -a.\n");
      delete pdb;
      RETURN_ERROR;
    }
    if (Stemming && !pdb->GetStemming()) {
      fprintf(stderr,"ERROR: The database was made without -stem. That can only be changed\n"
	      "by indexing all documents again, without -a.\n");
      delete pdb;
      RETURN_ERROR;
    }
    if (!pdb->IsDbCompatible()) {
      fprintf(stderr,"The specified database is not compatible with this version of Iindex.\n");
      fprintf(stderr,"A database built with 32-bit offsets (index format 7) cannot be read by a 64-bit build: reindex it.\n");
      fprintf(stderr,"You cannot append to a database created with a different version.\n");
      delete pdb;
      RETURN_ERROR;
    }
    // Also if no document has changed: "up to date" would be wrong.
    if (pdb->GetOpenError().GetLength() > 0) {
      fprintf(stderr, "ERROR: %s\n", (const CHR*)pdb->GetOpenError());
      delete pdb;
      RETURN_ERROR;
    }
    if (Update) {
      GDT_BOOLEAN Removed;
      // Only if there is something to do, because a copy takes time.
      const auto UseCopy = [&]() {
	if (InPlace) return;
	delete pdb;
	if (Copy.Start(DBName, GDT_TRUE)) {
	  Target = Copy.GetStem();
	  DBPathName = Target;
	  RemoveFileName(&DBPathName);
	}
	pdb = new IDBC(DBPathName, DBFileName, DocTypeOptions);
	if (DebugFlag) {
	  pdb->DebugModeOn();
	}
      };
      if (!BringUpToDate(pdb, &ToAdd, &Removed, UseCopy)) {
	delete pdb;
	RETURN_ERROR;
      }
      if (Removed) {
	delete pdb;
	pdb = new IDBC(DBPathName, DBFileName, DocTypeOptions);
	if (DebugFlag) {
	  pdb->DebugModeOn();
	}
      }
      if (ToAdd.empty()) {
	delete pdb;
	if (Synonyms) {
	  THESAURUS NewSynonyms(SynonymFileName, DBPathName, DBFileName);
	}
	if (!Copy.Finish()) RETURN_ERROR;
	RETURN_ZERO;
      }
    }
    FILE *fc;
    STRING CheckFile;
    pdb->StartChange();
    CheckFile = Target;
    CheckFile.Cat(".num");
    fc=pdb->ffopen(CheckFile,"r");
    if (fc==NULL) {
      STRING dbn;
      CheckFile=Target;
      CheckFile.Cat(".inx.1");
      dbn=Target;
      dbn.Cat(".inx");
      rename(dbn,CheckFile);
      CheckFile = Target;
      CheckFile.Cat(".num");
      fc=pdb->ffopen(CheckFile,"w");
      fprintf(fc,"%d\n",1);
      // IndexAppend patch - begin
      fclose(fc);
      
      delete pdb;
      pdb = new IDBC(DBPathName, DBFileName, DocTypeOptions);
      if (DebugFlag) {
	pdb->DebugModeOn();
      }
      
    } else {
      fclose(fc);
      // IndexAppend patch - end 
    }
    // IndexAppend patch
    //    fclose(fc);
  }
	
  /* Set Global Document Type to match -t if there isn''t already one */
  if (DocumentType.GetLength() >0) {
    STRING  GlobalDoctype;
    STRLIST slDocTypeOptions;
    pdb->GetGlobalDocType(&GlobalDoctype);
    if (GlobalDoctype == "") {
      pdb->SetGlobalDocType(DocumentType);
    }
    pdb->GetDocTypeOptions(&slDocTypeOptions);
    if (slDocTypeOptions.GetTotalEntries() > 0) {
      pdb->SetDocTypeOptions();
    }
  }
	
  for (const FILETOADD& File : ToAdd) {
    PathName = File.Name.c_str();
    FileName = File.Name.c_str();
    RemovePath(&FileName);
    RemoveFileName(&PathName);
    DocumentType = File.DocType;
    AddFile(pdb, PathName, FileName);
  }

  if (AppendDb) {
    printf("Adding to database ");
  } else {
    printf("Building database ");
  }
  DBName.Print();
  printf(":\n");
  
  if (MemoryUsage > 0) {
#ifndef MEMTEST
    pdb->SetIndexingMemory(MemoryUsage*1024*1024);
#else
    pdb->SetIndexingMemory(MemoryUsage*8*8);
#endif
  }

  pdb->SetDbState(IsearchDbStateBusy);

  pdb->SetMergeStatus(Merge);
  if (!pdb->Index()) {
    if (pdb->GetDbState() == IsearchDbStateInvalid) {
      fprintf(stderr,"Error: Could not find any files to index\n");
      if (Copy.IsStarted()) printf("The database was not changed.\n");
      delete pdb;
      RETURN_ERROR;
    }
    // With -update, documents may have been removed, and the files are not to be
    // tried again each time.
    delete pdb;
    if (Update) Copy.Finish();
    RETURN_ERROR;
  }

  pdb->FlushFiles();

  if (GILS) {
    printf("Creating GILS metadata...\n");
    printf("Any default values in ");
    MetaFn.Print();
    printf(" will be included.\n");
    // parse defaults file
    REGISTRY* metadef = parseMetaDefaults(MetaFn);
    STRING GilsBuffer,GilsFile;

    // MakeDbGilsRec(pdb, PathName, FileName, &GilsBuffer);
    time_t today;
    struct tm    *t;
    CHR *date=(CHR*)NULL;
    STRING DbName;

    // Not that of the copy
    DbName = HomePathName;
    AddTrailingSlash(&DbName);
    ExpandFileSpec(&DbName);
    DbName.Cat(DBFileName);
    
    today = time((time_t *)NULL);
    t = localtime(&today);
    if ((date = (CHR *)malloc(9))) {
      strftime(date,9,"%Y%m%d",t);
    }

    GilsFile = Target;
    GilsFile.Cat(".gils");
    FILE* fp = fopen(GilsFile, "wb");

    if (fp) {
      fprintf(fp, "<?XML VERSION=\"1.0\" ENCODING=\"UTF-8\" ?>\n");
      fprintf(fp, "<!DOCTYPE Locator SYSTEM \"xml.dtd\" >\n");

      fprintf(fp,"<Locator>\n");

      fprintf(fp,"  <Title>");
      fprintf(fp, "%s", (const char *)DbName);
      fprintf(fp,"</Title>\n");
      fprintf(fp,"  <Methodology>");
      fprintf(fp,"Automatically generated by CNIDR Iindex");
      fprintf(fp,"</Methodology>\n");
      
      fprintf(fp,"  <Control-Identifier>");
      fprintf(fp, "%s", (const char *)DbName);
  //  fprintf(fp,PathName);
  //  fprintf(fp,FileName);
      fprintf(fp,"</Control-Identifier>\n");
      fprintf(fp,"  <Language-of-Record>");
      fprintf(fp,"ENG");
      fprintf(fp,"</Language-of-Record>\n");
      
      fprintf(fp,"  <Date-of-Last-Modification>");
      fprintf(fp, "%s", date);
      fprintf(fp,"</Date-of-Last-Modification>\n");

      STRLIST position;
      metadef->PrintSgml(fp, position);
      pdb->WriteCentroid(fp);
      fprintf(fp, "</Locator>\n");
      fclose(fp);
    } else {
      perror(GilsFile);
    }
  }

  // Do we need to create a thesaurus?
  if (Synonyms) {
    THESAURUS *MyThesaurus;
    MyThesaurus = new THESAURUS(SynonymFileName,DBPathName, DBFileName);
    delete MyThesaurus;
  }

  pdb->SetDbState(IsearchDbStateReady);

  delete pdb;
  if (!Copy.Finish()) RETURN_ERROR;
  printf("Database files saved to disk.\n");
  
  RETURN_ZERO;
}
