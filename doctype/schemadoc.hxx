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
// As with XMLNORM, what is searched is a text next to the database, in the
// folder <database>.unpacked. It has the text of each record once, and then the
// few pieces that are needed again: those of elements that begin or end inside a
// word, or that are in an element of the same name; the two halves of words that
// were divided at the end of a line; and the attributes.
class SCHEMADOC : public XMLNORM {
public:
  /// What an element is for the text.
  enum KIND {
    GROUP,			// has only other elements in it
    TEXT,			// a piece of text of its own
    INLINE,			// is in the middle of a text, such as <em>
    EMPTY			// has nothing in it, and ends a line, such as <br/>
  };
  /// An element of the schema.
  struct ELEMENT {
    const char* Name;
    KIND        Kind;
  };
  /// An attribute of the schema.
  struct ATTRIBUTE {
    const char* Element;
    const char* Name;
  };
  /// The table made from a schema.
  struct SCHEMA {
    std::vector<ELEMENT>   Elements;
    std::vector<ATTRIBUTE> Attributes;
  };

  /// A document type for the database DbParent, called Name. Schema has to stay
  /// where it is. Each element of Records becomes a document.
  SCHEMADOC(PIDBOBJ DbParent, const char* Name, const SCHEMA& Schema,
	    const std::set<std::string>& Records);
  /// Writes the text of the records of a file, and adds them.
  void ParseRecords(const RECORD& FileRecord) override;
  /// Finds the elements and attributes of a record.
  void ParseFields(PRECORD NewRecord) override;
  /// F is the XML of the record as it is in the file, B its title, S the
  /// attributes and texts with their names, and any other element set the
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
  /// What a field of a record has in it, on one line.
  std::string GetField(const RESULT& ResultRecord, const char* Name) const;

private:
  /// Where a field is in the text of a record.
  struct PLACE {
    std::string Field;
    size_t      Start, End;
    KIND        Kind;
    bool        Attribute;
    bool        Again;		// needs a copy of its text
  };
  /// A record, in the text and in the original file.
  struct ENTRY {
    GPTYPE Start, End;
    size_t XmlStart, XmlEnd;
    std::vector<PLACE> Places;
  };
  /// What was found in a file.
  struct CONTENTS {
    std::string FileName;
    std::string Text;
    std::vector<ENTRY> Entries;
    std::set<std::string> Unknown;	// names that are not in the schema
    std::vector<std::string> Repairs;	// what was wrong with the tags
    bool Outside = false;	// there is text that is in no record
  };
  /// Makes CONTENTS from what the XML parser finds.
  class READER;

  /// Reads a file of XML. If that is not possible, Error says why.
  bool ReadFile(const std::string& FileName, CONTENTS* Contents,
		std::string* Error) const;
  /// Finds a record in its original file, or returns null.
  const ENTRY* FindEntry(const STRING& PathName, const STRING& FileName,
			 const GPTYPE Start, const GPTYPE End);

  std::string TypeName;
  std::map<std::string, KIND> Kinds;
  std::set<std::pair<std::string, std::string> > Attributes;
  std::set<std::string> Records;
  std::set<std::string> Reported;	// of CONTENTS::Unknown
  std::shared_ptr<CONTENTS> Last;	// the last file that was read
};

#endif
