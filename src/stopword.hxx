/*@@@
File:		stopword.hxx
Version:	1.00
Description:	Class STOPWORD - Stop word list
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

#ifndef STOPWORD_HXX
#define STOPWORD_HXX

// ISEARCH2-CLEANUP: processed 2026-08-08
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include "defs.hxx"
#include "string.hxx"
#include "strlist.hxx"

const INT MaxStopWordLength = 16;	// Should be moved to defs.hxx, ultimately should be configurable.
					// Note that actual maximum word length is MaxStopWordLength - 1.

// A stop word list backed by a flat fixed-record (MaxStopWordLength
// bytes each) memory block, loaded from and flushed back to a single
// file. Unrelated to IDBOBJ::IsStopWord() (a different, pure-virtual
// per-doctype mechanism) despite the similar name -- this class has no
// callers anywhere in the current tree. See stopword.cxx for details.
//@ManMemo: Stop word list class.
class STOPWORD {
public:
	/// Reads the list from a file, if there is one. The destructor
	/// writes changes to the same file.
	STOPWORD(const STRING& FileName);
	/// Adds words to the list. Returns how many were not in it yet.
	INT AddWords(const STRLIST& WordList);
	/// Adds the words in a text file, one on each line.
	INT ImportFromTextFile(const STRING& FileName);
	/// Whether a word is in the list.
	GDT_BOOLEAN IsStopWord(const CHR* WordPtr);
	/// Sorts the list if necessary. The other functions call it.
	void EnsureSortedList();
	/// Writes the list to its file if it has changed.
	~STOPWORD();
private:
	/// Makes room for this many words.
	void Resize(const INT NewTotalEntries);
	//@ManMemo: Pointer to the stop word list memory block.
	CHR* BlockPtr;
	//@ManMemo: Number of elements of size MaxStopWordLength in the memory block.
	INT TotalEntries;
	//@ManMemo: GDT_TRUE if this object has changed since creation.
	GDT_BOOLEAN Changed;
	//@ManMemo: GDT_TRUE if the stop word list is currently sorted.
	GDT_BOOLEAN Sorted;
	//@ManMemo: File name of the file to be mapped to this object, changes are flushed to this file.
	STRING SwFileName;
};

#endif

