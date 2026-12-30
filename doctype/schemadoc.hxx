/*@@@
File:		schemadoc.hxx
Description:	Class SCHEMADOC - what document types for one schema of XML have
		in common
@@@*/

#ifndef SCHEMADOC_HXX
#define SCHEMADOC_HXX

#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "xmlnorm.hxx"

// The base of the document types for XML files that follow a schema. The names
// of the elements and attributes are in a table in the program, made once from
// the schema with doctype/xsd2table.py; the schema itself is not read when
// files are indexed. A type of its own only has to have that table.
//
// Each element is a field with its name, such as FULL_TITLE. Each attribute is
// a field with a @ before its name, such as @NUMBER, and one with that of its
// element as well, such as VOLUME@NUMBER.
//
// A file with an error in its XML is not indexed. A message says which line it is
// in, so that it can be corrected.
//
// A type can index its files in one of two ways:
//
// IN_PLACE: the files are searched as they are. Tags are no words, and codes such
// as "&#233;" are read by the FTS5 engine only, as with BIBTEX.
//
// COPIED: as with XMLNORM, what is searched is a text next to the database, in
// the folder <database>.unpacked. That is for files with tags inside of words or
// words that are divided at the end of a line. The copy has the text of each
// record once, and then the few pieces that are needed again: those of elements
// that begin or end inside a word, or that are in an element of the same name;
// the two halves of divided words; and the attributes.
class SCHEMADOC : public XMLNORM {
public:
  /// What an element is for the text.
  enum KIND {
    GROUP,			// has only other elements in it
    TEXT,			// a piece of text of its own
    INLINE,			// is in the middle of a text, such as <em>
    VALUE,			// is only the value of the element around it, as
				// in <title><CharacterString>, and no field
    EMPTY			// has nothing in it, and ends a line, such as <br/>
  };
  /// Where the text is that is searched.
  enum STORAGE { IN_PLACE, COPIED };
  /// The table made from a schema: the names of the elements of each kind, and
  /// the attributes, such as Volume@Number. *@id is one that many elements have.
  /// There are blanks between the names.
  struct SCHEMA {
    const char* Groups;
    const char* Texts;
    const char* Inlines;
    const char* Values;
    const char* Empties;
    const char* Attributes;
    const char* Numbers;	// elements whose value is a number
    const char* Dates;		// and those with a date
  };

  /// A document type for the database DbParent, called Name. Each element of Records becomes a document.
  SCHEMADOC(PIDBOBJ DbParent, const char* Name, const SCHEMA& Schema,
	    const std::set<std::string>& Records,
	    const STORAGE Storage = IN_PLACE);
  /// Adds the records of a file, and writes their text if it is to be copied.
  void ParseRecords(const RECORD& FileRecord) override;
  /// Finds the elements and attributes of a record.
  void ParseFields(PRECORD NewRecord) override;
  /// Takes the tags and codes out of the XML of a record, so that they are not
  /// found as words.
  void ReplaceWithSpace(PCHR Data, INT Length) override;
  /// Finds the tags and codes in the XML of a record.
  void FindEscapes(const CHR* Text, const INT Length,
		   std::vector<TEXTESCAPE>* Escapes) override;
  /// Reads the XML of a number.
  DOUBLE ParseNumeric(const CHR* Buffer) override;
  /// Reads the XML of a date.
  void ParseDate(const CHR* Buffer, DOUBLE* fStart, DOUBLE* fEnd) override;
  /// Reads the XML of a time from one date to another.
  void ParseDateRange(const CHR* Buffer, DOUBLE* fStart, DOUBLE* fEnd) override;
  /// Reads the XML of an area. Returns 2, the number of its corners, or 0.
  INT ParseGPoly(const CHR* Buffer, DOUBLE Vertices[]) override;
  /// F is the XML of the record as it is in the file, B its title, S the texts
  /// and attributes with their names, and any other element set the
  /// fields with that name.
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
	       PSTRING StringBuffer) override;
  /// The same, with "<", ">" and "&" written as HTML wants them if
  /// RecordSyntax is HTML.
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
	       const STRING& RecordSyntax, PSTRING StringBuffer) override;

protected:
  /// The name of the field for the last element or attribute of Path, or an
  /// empty string if it is none of the schema. With FullPath, that of an
  /// attribute has the name of its element too.
  std::string MapField(const std::vector<NAME>& Path, bool Attribute,
		       bool FullPath) const override;
  /// The title of a record: here, the first text in it.
  virtual std::string GetTitle(const RESULT& ResultRecord);
  /// Another name for an element with a text or value, which says more about
  /// where it is. Here, there is none.
  virtual std::string QualifiedField(const std::vector<NAME>& Path) const;
  /// Whether an attribute says nothing about the document. Here, that is where
  /// the schema is.
  virtual bool LeavesOut(const NAME& Attribute) const;
  /// What a field is searched for: NUM, DATE and so on, or "" for words. A name
  /// such as DATE.DATE is of the type of its last part.
  virtual std::string GetFieldType(const std::string& Field) const;
  /// Reads a value of such a type out of its XML. False if it is none.
  virtual bool ReadValue(const std::string& Type, const std::string& Xml,
			 DOUBLE* Numbers) const;
  /// Finds the first element with this name, whatever its prefix is, and its
  /// text. Its start tag goes to Tag, unless that is null.
  bool FindElement(const std::string& Xml, const std::string& Name,
		   std::string* Text, std::string* Tag) const;
  /// What a field of a record has in it, each on one line.
  std::vector<std::string> GetValues(const RESULT& ResultRecord,
				     const char* Name) const;

private:
  /// Where a field is in the text of a record.
  struct PLACE {
    std::string Field;
    size_t      Start, End;
    KIND        Kind;		// S shows it if this is TEXT
    INT         Order;		// in S: 0 for attributes of the record and of
				// what it is in, 1 for texts, 2 for the others
    bool        Again;		// needs a copy of its text
  };
  /// Where something begins, and where it has ended.
  typedef std::pair<size_t, size_t> RANGE;
  /// A piece of the XML of a record as it is in the file.
  struct PART {
    enum { MARKUP, TEXT, CODE } Kind;	// CODE is one such as "&amp;"
    RANGE Range;
    bool  InAttribute;
  };
  /// An attribute as it is in the file.
  struct SETTING {
    std::string Name;		// with its prefix
    RANGE       Value;
  };
  /// A record, in the text and in the original file.
  struct ENTRY {
    GPTYPE Start, End;
    size_t XmlStart, XmlEnd;
    std::vector<PLACE> Places;
    // The fields in the file, from XmlStart. Only if it is searched in place.
    std::map<std::string, std::vector<RANGE> > InFile;
  };
  /// What was found in a file.
  struct CONTENTS {
    std::string FileName;
    std::string Text;
    std::vector<ENTRY> Entries;
    std::set<std::string> Unknown;	// names that are not in the schema
    std::vector<std::string> Wrong;	// numbers and dates that are none
    bool Outside = false;	// there is text that is in no record
  };
  /// Makes CONTENTS from what the XML parser finds.
  class READER;

  /// Reads a file of XML. If that is not possible, Error says why.
  bool ReadFile(const std::string& FileName, CONTENTS* Contents,
		std::string* Error) const;
  /// Goes past the start tag that begins at At, and finds its attributes, but
  /// not those that only explain a prefix.
  static size_t ReadTag(const std::string& Xml, size_t At,
			std::vector<SETTING>* Found);
  /// Splits the XML of a record into tags, texts and codes.
  std::vector<PART> Split(const std::string& Xml) const;
  /// The text that a piece of the XML stands for, on one line.
  std::string Decoded(const std::string& Xml) const;
  /// Puts the places of each field of a record in order, without the tags at
  /// their ends and the attributes in them. Wrong gets the values that are not
  /// of the type of their field.
  void Arrange(const std::string& Xml, ENTRY* Entry,
	       std::vector<std::string>* Wrong) const;
  /// Finds a record in its original file, or returns null.
  const ENTRY* FindEntry(const STRING& PathName, const STRING& FileName,
			 const GPTYPE Start, const GPTYPE End);
  /// The same, for a record that was found. Text is what is searched, or, if
  /// that is the file itself, what the XML stands for.
  const ENTRY* FindEntry(const RESULT& ResultRecord, std::string* Text);

  std::string TypeName;
  STORAGE Storage;
  std::map<std::string, KIND> Kinds;
  std::map<std::string, std::string> Types;	// of fields without words
  std::set<std::pair<std::string, std::string> > Attributes;
  std::set<std::string> Records;
  std::set<std::string> Reported;	// of CONTENTS::Unknown
  std::shared_ptr<CONTENTS> Last;	// the last file that was read
};

#endif
