/*@@@
File:		zipdoc.hxx
Description:	Class ZIPDOC - what document types in ZIP files have in common
@@@*/

#ifndef ZIPDOC_HXX
#define ZIPDOC_HXX

#include <string>
#include <utility>
#include <vector>

#include "defs.hxx"
#include "fielddoc.hxx"
#include "xmltext.hxx"
#include "zipfile.hxx"

/// Makes plain text from the pieces of a formatted document: paragraphs with an
/// empty line between them, headings with "#" before them as in Markdown, and
/// the cells of a table on one line.
class TEXTWRITER {
public:
  /// Begins with no text.
  TEXTWRITER();
  /// Adds a piece of text. Blanks and ends of lines in it become one blank,
  /// unless AsItIs is true.
  void Add(const std::string& Piece, const bool AsItIs = false);
  /// Ends the line, or the paragraph if Lines is 2.
  void Break(const INT Lines);
  /// What follows is a heading, of level 1 to 6, until EndHeading().
  void Heading(const INT Level);
  /// Ends the heading.
  void EndHeading();
  /// A row of a table begins.
  void Row();
  /// A cell of a table begins.
  void Cell();
  /// Where the paragraph began that is being written, or where the next one
  /// will.
  size_t GetParagraph() const;
  /// The text until now.
  const std::string& GetText() const { return Text; }

private:
  /// Adds one character, with the blanks or the line ends due before it.
  void Put(const char* Letter, const size_t Length);

  std::string Text;
  size_t Paragraph;		// where the last one began
  INT    Lines;			// to end before the next letter
  INT    Level;			// of the heading, or 0
  INT    Cells;			// in this row until now
  INT    Indent;		// blanks before the first letter of a line
  bool   Blank, NewCell;	// due before the next letter
};


// The base of the document types that do not search their files as they are, but
// a text made from them. It is in a file next to the database, in the folder
// <database>.unpacked. Each record there has lines such as "Title: Moby Dick",
// an empty line, and then its text.
class TEXTDOC : public FIELDDOC {
public:
  /// A document type for the database DbParent.
  TEXTDOC(PIDBOBJ DbParent);
  /// Takes out the names of the lines at the start, so that they are not found
  /// as words.
  void ReplaceWithSpace(PCHR data, INT length);

protected:
  /// A record: the names and values of the lines at its start, and its text.
  struct PART {
    std::vector<std::pair<std::string, std::string> > Head;
    std::string Text;
  };

  /// Makes the file for the text of a document. TextRecord is then a record in
  /// it. Returns null, and says why, if that is not possible.
  PFILE CreateText(const RECORD& FileRecord, RECORD* TextRecord) const;
  /// A record as it is in that file.
  static std::string Written(const PART& Part);

  /// The fields are the lines at the start, HEADING for each heading, and TEXT
  /// for all of the text.
  void FindValues(const STRING& FileName, const std::string& Text,
		  std::vector<VALUE>* Values, std::string* Error);

  /// Adds a line to the start of a record, unless Value is empty.
  static void AddLine(PART* Part, const std::string& Name,
		      const std::string& Value);
};


// The base of the document types whose files are ZIP files with XML in them. A
// type of its own only has to find the text.
class ZIPDOC : public TEXTDOC {
public:
  /// A document type for the database DbParent.
  ZIPDOC(PIDBOBJ DbParent);
  /// Unpacks the text of a file and adds its records.
  void ParseRecords(const RECORD& FileRecord);

protected:
  /// Finds the records of a file, and what is wrong with it, if anything.
  virtual void Unpack(ZIPFILE* Zip, std::vector<PART>* Parts,
		      std::string* Error) = 0;

  /// The title and that of the chapter, or else the first heading or line.
  std::string FindTitle(const std::vector<VALUE>& Values) const;

  /// The text of the element at which Xml is, and goes past its end.
  static std::string ReadElement(XMLTEXT* Xml);
  /// A date and time without the time.
  static std::string OnlyDate(const std::string& Value);
  /// The name in the ZIP file of what Link means in the file From. What is
  /// after a "#" goes to Fragment, unless that is null.
  static std::string Resolve(const std::string& From, const std::string& Link,
			     std::string* Fragment);
};

#endif
