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
#include <string>
#include <vector>
#include <algorithm>
#include <strings.h>

class IDBC : public IDB {
public:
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
      case (IndexingStatusParsingDocument):
	printf("   Parsing ");
	FileName->Print();
	//	printf(" ...\n");
	break;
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

static GDT_BOOLEAN IsSafeSystemArg(const CHR* value, const GDT_BOOLEAN allowWildcards)
{
  if (value == NULL || *value == '\0') {
    return GDT_FALSE;
  }
  for (const CHR* p = value; *p != '\0'; ++p) {
    const unsigned char c = static_cast<unsigned char>(*p);
    if (isalnum(c) || c == '/' || c == '.' || c == '_' || c == '-' || c == '+') {
      continue;
    }
    if (allowWildcards && (c == '*' || c == '?' || c == '[' || c == ']')) {
      continue;
    }
    return GDT_FALSE;
  }
  return GDT_TRUE;
}


/// Adds PathName/FileName to IdbPtr as one or more records. With no
/// Separator set, the whole file is one record. With a Separator set,
/// splits the file at each occurrence of Separator into multiple
/// records (mmap-backed on platforms with mmap, read()-based
/// otherwise), each spanning from just after the previous separator to
/// just before the next one.
void
AddFile(PIDB IdbPtr, STRING& PathName, STRING& FileName) {
  RECORD Record;
  Record.SetPathName(PathName);
  Record.SetFileName(FileName);
  Record.SetDocumentType(DocumentType);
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



/// Returns true for every flag Iindex understands.
static bool
IsKnownFlag(const STRING& Flag) {
  static const char *known[] = {
    "-o", "-d", "-f", "-t", "-s", "-merge", "-gils", "-meta", "-m", "-a",
    "-r", "-V", "-debug", "-erase", "-syn", "-h", "--help", NULL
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
    fprintf(stderr,"-s (X)  # Treat (X) as a separator for multiple documents within\n");
    fprintf(stderr,"        # a single file.\n");
    fprintf(stderr,"-t (X)  # Index as files of document type (X).\n");
    fprintf(stderr,"-f (X)  # Read list of file names to be indexed from file (X).\n");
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
  CHR Cwd[256];
  if (!getcwd(Cwd, 255)) {
    strcpy(Cwd, ".");
  }
  STRING Flag;
  STRING DBName;
  STRING MetaFn;
  MetaFn = "./meta.xml";
  STRING FileList;
  INT DebugFlag = 0;
  INT Recursive = 0;
  INT AppendDb = 0;
  GDT_BOOLEAN Merge=GDT_FALSE;
  GDT_BOOLEAN GILS=GDT_FALSE;
  INT x = 0;
  INT LastUsed = 0;
  STRING SynonymFileName;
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
	  RETURN_ZERO;
	}
	STRING S;
	S = argv[x];
	DocTypeOptions.AddEntry(S);
	LastUsed = x;
      }
      if (Flag.Equals("-d")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No database name specified after -d.\n\n");
	  RETURN_ZERO;
	}
	DBName = argv[x];
	LastUsed = x;
      }
      if (Flag.Equals("-f")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No file name specified after -f.\n\n");
	  RETURN_ZERO;
	}
	FileList = argv[x];
	LastUsed = x;
      }
      if (Flag.Equals("-t")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No document type name specified after -t.\n\n");
	  RETURN_ZERO;
	}
	DocumentType = argv[x];
	LastUsed = x;
      }
      if (Flag.Equals("-s")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No separator string specified after -s.\n\n");
	  RETURN_ZERO;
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
	  RETURN_ZERO;
	}
	MetaFn = argv[x];
	LastUsed = x;
      }
      if (Flag.Equals("-m")) {
	if (++x >= argc) {
	  fprintf(stderr,"ERROR: No memory usage specified after -m.\n\n");
	  RETURN_ZERO;
	}
	{
	  // More than this would overflow the buffer size, which is in bytes.
	  const long MaxMemoryUsage = MAXINDEXMEMORY / (1024*1024);
	  long Megabytes = strtol(argv[x], (PCHR*)NULL, 10);
	  if (Megabytes < 1)
	    Megabytes = 1;	// the default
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
      if (!AppendDb && MDT::Exists(Db)) {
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
    RETURN_ZERO;
  }
  
  if ( (!FileList.Equals("")) && (NumFiles != 0) ) {
    fprintf(stderr,"ERROR: Unable to handle -f and file names at the same time.\n");
    RETURN_ZERO;
  }
	
  //	RECLIST reclist;
  //	RECORD record;
  STRING PathName, FileName;
	
  printf("Building document list ...\n");
	
  PIDBC pdb;
  STRING DBPathName, DBFileName;
  
  DBPathName = DBName;
  DBFileName = DBName;
  RemovePath(&DBFileName);
  RemoveFileName(&DBPathName);
	
  if (!AppendDb) {
    STRING KillFile;
#if defined(_MSDOS) || defined(_WIN32)
    PCHR cKillFile;
#endif
		
    KillFile = DBName;
    KillFile.Cat(".dbi");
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
  
  if (!pdb->ValidateDocType(DocumentType)) {
    fprintf(stderr,"ERROR: Unknown document type specified.\n");
    delete pdb;
    RETURN_ZERO;
  }
	
  if (DebugFlag) {
    pdb->DebugModeOn();
  }

  if (!AppendDb) {
    pdb->KillAll();
  } else {
    if (!pdb->IsDbCompatible()) {
      fprintf(stderr,"The specified database is not compatible with this version of Iindex.\n");
      fprintf(stderr,"A database built with 32-bit offsets (index format 7) cannot be read by a 64-bit build: reindex it.\n");
      fprintf(stderr,"You cannot append to a database created with a different version.\n");
      delete pdb;
      RETURN_ZERO;
    }
    FILE *fc;
    STRING CheckFile;
    CheckFile = DBName;
    CheckFile.Cat(".num");
    fc=pdb->ffopen(CheckFile,"r");
    if (fc==NULL) {
      STRING dbn;
      CheckFile=DBName;
      CheckFile.Cat(".inx.1");
      dbn=DBName;
      dbn.Cat(".inx");
      rename(dbn,CheckFile);
      CheckFile = DBName;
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
	
  STRING AppTemp;
  CHR pAppTemp[80];
  pdb->ComposeDbFn(&AppTemp, ".ii~");
  AppTemp.GetCString(pAppTemp, 80);
	
  if ( FileList.Equals("") ) {
    INT y;
    STRING TheFile;
    for (z=0; z<NumFiles; z++) {
      TheFile = argv[z+x];
      if ( (!(pdb->IsSystemFile(TheFile))) &&
	   (strcmp(argv[z+x], "core") != 0) ) {
	y = chdir(argv[z+x]);
       if ((y == -1) 
	    && (TheFile.Search("*") == 0) 
	    && (TheFile.Search("?") == 0)) { 
          //  do not add the file if it contains a wildcard!!
	  PathName = argv[z+x];
	  FileName = argv[z+x];
	  RemovePath(&FileName);
	  RemoveFileName(&PathName);
	  AddFile(pdb, PathName, FileName);
	} else {
	  if (chdir(Cwd) != 0) {
	    perror(Cwd);
	  }
         if (Recursive 
	      || (TheFile.Search("*") > 0) 
	      || (TheFile.Search("?") > 0)) { 
            // Check to see if we still have a wildcard
           if (!IsSafeSystemArg(argv[z+x], GDT_TRUE) ||
               !IsSafeSystemArg(pAppTemp, GDT_FALSE)) {
             fprintf(stderr, "ERROR: Unsafe characters in file specification.\n");
             continue;
           }
           const size_t command_len = strlen(argv[z+x]) + strlen(pAppTemp) + 128;
           CHR *tempbuf = new CHR[command_len];
           if (Recursive) {
             // This is a recursive search for files.
				
#if defined(_MSDOS) || defined (_WIN32)
           /* Use the DOS dir command to generate the file list */
           snprintf(tempbuf, command_len, "dir /s /b %s > %s",
		     argv[z+x], pAppTemp);
#elif defined (ULTRIX)
           /* Ultrix doesn''t seem to like -follow. */
           snprintf(tempbuf, command_len, "find %s -name \"*\" -print > %s",
		     argv[z+x], pAppTemp);
#else
           snprintf(tempbuf, command_len, "find %s -name \"*\" -follow -print > %s",
		     argv[z+x], pAppTemp);
#endif
           } else { 
             // This must be a non recursive wildcard search 
#if defined(_MSDOS) || defined (_WIN32)
             /* Use the DOS dir command to generate the file list */
             snprintf(tempbuf, command_len, "dir /b %s > %s",
		       argv[z+x], pAppTemp);
#elif defined (ULTRIX)
             /* Ultrix doesn''t seem to like -follow. */
             snprintf(tempbuf, command_len, "find %s -name \"*\" -print > %s",
		       argv[z+x], pAppTemp);
#else
             snprintf(tempbuf, command_len, "find %s -name \"*\" -print > %s",
		       argv[z+x], pAppTemp);
#endif
           }
           if (system(tempbuf) != 0) {
             perror("system");
           }
           delete [] tempbuf;
						
	    
	    PFILE fp = fopen(AppTemp, "r");
	    CHR s[1024], t[1024];
	    STRING v;
	    if (!fp) {
	      fprintf(stderr,"ERROR: Can't generate file list (-r).\n");
	      delete pdb;
	      RETURN_ZERO;
	    }
	    while (fgets(s, 1023, fp) != NULL) {
	      if (s[strlen(s)-1] == '\n') {
		s[strlen(s)-1] = '\0';
	      }
	      v = s;
	      RemovePath(&v);
	      v.GetCString(t, 1024);
	      TheFile = t;
	      if ( (!(pdb->IsSystemFile(TheFile))) &&
		   (strcmp(t, pAppTemp) != 0) &&
		   (strcmp(t, "core") != 0) &&
		   (strlen(t) > 0) ) {
		y = chdir(s);
		if (y == -1) {
		  PathName = s;
		  FileName = s;
		  RemovePath(&FileName);
		  RemoveFileName(&PathName);
		  AddFile(pdb, PathName, FileName);
		} else {
		  if (chdir(Cwd) != 0) {
		    perror(Cwd);
		  }
		}
	      }
	    }
	    fclose(fp);
	    StrUnlink(AppTemp);
	  }
	}
      }
    }
  }
	
  if ( !FileList.Equals("") ) {
    CHR s[1024];
    PFILE fp=(PFILE)NULL;
    if (FileList.Equals("-")) {
      while (fgets(s, 1023, stdin) != NULL) {
	if (s[strlen(s)-1] == '\n') {
	  s[strlen(s)-1] = '\0';
	}
	PathName = s;
	FileName = s;
	RemovePath(&FileName);
	RemoveFileName(&PathName);
	AddFile(pdb, PathName, FileName);
      }
      if(fp)
	fclose(fp);
    } else {
      fp = fopen(FileList, "r");
      if (!fp) {
	fprintf(stderr,"ERROR: Can't find file list (-f).\n");
	delete pdb;
	RETURN_ZERO;
      }
      while (fgets(s, 1023, fp) != NULL) {
	if (s[strlen(s)-1] == '\n') {
	  s[strlen(s)-1] = '\0';
	}
	PathName = s;
	FileName = s;
	RemovePath(&FileName);
	RemoveFileName(&PathName);
	AddFile(pdb, PathName, FileName);
      }
      fclose(fp);
    }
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
  pdb->Index();
  if (pdb->GetDbState() == IsearchDbStateInvalid) {
    fprintf(stderr,"Error: Could not find any files to index\n");
    RETURN_ZERO;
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

    pdb->GetDbFileStem(&DbName);
    
    today = time((time_t *)NULL);
    t = localtime(&today);
    if ((date = (CHR *)malloc(9))) {
      strftime(date,9,"%Y%m%d",t);
    }

    GilsFile = DBName;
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
    }

    //    GilsBuffer.WriteFile(GilsFile);

    pdb->WriteCentroid(fp);
    fprintf(fp, "</Locator>\n");
    fclose(fp);
     
  }

  // Do we need to create a thesaurus?
  if (Synonyms) {
    THESAURUS *MyThesaurus;
    MyThesaurus = new THESAURUS(SynonymFileName,DBPathName, DBFileName);
    delete MyThesaurus;
  }

  pdb->SetDbState(IsearchDbStateReady);

  delete pdb;
  printf("Database files saved to disk.\n");
  
  RETURN_ZERO;
}
