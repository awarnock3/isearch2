// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*

File:        bibtex.hxx
Version:     $Revision: 1.2 $
Description: class BIBTEX - index BibTEX files
Author:      Erik Scott, Scott Technologies, Inc.
*/


#ifndef BIBTEX_HXX
#define BIBTEX_HXX

#include <string>
#include <utility>
#include <vector>

#include "fielddoc.hxx"

// Bibliographies for BibTeX and biblatex. Each entry, such as
// "@article{key, title = {...}, year = 1986}", is a record, and each of its
// values is a field. ENTRYTYPE is what comes after the "@", and CITEKEY is the
// name of the entry. The text between entries, @string, @preamble and @comment
// are not records. The files are searched as they are. The FTS5 engine indexes
// the text that the TeX stands for, so that "Godel" finds "G{\"o}del"; for the
// other engine, that is the words "g", "o" and "del".
class BIBTEX : public FIELDDOC {
public:
   /// A document type for BibTeX files.
   BIBTEX(PIDBOBJ DbParent);
   /// Makes a record of each entry.
   void ParseRecords(const RECORD& FileRecord);
   /// Takes out the names of the fields and of TeX commands, so that they are
   /// not found as words.
   void ReplaceWithSpace(PCHR data, INT length);
   /// Finds the braces and TeX commands in the values.
   void FindEscapes(const CHR* Text, const INT Length,
		    std::vector<TEXTESCAPE>* Escapes);
   /// Nothing to free.
   ~BIBTEX();

protected:
   /// Finds the values of an entry. Their text is what the TeX stands for.
   void FindValues(const STRING& FileName, const std::string& Text,
		   std::vector<VALUE>* Values, std::string* Error);

private:
   /// A field of an entry. Its value can have several pieces, as in
   /// {May } # 4. A piece goes from the first number to just before the second.
   /// Text that is no field has no name.
   struct FIELD {
     std::string Name;
     std::vector<std::pair<size_t, size_t> > Pieces;
     bool        IsTex;
   };

   /// Finds the fields of an entry, and the first thing that is wrong with it,
   /// if anything and if Error is empty.
   static void ReadEntry(const std::string& Text, std::vector<FIELD>* Fields,
			 std::string* Error);
   /// Reads the type of an entry, in small letters, and the bracket after it.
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
