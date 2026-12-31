/*@@@
File:		xmlnorm.hxx
Description:	Class XMLNORM - XML files of any kind
@@@*/

#ifndef XMLNORM_HXX
#define XMLNORM_HXX

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "zipdoc.hxx"

struct XML_ParserStruct;

// A document type for XML files of any kind, and the base of those for one kind.
//
// Each file is a document. An element is a field with its name, such as TITLE,
// and one with its path, such as CATALOG.BOOK.TITLE. An attribute is one with a @
// before its name, such as TITLE@LANG.
//
// The files are searched as they are, and nothing is copied. Tags are no words.
// Codes such as "&#233;" are read by the FTS5 engine only, as with BIBTEX.
//
// A file with an error in its XML is not indexed. A message says which line it is
// in, so that it can be corrected.
class XMLNORM : public TEXTDOC {
public:
  /// The name of an element or attribute.
  struct NAME {
    std::string Uri;		// of its namespace, or ""
    std::string Local;		// without a prefix
  };

  /// A document type for the database DbParent.
  XMLNORM(PIDBOBJ DbParent);
  /// Adds the file as a record, from its first tag to its last.
  void ParseRecords(const RECORD& FileRecord) override;
  /// Finds the elements and attributes of a record.
  void ParseFields(PRECORD NewRecord) override;
  /// Takes the tags and codes out of the XML of a record, so that they are not
  /// found as words.
  void ReplaceWithSpace(PCHR Data, INT Length) override;
  /// Finds the tags and codes in the XML of a record.
  void FindEscapes(const CHR* Text, const INT Length,
		   std::vector<TEXTESCAPE>* Escapes) override;

protected:
  /// The namespace of the attributes that say where the schema is.
  static const char* const SchemaInstance;
  /// Where something begins, and where it has ended.
  typedef std::pair<size_t, size_t> RANGE;
  /// The names of fields, and where these are in a record.
  typedef std::map<std::string, std::vector<RANGE> > FIELDS;
  /// The name of a field, and a text in it that is not of its type.
  typedef std::pair<std::string, std::string> WRONGVALUE;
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
  /// Reads XML. A class made from this one gets what is found.
  class PARSER {
  public:
    /// Prepares to read one file. It never opens others.
    PARSER();
    static const size_t MaxDepth = 1000;
    /// Closes the XML parser.
    virtual ~PARSER();
    /// Reads all of a file. If that is not possible, Error says why. It is not if
    /// more than MaxDepth elements are inside one another.
    bool Read(const std::string& Xml, std::string* Error);

  protected:
    /// The names and values of attributes, as they are in the file.
    typedef std::vector<std::pair<NAME, std::string> > ATTRIBUTES;
    /// A start tag.
    virtual void Start(const NAME& Name, const ATTRIBUTES& Attributes) = 0;
    /// An end tag. "<a/>" is a start tag and an end tag.
    virtual void End() = 0;
    /// A part of the text.
    virtual void Add(const char* Value, const size_t Length) = 0;
    /// Where the tag begins that was found last, in the file.
    size_t GetTagStart() const;
    /// Where it has ended.
    size_t GetTagEnd() const;

  private:
    PARSER(const PARSER&);
    PARSER& operator=(const PARSER&);
    /// Gets what the XML parser finds.
    struct EVENTS;

    XML_ParserStruct* Parser;
    size_t Depth;		// how many elements are open
  };

  /// The name of the field for the last element of Path, which begins at the
  /// root, or an empty string if it is to be none. If Attribute is true, the last
  /// name is that of an attribute. FullPath asks for the longer of its two names.
  virtual std::string MapField(const std::vector<NAME>& Path,
                               bool Attribute, bool FullPath) const;
  /// Whether an attribute says nothing about the document. Here, that is none.
  virtual bool LeavesOut(const NAME& Attribute) const;
  /// Reads a value of such a type out of its XML. False if it is none.
  bool ReadValue(const std::string& Type, const std::string& Xml,
		 DOUBLE* Numbers) const override;

  /// What is in the file. FileName is that of the original.
  void FindValues(const STRING& FileName, const std::string& Text,
		  std::vector<VALUE>* Values, std::string* Error) override;
  /// The first TITLE, whatever is in it, or else as with other types.
  std::string FindTitle(const std::vector<VALUE>& Values) const override;
  /// All of the file, also what is before the first tag.
  std::string GetFull(const RESULT& ResultRecord,
		      const std::string& Text) const override;

  /// Reads a file. If that is not possible, or it is in UTF-16 and cannot be
  /// searched as it is, Error says why.
  static bool ReadXml(const std::string& FileName, const bool InPlace,
		      std::string* Xml, std::string* Error);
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
  void Arrange(const std::string& Xml, FIELDS* Fields,
	       std::vector<WRONGVALUE>* Wrong) const;
  /// Gives a record its fields.
  void SetFields(const FIELDS& Fields, PRECORD Record);

private:
  /// Finds the fields of a file.
  class READER;
};

typedef XMLNORM* PXMLNORM;

#endif
