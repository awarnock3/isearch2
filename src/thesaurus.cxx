// $Id: thesaurus.cxx,v 1.2 1999/04/22 18:19:53 cnidr Exp $
/************************************************************************
Copyright Notice

Copyright (c) A/WWW Enterprises, 1999.
************************************************************************/

/*@@@
File:		thesaurus.hxx
Version:	$Revision: 1.2 $
Description:	Class THESAURUS - Thesaurus and synonyms
Author:		Archie Warnock (warnock@awcubed.com), A/WWW Enterprises
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include "thesaurus.hxx"

/// For qsort(): compares two terms or two synonyms. If they are the same, the
/// one on the earlier line of the user's file is first.
template <class ENTRY> static INT
SortCmp(const void* x, const void* y) {
  ENTRY* const First = (ENTRY*)x;
  ENTRY* const Second = (ENTRY*)y;
  STRING s1, s2;
  First->GetString(&s1);
  Second->GetString(&s2);
  const INT Order = s1.Cmp(s2);
  if (Order != 0) return Order;
  return (First->GetGlobalStart() > Second->GetGlobalStart()) -
    (First->GetGlobalStart() < Second->GetGlobalStart());
}


/// The first entry of a sorted table that is the same as Term, or null.
template <class ENTRY> static ENTRY*
FindFirst(ENTRY* Table, const INT4 Count, const CHR* Term) {
  STRING Wanted = Term, Found;
  INT4 Low = 0, High = Count;
  while (Low < High) {
    const INT4 Middle = Low + (High - Low) / 2;
    Table[Middle].GetString(&Found);
    if (Found.Cmp(Wanted) < 0) Low = Middle + 1;
    else High = Middle;
  }
  if (Low == Count) return nullptr;
  Table[Low].GetString(&Found);
  return (Found.Cmp(Wanted) == 0) ? &Table[Low] : nullptr;
}

/////////////////////////////////////////////////////////////////
// Class: TH_PARENT
/////////////////////////////////////////////////////////////////
// Here are the methods for the parent terms
/// Constructs an unset parent-term entry.
TH_PARENT::TH_PARENT() {
  // BUGFIX #4 (docs/BUG_CATALOG.md#srcthesaurushxx): GlobalStart was
  // left indeterminate (Term, a STRING, self-initializes to empty
  // regardless). Matches the same "indeterminate primitive member"
  // category already fixed elsewhere this project.
  GlobalStart = 0;
}


TH_PARENT::~TH_PARENT() {
}


INT4
TH_PARENT::GetGlobalStart() {
  return(GlobalStart);
}


void
TH_PARENT::SetGlobalStart(INT4 x) {
  GlobalStart = x;
}


void 
TH_PARENT::GetString(STRING* TheTerm) {
  *TheTerm = Term;
}


void
TH_PARENT::SetString(const STRING& NewTerm) {
  Term = NewTerm;
}


// BUGFIX #5 (docs/BUG_CATALOG.md#srcthesaurushxx): this body was empty,
// unlike the adjacent (correct) operator= just below, which actually
// copies GlobalStart/Term. Not called anywhere in the tree, so this was
// dead code rather than an active bug, but clearly an unfinished
// implementation rather than an intentional no-op -- completed to
// match operator='s behavior.
void
TH_PARENT::Copy(const TH_PARENT& OtherValue) {
  GlobalStart = OtherValue.GlobalStart;
  Term = OtherValue.Term;
}


TH_PARENT&
TH_PARENT::operator=(const TH_PARENT& OtherValue) {
  GlobalStart = OtherValue.GlobalStart;
  Term = OtherValue.Term;
  return *this;
}


/////////////////////////////////////////////////////////////////
// Class: TH_PARENT_LIST
/////////////////////////////////////////////////////////////////


//  Here are the methods for handling lists of parent terms
/// Constructs an empty list with room for 100 entries (see AddEntry()
/// for growth beyond that).
TH_PARENT_LIST::TH_PARENT_LIST() {
  table = new TH_PARENT[100];
  Count = 0;
  MaxEntries = 100;
}


/// Appends NewParent, growing `table` first if it's already full.
void
TH_PARENT_LIST::AddEntry(const TH_PARENT& NewParent) {
  // BUGFIX #1 (docs/BUG_CATALOG.md#srcthesaurushxx): this used to write
  // table[Count] unconditionally against the fixed 100-entry table
  // allocated in the constructor, with no growth anywhere in this
  // class (unlike every sibling table-owning class this project --
  // ATTRLIST, DFDT, ...). Confirmed as a real heap-buffer-overflow via
  // a before/after test-revert under ASan, and confirmed actively
  // reachable (not just latent): the index-time THESAURUS constructor
  // parses a user-supplied synonym file and calls AddEntry() once per
  // parent term with no upper bound on the source file's size. Fixed
  // by growing `table` when full, mirroring ATTRLIST::Resize()'s body.
  if (Count == MaxEntries) {
    INT4 NewMaxEntries = MaxEntries * 2;
    PTH_PARENT NewTable = new TH_PARENT[NewMaxEntries];
    for (INT4 i = 0; i < Count; i++) {
      NewTable[i] = table[i];
    }
    delete [] table;
    table = NewTable;
    MaxEntries = NewMaxEntries;
  }
  table[Count] = NewParent;
  Count++;
}


/// Copies the entry at index into *TheParent; a no-op if index is out
/// of range.
void
TH_PARENT_LIST::GetEntry(const INT4 index, TH_PARENT* TheParent) {
  // BUGFIX #2 (docs/BUG_CATALOG.md#srcthesaurushxx): both GetEntry()
  // overloads guarded with `index <= Count`, not `index < Count`;
  // Count is the 0-based index of the next *unused* slot (see
  // AddEntry() above), so `index == Count` silently returned whatever
  // indeterminate/never-written entry happened to be at table[Count]
  // instead of leaving the output untouched. Every live call site
  // (THESAURUS::LoadParents()/LoadChildren()) only ever passes index in
  // [0, Count-1], so this wasn't reachable today, but it's a real
  // off-by-one in a public method.
  if (index < Count) {
    *TheParent = table[index];
  }
}


/// Returns a pointer to the entry at index, or nullptr if out of range.
TH_PARENT*
TH_PARENT_LIST::GetEntry(const INT4 index) {
  // BUGFIX #2, second overload -- see above.
  if (index < Count) {
    return(&table[index]);
  }
  return(nullptr);
}


INT4
TH_PARENT_LIST::GetCount() {
  return(Count);
}


void
TH_PARENT_LIST::Dump(PFILE fp) {
  INT4 ptr;
  STRING str;
  CHR *ch;

  if (fp) {
    for (INT4 i=0;i<Count;i++) {
      ptr = table[i].GetGlobalStart();
      table[i].GetString(&str);
      ch = str.NewCString();
      fprintf(fp,"[%d]\t%s\n",ptr,ch);
      delete [] ch;
    }
  }
}


void
TH_PARENT_LIST::WriteTable(PFILE fp) {
  INT4 ptr;
  STRING str;

  if (fp) {
    fwrite((CHR*)&Count,1,sizeof(INT4),fp);
    
    for (INT4 i=0;i<Count;i++) {
      ptr = table[i].GetGlobalStart();
      //      table[i].GetString(&str);
      fwrite((CHR*)&ptr,1,sizeof(INT4),fp);
    }
  }
}


void
TH_PARENT_LIST::LoadTable(PFILE fp) {
  INT4 ptr,x;
  STRING str;

  if (fp) {
    // BUGFIX #11 (docs/BUG_CATALOG.md#srcthesauruscxx): the entries were
    // read into the table from the constructor, which has room for 100. With
    // more synonyms, "Isearch -syn" wrote past its end and crashed.
    x = fread((CHR*)&Count,1,sizeof(INT4),fp);
    if (x != sizeof(INT4) || Count < 0) {
      Count = 0;
      return;
    }
    if (Count > MaxEntries) {
      delete [] table;
      table = new TH_PARENT[Count];
      MaxEntries = Count;
    }

    for (INT4 i=0;i<Count;i++) {
      x = fread((CHR*)&ptr,1,sizeof(INT4),fp);
      if (x > 0) {
	table[i].SetGlobalStart(ptr);
	table[i].SetString("");
      } else {
	table[i].SetGlobalStart(0);
      }
    }
  } else {
    Count = 0;
  }
}


void 
TH_PARENT_LIST::Sort() {
  qsort((void *)table, Count, sizeof(TH_PARENT), SortCmp<TH_PARENT>);
}


void*
TH_PARENT_LIST::Search(const void* term) {
  return FindFirst(table, Count, (const CHR*)term);
}


TH_PARENT_LIST::~TH_PARENT_LIST() {
  delete [] table;
}


/////////////////////////////////////////////////////////////////
// Class: TH_ENTRY
/////////////////////////////////////////////////////////////////
// Here are the methods for the child terms
/// Constructs an unset child-term entry.
TH_ENTRY::TH_ENTRY() {
  // BUGFIX #4, second class -- see TH_PARENT's constructor above.
  GlobalStart = 0;
  ParentPtr = 0;
}


void 
TH_ENTRY::SetGlobalStart(INT4 x) {
  GlobalStart=x;
}


INT4 
TH_ENTRY::GetGlobalStart() {
  return(GlobalStart);
}


void
TH_ENTRY::SetString(const STRING& NewTerm) {
  Term = NewTerm;
}


void
TH_ENTRY::GetString(STRING* TheTerm) {
  *TheTerm = Term;
}



void 
TH_ENTRY::SetParentPtr(INT4 x) {
  ParentPtr=x;
}

  
INT4 
TH_ENTRY::GetParentPtr() {
  return(ParentPtr);
}


TH_ENTRY::~TH_ENTRY() {
}



/////////////////////////////////////////////////////////////////
// Class: TH_ENTRY_LIST
/////////////////////////////////////////////////////////////////

//  Here are the methods for handling lists of parent terms
/// Constructs an empty list with room for 100 entries (see AddEntry()
/// for growth beyond that).
TH_ENTRY_LIST::TH_ENTRY_LIST() {
  table = new TH_ENTRY[100];
  Count = 0;
  MaxEntries = 100;
}


/// Appends NewChild, growing `table` first if it's already full.
void
TH_ENTRY_LIST::AddEntry(const TH_ENTRY& NewChild) {
  // BUGFIX #1, second class -- see TH_PARENT_LIST::AddEntry() above.
  // Confirmed actively reachable via the same THESAURUS constructor,
  // which calls this once per *child* term parsed from the
  // user-supplied synonym file (typically several per parent).
  if (Count == MaxEntries) {
    INT4 NewMaxEntries = MaxEntries * 2;
    PTH_ENTRY NewTable = new TH_ENTRY[NewMaxEntries];
    for (INT4 i = 0; i < Count; i++) {
      NewTable[i] = table[i];
    }
    delete [] table;
    table = NewTable;
    MaxEntries = NewMaxEntries;
  }
  table[Count] = NewChild;
  Count++;
}


/// Copies the entry at index into *TheChild; a no-op if index is out of
/// range.
void
TH_ENTRY_LIST::GetEntry(const INT4 index, TH_ENTRY* TheChild) {
  // BUGFIX #2, second class -- see TH_PARENT_LIST::GetEntry() above.
  if (index < Count) {
    *TheChild = table[index];
  }
}


/// Returns a pointer to the entry at index, or nullptr if out of range.
TH_ENTRY*
TH_ENTRY_LIST::GetEntry(const INT4 index) {
  // BUGFIX #2, second class, second overload.
  if (index < Count) {
    return(&table[index]);
  }
  return(nullptr);
}


INT4
TH_ENTRY_LIST::GetCount() {
  return(Count);
}


void
TH_ENTRY_LIST::Dump(PFILE fp) {
  INT4 ptr1, ptr2;
  STRING str;
  CHR *ch;

  if (fp) {
    for (INT4 i=0;i<Count;i++) {
      ptr1 = table[i].GetGlobalStart();
      ptr2 = table[i].GetParentPtr();
      table[i].GetString(&str);
      ch = str.NewCString();
      fprintf(fp,"[%d]\t%s, child of %d\n",ptr1,ch,ptr2);
      delete [] ch;
    }
  }
}


void
TH_ENTRY_LIST::WriteTable(PFILE fp) {
  INT4 ptr1,ptr2;
  STRING str;

  if (fp) {
    fwrite((CHR*)&Count,1,sizeof(INT4),fp);
    
    for (INT4 i=0;i<Count;i++) {
      ptr1 = table[i].GetGlobalStart();
      ptr2 = table[i].GetParentPtr();
      fwrite((CHR*)&ptr1,1,sizeof(INT4),fp);
      fwrite((CHR*)&ptr2,1,sizeof(INT4),fp);
    }
  }
}


void
TH_ENTRY_LIST::LoadTable(PFILE fp) {
  INT4 ptr,x;
  STRING str;

  if (fp) {
    // BUGFIX #11, second class -- see TH_PARENT_LIST::LoadTable() above.
    x = fread((CHR*)&Count,1,sizeof(INT4),fp);
    if (x != sizeof(INT4) || Count < 0) {
      Count = 0;
      return;
    }
    if (Count > MaxEntries) {
      delete [] table;
      table = new TH_ENTRY[Count];
      MaxEntries = Count;
    }

    for (INT4 i=0;i<Count;i++) {
      x = fread((CHR*)&ptr,1,sizeof(INT4),fp);
      if (x > 0) {
	table[i].SetGlobalStart(ptr);
	table[i].SetString("");
      } else {
	table[i].SetGlobalStart(0);
      }

      x = fread((CHR*)&ptr,1,sizeof(INT4),fp);
      if (x > 0) {
	table[i].SetParentPtr(ptr);
      } else {
	table[i].SetParentPtr(0);
      }
    }
  } else {
    Count = 0;
  }
}


void 
TH_ENTRY_LIST::Sort() {
  qsort((void *)table, Count, sizeof(TH_ENTRY), SortCmp<TH_ENTRY>);
}


void*
TH_ENTRY_LIST::Search(const void* term) {
  return FindFirst(table, Count, (const CHR*)term);
}


TH_ENTRY_LIST::~TH_ENTRY_LIST() {
  delete [] table;
}




/////////////////////////////////////////////////////////////////
// Class: THESAURUS
/////////////////////////////////////////////////////////////////
// This is the search-time constructor
const CHR* DbExtDbSynonyms     = ".syn";
const CHR* DbExtDbSynParents   = ".spx";
const CHR* DbExtDbSynChildren  = ".scx";


// BUGFIX #10 (docs/BUG_CATALOG.md#srcthesauruscxx): a database in the current
// directory ("Iindex -d DB") has no path, and its synonyms went to "/DB.syn".
// For anyone but root that failed, and nothing said so.
/// The path of the files with the synonyms, without the extension.
static STRING
SynonymStem(const STRING& DbPathName, const STRING& DbFileName) {
  STRING Stem = DbPathName;
  if (Stem.GetLength() > 0)
    Stem.Cat("/");
  Stem.Cat(DbFileName);
  return Stem;
}


// This is the search-time constructor
THESAURUS::THESAURUS(const STRING& DbPathName, const STRING& DbFileName,
		     const LETTERFOLD Fold) : Letters(Fold) {
  STRING Fn;
  Fn = SynonymStem(DbPathName, DbFileName);

  SetFileName(Fn);

  LoadParents();
  LoadChildren();
  SortByKey();
  //  cout << "Parents-----------" << endl;
  //  Parents.Dump(stdout);
  //  cout << "Children----------" << endl;
  //  Children.Dump(stdout);
}


// This is the index-time constructor.  It parses the input file and
// creates the synonym table and the indexes for parents and children.
THESAURUS::THESAURUS(const STRING& SourceFileName, const STRING& DbPathName,
		     const STRING& DbFileName) {
  STRING sBuf;
  STRING SynStringFileName, SynParentFileName, SynChildFileName;
  STRING ParentString, ChildString, ThisChild;
  STRLIST ChildrenList;

  STRINGINDEX eq_sign, num_sign;
  CHR *pBuf, *b;
  SIZE_T nChildren;
  SIZE_T ParentGP,ChildOffset;
  FILE *Fp;

  TH_PARENT TheParent;
  TH_ENTRY  TheChild;
  
  // Create the file names for the thesaurus files
  // -- dbname.syn holds the actual text synonyms
  // -- dbname.spx holds the index of parent terms
  // -- dbname.scx holds the index of child terms
  SynStringFileName = SynonymStem(DbPathName, DbFileName);

  SetFileName(SynStringFileName);

  // Read in the user-specified file
  sBuf.ReadFile(SourceFileName);

  // Dump it into a character buffer and parse it on newlines
  b = sBuf.NewCString();
  pBuf = strtok(b,"\n");

  // BUGFIX #6 (docs/BUG_CATALOG.md#srcthesaurushxx): pBuf went straight
  // into the parsing loop below with no null check. strtok() returns
  // nullptr when there's nothing to tokenize -- reachable whenever
  // ReadFile() above doesn't populate sBuf (its own return value was
  // never checked): SourceFileName not existing, or existing but
  // genuinely empty, both leave sBuf empty. Confirmed real with a
  // standalone repro: a nonexistent SourceFileName crashed with a
  // SIGSEGV (null-pointer read) at the very first `*pBuf` below.
  // Fixed by skipping the parsing loop entirely when there's nothing
  // to parse -- an empty/missing source file degenerates to an empty
  // thesaurus, the same "gracefully handle missing input" convention
  // OpenParentsFile()/OpenChildrenFile()'s own callers already use.
  if (!pBuf) {
    delete [] b;
    return;
  }

  // Now, pBuf points to one synonym definition
  ParentGP = 0;

  // BUGFIX #7 (docs/BUG_CATALOG.md#srcthesaurushxx): found while fixing
  // BUGFIX #6 just above -- `b` (NewCString()'d, only freed via
  // `delete [] b;` after the parsing loop completes normally) was never
  // freed on this early-return path either, leaking it whenever
  // OpenSynonymFile("wb") fails (e.g. DbPathName not writable/
  // nonexistent) -- a real, if narrow, memory leak on a plausible
  // indexing-time failure mode.
  Fp = OpenSynonymFile("wb");
  if (!Fp) {
    delete [] b;
    return;
  }

  do {
    // Skip what is after a #, and lines without a term or without synonyms.
    // BUGFIX #12, continued: the term kept the blanks before the =, so in
    // "seek = find", a search for "seek" did not find "find".
    ParentString = pBuf;
    num_sign = ParentString.Search('#');
    if (num_sign > 0)
      ParentString.EraseAfter(num_sign-1);
    ParentString.UpperCase();
    ChildString = ParentString;
    eq_sign = ParentString.Search('=');
    if (eq_sign > 0) {
      ChildString.EraseBefore(eq_sign+1);
      ParentString.EraseAfter(eq_sign-1);
      ParentString.Trim();
      ParentString.TrimLeading();
    }
    if (eq_sign > 0 && ParentString.GetLength() > 0) {
      // Clean the children one by one, and keep where each will be in the
      // synonym file
      STRLIST Words;
      ChildrenList.Clear();
      Words.Split('+',ChildString);
      nChildren = Words.GetTotalEntries();
      ChildOffset = ParentGP + ParentString.GetLength() + 1;
      for (SIZE_T x=1;x<=nChildren;x++) {
	Words.GetEntry(x,&ThisChild);
	ThisChild.Trim();
	ThisChild.TrimLeading();
	if (ThisChild.GetLength() == 0)
	  continue;
	ChildrenList.AddEntry(ThisChild);

	TheChild.SetString(ThisChild);
	TheChild.SetParentPtr(ParentGP);
	TheChild.SetGlobalStart(ChildOffset);
	Children.AddEntry(TheChild);
	ChildOffset += ThisChild.GetLength()+1;
      }
      TheParent.SetString(ParentString);
      TheParent.SetGlobalStart(ParentGP);
      Parents.AddEntry(TheParent);

      // Write the entry out to the synonym file
      ChildrenList.Join("+",&ChildString);
      ParentString += "=";
      ParentString += ChildString;
      ParentString += "\n";
      ParentString.Print(Fp);

      // Update to point to the start of the next line in the file
      ParentGP += ParentString.GetLength();
    }
  } while ( (pBuf = strtok(nullptr,"\n")) );

  delete [] b;
  fclose(Fp);

  // Write out the index of the parents
  Parents.Sort();

  Fp = OpenParentsFile("wb");
  if (Fp) {
    Parents.WriteTable(Fp);
    fclose(Fp);
  }

  // Write out the index of the children
       //  Children.Dump(stdout);
  Children.Sort();
  //  cout << "------------" << endl;
  //  Children.Dump(stdout);
  Fp = OpenChildrenFile("wb");
  if (Fp) {
    Children.WriteTable(Fp);
    fclose(Fp);
  }
  SortByKey();
}


// BUGFIX #15 (docs/BUG_CATALOG.md#srcthesauruscxx): only ASCII letters were
// made capitals before words were compared. With "Ecole = lycee", both
// with their accents, neither "ecole" nor that with an accent had a synonym.
STRING
THESAURUS::Key(const STRING& Word) const {
  STRING Result = Word;
  if (Letters != FOLD_NOTHING) {
    std::string Folded;
    FoldLetters((const CHR*)Word, Word.GetLength(), Letters, &Folded);
    Result = STRING(Folded.data(), (STRINGINDEX)Folded.size());
  }
  Result.UpperCase();
  return Result;
}


void
THESAURUS::SortByKey() {
  STRING Word;
  for (INT4 i = 0; i < Parents.GetCount(); i++) {
    Parents.GetEntry(i)->GetString(&Word);
    Parents.GetEntry(i)->SetString(Key(Word));
  }
  for (INT4 i = 0; i < Children.GetCount(); i++) {
    Children.GetEntry(i)->GetString(&Word);
    Children.GetEntry(i)->SetString(Key(Word));
  }
  Parents.Sort();
  Children.Sort();
}


GDT_BOOLEAN
THESAURUS::IsSame(const STRING& Word, const STRING& Other) const {
  return Key(Word) == Key(Other);
}


void
THESAURUS::SetFileName(const STRING& Fn) {
  BaseFileName = Fn;
}


void
THESAURUS::GetFileName(STRING* Fn) {
  *Fn = BaseFileName;
}


FILE*
THESAURUS::OpenSynonymFile(const char *mode) {
  STRING Fn;
  FILE* Fp;
  Fn = BaseFileName;
  Fn.Cat(DbExtDbSynonyms);
  Fp = fopen(Fn,mode);
  return(Fp);
}


FILE*
THESAURUS::OpenParentsFile(const char *mode) {
  STRING Fn;
  Fn = BaseFileName;
  Fn.Cat(DbExtDbSynParents);
  return(fopen(Fn,mode));
}


FILE*
THESAURUS::OpenChildrenFile(const char *mode) {
  STRING Fn;
  Fn = BaseFileName;
  Fn.Cat(DbExtDbSynChildren);
  return(fopen(Fn,mode));
}


void
THESAURUS::GetIndirectString(PFILE fp, const INT4 ptr, STRING* term) {
  CHR buf[MAX_SYN_LENGTH+1],*b;

  // Offset into the synonym table and read the row
  Fseek64(fp,ptr,SEEK_SET);
  if (!fgets(buf,MAX_SYN_LENGTH,fp)) {
    *term = "";
    return;
  }
  
  // Get the parent from before the = sign
  // BUGFIX #12 (docs/BUG_CATALOG.md#srcthesauruscxx): b was not checked. A
  // line of blanks in the user's file gave the line "=", and with it every
  // "Isearch -syn" crashed.
  b = strtok(buf,"=+\n");
  *term = b ? b : "";
  term->Trim();
}


void
THESAURUS::LoadParents() {
  FILE *fp;
  INT4 TheCount,ThePtr;
  TH_PARENT *TheParent;
  STRING b;

  // Load up the starting pointers into the parent list
  fp = OpenParentsFile("rb");
  if (!fp)
    return;
  Parents.LoadTable(fp);
  fclose(fp);

  fp = OpenSynonymFile("rb");
  if (!fp)
    return;
  TheCount = Parents.GetCount();
  for (INT4 i=0;i<TheCount;i++) {
    TheParent = Parents.GetEntry(i); // Get ptr to the entry
    ThePtr = TheParent->GetGlobalStart() ; // get the offset
    GetIndirectString(fp,ThePtr,&b);

    // Save the string
    TheParent->SetString(b);
  } // Done loading parents
  // BUGFIX #13 (docs/BUG_CATALOG.md#srcthesauruscxx): never closed, here and
  // in LoadChildren().
  fclose(fp);
}


void
THESAURUS::LoadChildren() {
  FILE *fp;
  INT4 TheCount,ThePtr;
  TH_ENTRY *TheEntry;
  STRING b;

  // Load up the starting pointers into the parent list
  fp = OpenChildrenFile("rb");
  if (!fp)
    return;
  Children.LoadTable(fp);
  fclose(fp);

  //  Children.Dump(stdout);

  fp = OpenSynonymFile("rb");
  if (!fp)
    return;
  TheCount = Children.GetCount();
  for (INT4 i=0;i<TheCount;i++) {
    TheEntry = Children.GetEntry(i); // Get ptr to the entry
    ThePtr = TheEntry->GetGlobalStart() ; // get the offset
    GetIndirectString(fp,ThePtr,&b);

    // Save the string
    TheEntry->SetString(b);
  } // Done loading children
  fclose(fp);
}


GDT_BOOLEAN 
THESAURUS::MatchParent(const STRING& ParentTerm, INT4 *ptr) {
  GDT_BOOLEAN matched=GDT_FALSE;
  STRING TheTerm;
  TH_PARENT *p;
  CHR *s;

  TheTerm = Key(ParentTerm);
  s = TheTerm.NewCString();
  p = (TH_PARENT*)Parents.Search(s);
  if (p) {
    *ptr = p->GetGlobalStart();
    matched=GDT_TRUE;
  }
  delete [] s;
  return(matched);
}


// Given the term, go get a list of child terms.  Always return at least
// the original term in the list, so it is always safe to use the 
// returned value
void
THESAURUS::GetChildren(const STRING& ParentTerm, STRLIST* Children) {
  INT4 ptr;
  FILE *fp;
  CHR buf[MAX_SYN_LENGTH+1];
  STRING TheEntry;

  if (MatchParent(ParentTerm,&ptr)) {
    fp = OpenSynonymFile("rb");
    if (!fp)
      return;
    Fseek64(fp,ptr,SEEK_SET);
    // BUGFIX #14 (docs/BUG_CATALOG.md#srcthesauruscxx): of a line longer than
    // MAX_SYN_LENGTH, only the start was read, with a part of a word at its end.
    while (fgets(buf,MAX_SYN_LENGTH,fp)) {
      TheEntry.Cat(buf);
      if (strchr(buf,'\n'))
	break;
    }
    // BUGFIX #8 (docs/BUG_CATALOG.md#srcthesaurushxx): fp was never
    // closed on this, the normal/success path -- only the fgets()
    // failure branch above closed it. Every successful GetChildren()
    // call leaked a FILE* (confirmed via /proc/self/fd inspection);
    // since ExpandQuery() (src/squery.cxx) calls this once per query
    // term during synonym expansion, a long-running search process
    // doing repeated thesaurus-expanded queries would eventually
    // exhaust its file descriptor limit.
    fclose(fp);
    // BUGFIX #9 (docs/BUG_CATALOG.md#srcthesaurushxx): fgets() reads the
    // trailing '\n' into buf, and it was never stripped before the
    // Replace/Split below -- so the last child term in the list came
    // back with an embedded newline (e.g. "PUPPY\n" instead of "PUPPY").
    // Confirmed via a standalone repro. Reachable through the live
    // SQUERY::ExpandQuery() synonym-expansion path, which uses the
    // returned child terms directly to build OR'd query terms -- a
    // newline-suffixed term would silently fail to match anything in
    // the index. Same Trim() convention already used elsewhere in this
    // file (see the index-time constructor) to strip fgets()'s newline.
    TheEntry.Trim();
    TheEntry.Replace("=","+");
    Children->Split('+',TheEntry);
  } else {
    Children->Clear();
    Children->AddEntry(ParentTerm);
  }
}


// Tell the caller if there is a match in the list of children terms
GDT_BOOLEAN 
THESAURUS::MatchChild(const STRING& Term, INT4 *ptr) {
  GDT_BOOLEAN matched=GDT_FALSE;
  STRING TheTerm;
  TH_ENTRY *p;
  CHR *s;

  TheTerm = Key(Term);
  s = TheTerm.NewCString();
  p = (TH_ENTRY*)Children.Search(s);
  if (p) {
    *ptr = p->GetParentPtr();
    matched=GDT_TRUE;
  }
  delete [] s;
  return(matched);
}


// Given the term, look for the parent term.  If no parent term is found,
// return the original term, so it is always safe to use the returned value
void
THESAURUS::GetParent(const STRING& ChildTerm, STRING* TheParent) {
  INT4 ptr;
  FILE *fp;
  STRING TheEntry;

  if (MatchChild(ChildTerm,&ptr)) {
    fp = OpenSynonymFile("rb");
    if (!fp)
      return;
    GetIndirectString(fp,ptr,TheParent);
    // BUGFIX #8 (docs/BUG_CATALOG.md#srcthesaurushxx): same missing
    // fclose() as GetChildren() above -- fp was opened but never closed
    // on this path. GetIndirectString() only reads through the FILE*,
    // it doesn't own or close it.
    fclose(fp);
  } else {
    *TheParent=ChildTerm;
  }
}


THESAURUS::~THESAURUS() {
}

#ifdef MAIN
int
main(int argc, char** argv) {
  STRING Flag;
  INT x=0;
  STRING SynonymFileName;
  STRING DbPath,DbName;
  GDT_BOOLEAN HaveSynonyms=GDT_FALSE;
  INT LastUsed = 0;
  STRLIST Children;

  STRING ParentTerm,ChildTerm;
  ParentTerm = "spatial";
  ChildTerm = "terrestrial";

  DbPath = "/tmp";
  DbName = "test";

  while (x < argc) {
    if (argv[x][0] == '-') {
      Flag = argv[x];
      if (Flag.Equals("-syn")) {
        if (++x >= argc) {
          fprintf(stderr,
                  "ERROR: No synonym file name specified after -syn.\n\n");
          EXIT_ERROR;
        }
        SynonymFileName = argv[x];
        HaveSynonyms = GDT_TRUE;
        LastUsed = x;
      }
    }
    x++;
  }

  if (HaveSynonyms) {
    THESAURUS *MyThesaurus;
  
    // Build a new thesaurus
    MyThesaurus = new THESAURUS(SynonymFileName,DbPath,DbName);
    delete MyThesaurus;

    // Load an existing thesaurus
    cout << "-------" << endl;
    MyThesaurus = new THESAURUS(DbPath,DbName);

    // Look for the children matching a parent term
    MyThesaurus->GetChildren(ParentTerm,&Children);
    cout << "Children for " << ParentTerm << ":" << endl;
    Children.Dump(stdout);
    cout << "-------" << endl;
    MyThesaurus->GetParent(ChildTerm,&ParentTerm);
    cout << "Parent of " << ChildTerm << " is " << ParentTerm << endl;
    // Clean up
    delete MyThesaurus;

  }
  EXIT_ZERO;
}

#endif
