// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*

File:        bibtex.hxx
Version:     $Revision: 1.2 $
Description: class BIBTEX - index BibTEX files
Author:      Erik Scott, Scott Technologies, Inc.
*/


#ifndef BIBTEX_HXX
#define BIBTEX_HXX

#include <map>

#include "zipdoc.hxx"

// Bibliographies for BibTeX and biblatex. Each entry, such as
// "@article{key, title = {...}, year = 1986}", is a record, and each of its
// values is a field. ENTRYTYPE is what comes after the "@", and CITEKEY is the
// name of the entry. The text between entries, @string, @preamble and @comment
// are not records. What is searched is the text that the TeX stands for: "Godel"
// with its accent for "G{\"o}del", and the meaning of an abbreviation.
class BIBTEX : public TEXTDOC {
public:
   /// A document type for BibTeX files.
   BIBTEX(PIDBOBJ DbParent);
   /// Makes a record of each entry.
   void ParseRecords(const RECORD& FileRecord);
   /// Nothing to free.
   ~BIBTEX();

protected:
   /// The value of a field such as TITLE, or else a text of several words.
   std::string FindTitle(const std::vector<VALUE>& Values) const;
   /// The entry as it is in the BibTeX file.
   std::string GetFull(const RESULT& ResultRecord,
		       const std::string& Text) const;

private:
   /// What the names defined with @string stand for. The names are in small
   /// letters.
   typedef std::map<std::string, std::string> ABBREVIATIONS;

   /// Finds the names and values in an entry, and the first thing that is wrong
   /// with it, if anything and if Error is empty.
   static void ReadEntry(const std::string& Text, const ABBREVIATIONS& Known,
			 std::vector<std::pair<std::string, std::string> >* Values,
			 std::string* Error);
   /// Reads the "article{" of "@article{", in small letters, and the bracket.
   /// Tells whether both are there.
   static bool ReadStart(FILEREADER* File, std::string* Type, INT* Bracket);
   /// Whether an entry begins here, after an "@". Does not move.
   static bool IsStart(FILEREADER* File);
   /// Goes past the bracket that ends an entry. If there is none, it stops at
   /// the next entry or at the end of the file. Tells whether there is one.
   /// End is where the text of the entry ends.
   static bool SkipEntry(FILEREADER* File, const INT Bracket,
			 const bool IsComment, GPTYPE* End);
};

typedef BIBTEX* PBIBTEX;

#endif
