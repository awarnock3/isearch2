/*@@@
File:		epub.hxx
Description:	Class EPUB - electronic books
@@@*/

#ifndef EPUB_HXX
#define EPUB_HXX

#include <map>

#include "zipdoc.hxx"

// Books in EPUB 2 or 3. Each chapter is a record, with the title and the
// author of the book. With "-o records=book" the whole book is one.
class EPUB : public ZIPDOC {
public:
  /// A document type for .epub files.
  EPUB(PIDBOBJ DbParent);

protected:
  /// Finds the chapters of a book, in the order in which they are read.
  void Unpack(ZIPFILE* Zip, std::vector<PART>* Parts, std::string* Error);

private:
  /// An entry of the table of contents of the book: a place in one of its
  /// pages, or the start if Fragment is empty, and what it is called.
  struct ENTRY {
    std::string Fragment, Label;
  };
  /// The entries for each page, by its name in the ZIP file.
  typedef std::map<std::string, std::vector<ENTRY> > CONTENTS;

  /// Reads the table of contents in the page Name, for EPUB 3, or in a file of
  /// its own, for EPUB 2.
  static void ReadContents(const std::string& Name, const std::string& Data,
			   CONTENTS* Contents);
  /// Splits a page into its chapters. Label is the chapter that goes on from
  /// the page before, and then the last one in this page.
  static void ReadPage(const std::string& Data,
		       const std::vector<ENTRY>& Entries, std::string* Label,
		       std::vector<PART>* Chapters);
};

typedef EPUB* PEPUB;

#endif
