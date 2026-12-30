/*@@@
File:		fielddoc.hxx
Description:	Class FIELDDOC - what document types for data have in common
@@@*/

#ifndef FIELDDOC_HXX
#define FIELDDOC_HXX

#include <set>
#include <stdio.h>
#include <string>
#include <vector>

#include "defs.hxx"
#include "doctype.hxx"

/// Reads a file byte by byte, and knows where it is, in files of any size.
class FILEREADER {
public:
  /// Opens a file, and goes past the mark that some programs put at the start
  /// of UTF-8.
  FILEREADER(const STRING& FileName);
  /// Closes the file.
  ~FILEREADER();
  /// Whether the file can be read. If not, this prints why.
  GDT_BOOLEAN IsOpen() const { return Fp ? GDT_TRUE : GDT_FALSE; }
  /// The next byte, or EOF. It stays the next one.
  INT         Peek();
  /// The next byte, or EOF, and goes past it.
  INT         Get();
  /// Where the next byte is, from 0.
  GPTYPE      GetPosition() const { return Start + Next; }
  /// Goes to another place in the file.
  void        SetPosition(const GPTYPE Position);

private:
  FILEREADER(const FILEREADER&);
  FILEREADER& operator=(const FILEREADER&);

  PFILE  Fp;
  GPTYPE Start;			// of Buffer, in the file
  size_t Next, Length;		// in Buffer
  std::vector<CHR> Buffer;
};


// The base of the document types whose records are made of named values: CSV,
// JSON and JSONL. A type of its own only has to split a file into records, and
// a record into values.
class FIELDDOC : public DOCTYPE {
public:
  /// A document type for the database DbParent.
  FIELDDOC(PIDBOBJ DbParent);
  /// Makes a field of each value of the record.
  void ParseFields(PRECORD NewRecord);
  /// F is the record as it is in the file, B its title, S its values with
  /// their names, and any other element set the values with that name.
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
	       PSTRING StringBuffer);
  /// The same, with "<", ">" and "&" written as HTML wants them if
  /// RecordSyntax is HTML.
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
	       const STRING& RecordSyntax, PSTRING StringBuffer);

protected:
  /// A value of a record.
  struct VALUE {
    std::string Name;
    size_t      Start, Length;	// where it is in the record
    std::string Text;		// without what the file format adds to it
    bool        IsGroup;	// the values in it follow by themselves
  };

  /// Finds the values of a record, whose text is Text, and what is wrong with
  /// it, if anything.
  virtual void FindValues(const STRING& FileName, const std::string& Text,
			  std::vector<VALUE>* Values, std::string* Error) = 0;

  /// What to show as the title of a record without one: its first text with
  /// more than one word, or else its first text.
  virtual std::string Untitled(const std::vector<VALUE>& Values) const;
  /// The title of a record: the value of a field such as TITLE or NAME, or
  /// else what Untitled() gives.
  virtual std::string FindTitle(const std::vector<VALUE>& Values) const;
  /// What the element set F shows of a record whose text is Text: that text.
  virtual std::string GetFull(const RESULT& ResultRecord,
			      const std::string& Text) const;
  /// Text on one line, and no longer than Length bytes and "...".
  static std::string Shortened(std::string Text, const size_t Length);

  /// Text for a page in HTML, if Html is true, and otherwise as it is.
  static std::string Shown(const std::string& Text, const bool Html);

  /// Puts a field into the table of the database, unless it is there. False if
  /// there are too many fields. Type is NUM, DATE and so on, or "" for one that
  /// is searched for words.
  bool DefineField(const std::string& FieldName, const std::string& Type = "");
  /// Text as the name of a field: in capitals, with "_" for each character that
  /// cannot be in the name of a field in a query.
  static std::string FieldName(const std::string& Text);
  /// Adds the bytes from Start to End, not counting End, of the file as a
  /// record.
  void AddRecord(const RECORD& FileRecord, const GPTYPE Start,
		 const GPTYPE End);
  /// The value of an option such as "delimiter=tab", or an empty string.
  std::string GetOption(const CHR* Name) const;
  /// Whether the file is in UTF-16. If so, it says that it cannot be read.
  static GDT_BOOLEAN IsUtf16(const STRING& FileName);

private:
  std::set<std::string> Known;	// names that are in the field table
  GDT_BOOLEAN TooMany;		// names; said so already
  STRING      ErrorFile;	// the last one with an error
};

#endif
