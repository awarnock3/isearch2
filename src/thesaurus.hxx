// $Id: thesaurus.hxx,v 1.1 1999/04/17 03:23:50 cnidr Exp $
/************************************************************************
Copyright Notice

Copyright (c) A/WWW Enterprises, 1999.
************************************************************************/

/*@@@
File:		thesaurus.hxx
Version:	$Revision: 1.1 $
Description:	Class THESAURUS - Thesaurus and synonyms
Author:		Archie Warnock (warnock@awcubed.com), A/WWW Enterprises
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef THES_HXX
#define THES_HXX

#include <stdlib.h>
#include "defs.hxx"
#include "common.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "strlist.hxx"


class TH_PARENT {
public:
  TH_PARENT();
  /// Where the line of the term begins in the .syn file.
  INT4   GetGlobalStart();
  /// Sets where the line of the term begins in the .syn file.
  void   SetGlobalStart(INT4 x);
  /// The term.
  void   GetString(STRING* TheParent);
  /// Sets the term.
  void   SetString(const STRING& NewParent);
  /// Copies another entry, as the assignment does. Nothing calls it.
  void   Copy(const TH_PARENT& OtherValue);
  /// Copies another entry.
  TH_PARENT& operator=(const TH_PARENT& OtherValue);
  /// Does nothing.
  ~TH_PARENT();

private:
  INT4   GlobalStart;
  STRING Term;
};

typedef TH_PARENT* PTH_PARENT;


/// Owns a heap-allocated, growable table of TH_PARENT entries. Grows
/// automatically in AddEntry() when full (see BUGFIX #1). Non-copyable:
/// no live call site ever copies one, so the copy constructor and
/// operator= are both deleted rather than given deep-copy semantics.
class TH_PARENT_LIST {
public:
  TH_PARENT_LIST();
  // BUGFIX #3 (docs/BUG_CATALOG.md#srcthesaurushxx): TH_PARENT_LIST
  // owned `table` (heap-allocated, freed in ~TH_PARENT_LIST()) with no
  // user-declared copy constructor or operator= -- the compiler-
  // generated ones shallow-copied `table`, confirmed to cause a
  // heap-use-after-free (ASan) on copy. No live call site ever copies a
  // TH_PARENT_LIST, so it's made explicitly non-copyable rather than
  // given deep-copy semantics.
  /// Not possible: the list owns its table.
  TH_PARENT_LIST(const TH_PARENT_LIST&) = delete;
  /// Not possible: the list owns its table.
  TH_PARENT_LIST& operator=(const TH_PARENT_LIST&) = delete;
  void AddEntry(const TH_PARENT& NewParent);
  void GetEntry(const INT4 index, TH_PARENT* TheParent);
  TH_PARENT* GetEntry(const INT4 index);
  /// The number of terms.
  INT4 GetCount();
  /// Prints the terms, to look for mistakes.
  void Dump(PFILE fp);
  /// Reads where the terms are from the .spx file. The terms themselves
  /// stay empty, until THESAURUS::LoadParents() reads them.
  void LoadTable(PFILE fp);
  /// Writes where the terms are to the .spx file.
  void WriteTable(PFILE fp);
  /// Sorts the terms by name, for Search().
  void Sort();
  /// Finds a term, a C string as THESAURUS::Key() makes it. The result is a TH_PARENT
  /// that belongs to the list, or null.
  void *Search(const void* term);
  /// Frees the terms.
  ~TH_PARENT_LIST();

private:
  PTH_PARENT table; // The table of all parent terms
  INT4       Count;
  INT4       MaxEntries;
};


class TH_ENTRY {
public:
  TH_ENTRY();
  /// Where the synonym is in the .syn file.
  INT4  GetGlobalStart();
  /// Sets where the synonym is in the .syn file.
  void  SetGlobalStart(INT4 x);
  /// The synonym.
  void  GetString(STRING* TheChild);
  /// Sets the synonym.
  void  SetString(const STRING& NewChild);
  /// Where the line of the term that it is a synonym of begins in the .syn
  /// file.
  INT4  GetParentPtr();
  /// Sets where the line of the term begins that it is a synonym of.
  void  SetParentPtr(INT4 x);
  /// Does nothing.
  ~TH_ENTRY();

private:
  INT4      GlobalStart;
  INT4      ParentPtr;
  STRING    Term;
};

typedef TH_ENTRY* PTH_ENTRY;


/// Owns a heap-allocated, growable table of TH_ENTRY entries. Grows
/// automatically in AddEntry() when full (see BUGFIX #1). Non-copyable,
/// matching TH_PARENT_LIST above: no live call site ever copies one.
class TH_ENTRY_LIST {
public:
  TH_ENTRY_LIST();
  // BUGFIX #3, second class -- see TH_PARENT_LIST above.
  /// Not possible: the list owns its table.
  TH_ENTRY_LIST(const TH_ENTRY_LIST&) = delete;
  /// Not possible: the list owns its table.
  TH_ENTRY_LIST& operator=(const TH_ENTRY_LIST&) = delete;
  void AddEntry(const TH_ENTRY& NewEntry);
  void GetEntry(const INT4 index, TH_ENTRY* TheEntry);
  TH_ENTRY* GetEntry(const INT4 index);
  /// The number of synonyms.
  INT4 GetCount();
  /// Prints the synonyms, to look for mistakes.
  void Dump(PFILE fp);
  /// Writes where the synonyms and their terms are to the .scx file.
  void WriteTable(PFILE fp);
  /// Sorts the synonyms by name, for Search().
  void Sort();
  /// Reads where the synonyms and their terms are from the .scx file. The
  /// synonyms themselves stay empty, until THESAURUS::LoadChildren() reads
  /// them.
  void LoadTable(PFILE fp);
  /// Finds a synonym, a C string as THESAURUS::Key() makes it. The result is a
  /// TH_ENTRY that belongs to the list, or null.
  void *Search(const void* term);
  /// Frees the synonyms.
  ~TH_ENTRY_LIST();

private:
  PTH_ENTRY  table; // The table of all parent terms
  INT4       Count;
  INT4       MaxEntries;
};


extern const CHR* DbExtDbSynonyms;
extern const CHR* DbExtDbSynParents;
extern const CHR* DbExtDbSynChildren;

// Maximum line length for parent+children (need safe buffers for disk I/O!)
#define MAX_SYN_LENGTH 1024

class THESAURUS {
public:
  /// Opens the synonyms of a database for searching. If it has none, there
  /// are none to find. Fold says which letters are the same, as in a search.
  THESAURUS(const STRING& DbPathName, const STRING& DbFileName,
	    const LETTERFOLD Fold = FOLD_STROKES);
  /// Reads a file of synonyms, one line like term=synonym+synonym for each
  /// term, and writes them to the files of a database.
  THESAURUS(const STRING& SourceFileName, const STRING& DbPathName, 
	    const STRING& DbFileName);
  /// Sets the path and name of the files, without a suffix.
  void  SetFileName(const STRING& Fn);
  /// The path and name of the files, without a suffix.
  void  GetFileName(STRING* Fn);
  /// The term and all of its synonyms, or only the word itself if it is not
  /// a term.
  void  GetChildren(const STRING& ParentTerm, STRLIST* Children);
  /// The term that a word is a synonym of, or the word itself.
  void  GetParent(const STRING& ChildTerm, STRING* TheParent);
  /// Whether a search finds the same with both words.
  GDT_BOOLEAN IsSame(const STRING& Word, const STRING& Other) const;
  /// Does nothing.
  ~THESAURUS();

private:
  /// Opens the .syn file, which has the synonyms as text.
  FILE*       OpenSynonymFile(const char *mode);
  /// Opens the .spx file, which says where the terms are.
  FILE*       OpenParentsFile(const char *mode);
  /// Opens the .scx file, which says where the synonyms are.
  FILE*       OpenChildrenFile(const char *mode);
  /// Reads the word that begins at ptr in the .syn file.
  void        GetIndirectString(PFILE fp, const INT4 ptr, STRING* term);
  /// Reads the terms.
  void        LoadParents();
  /// Reads the synonyms.
  void        LoadChildren();
  /// The word as it is compared: in capitals, and without accents if the
  /// database ignores them.
  STRING      Key(const STRING& Word) const;
  /// Puts the Key() of each term and synonym in its place, and sorts them.
  void        SortByKey();
  /// Looks for a term, and gives the place of its line in the .syn file.
  GDT_BOOLEAN MatchParent(const STRING& ParentTerm, INT4 *ptr);
  /// Looks for a synonym, and gives the place of the line of its term in
  /// the .syn file.
  GDT_BOOLEAN MatchChild(const STRING& Term, INT4 *ptr);

  TH_PARENT_LIST Parents;
  TH_ENTRY_LIST  Children;
  STRING         BaseFileName;
  LETTERFOLD     Letters = FOLD_STROKES;
};

typedef THESAURUS* PTHESAURUS;

#endif /* THES_HXX */
