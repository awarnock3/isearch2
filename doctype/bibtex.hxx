// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*

File:        bibtex.hxx
Version:     $Revision: 1.2 $
Description: class BIBTEX - index BibTEX files
Author:      Erik Scott, Scott Technologies, Inc.
*/


#ifndef BIBTEX_HXX
#define BIBTEX_HXX

#include "fielddoc.hxx"

// Bibliographies for BibTeX and biblatex. Each entry, such as
// "@article{key, title = {...}, year = 1986}", is a record, and each of its
// values is a field. ENTRYTYPE is what comes after the "@", and CITEKEY is the
// name of the entry. The text between entries, @string, @preamble and @comment
// are not records.
class BIBTEX : public FIELDDOC {
public:
   /// A document type for BibTeX files.
   BIBTEX(PIDBOBJ DbParent);
   /// Makes a record of each entry.
   void ParseRecords(const RECORD& FileRecord);
   /// Nothing to free.
   ~BIBTEX();

protected:
   void FindValues(const STRING& FileName, const std::string& Text,
		   std::vector<VALUE>* Values, std::string* Error);

private:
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
