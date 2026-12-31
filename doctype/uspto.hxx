/*@@@
File:		uspto.hxx
Description:	Class USPTO - US patents in the XML of the patent office
@@@*/

#ifndef USPTO_HXX
#define USPTO_HXX

#include <string>
#include <vector>

#include "xmlnorm.hxx"

// The files that the US Patent and Trademark Office gives out each week, such as
// ipg260428.xml, as they are after unpacking. There are thousands of XML
// documents in such a file, one after the other. Each patent or published
// application is a record. The office has used two kinds of XML:
//
// from 2005 on, <us-patent-grant> and <us-patent-application>, and
// from 2002 to 2004, <PATDOC>.
//
// Older patents are in the Green Book format, which the document type USPAT reads.
//
// The fields have the names that the office itself used for searches, such as
// TTL, IN and ISD, and those of USPAT for the abstract and the claims. ISD and APD
// are dates.
//
// The files are searched as they are, and nothing is copied. With the FTS5
// engine, "H<sub>2</sub>O" is one word, and so is the "C08J" of a class, which is
// in three elements. Patent 07640626 is then found as 7640626.
class USPTO : public XMLNORM {
public:
  /// A document type for the database DbParent.
  USPTO(PIDBOBJ DbParent);
  /// Adds the patents of a file as records.
  void ParseRecords(const RECORD& FileRecord) override;
  /// Finds the fields of a patent.
  void ParseFields(PRECORD NewRecord) override;
  /// Finds the tags and codes in the XML of a patent, and which of them do not
  /// divide a word.
  void FindEscapes(const CHR* Text, const INT Length,
		   std::vector<TEXTESCAPE>* Escapes) override;
  /// F is the patent as a page to read, B its number and title, S its fields
  /// with their names, and any other element set the fields with that name.
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
	       PSTRING StringBuffer) override;
  /// The same, in HTML if RecordSyntax is HTML.
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
	       const STRING& RecordSyntax, PSTRING StringBuffer) override;

protected:
  /// No attribute is searched. They have numbers of paragraphs and names of
  /// pictures.
  bool LeavesOut(const NAME& Attribute) const override;
  /// ISD and APD are dates. Numbers, classes, states and countries are codes.
  std::string GetFieldType(const std::string& Field) const override;
  /// The fields of a patent.
  void FindValues(const STRING& FileName, const std::string& Text,
		  std::vector<VALUE>* Values, std::string* Error) override;
  /// The number and the title, such as "(6,836,961) Ceramic packaging".
  std::string FindTitle(const std::vector<VALUE>& Values) const override;

private:
  /// Finds where the fields are.
  class READER;
  /// Reads all of a patent, to show it.
  class TREE;
  /// Writes a patent as a page in HTML or as plain text.
  class PAGE;

  /// The number of a patent as people write it, such as 6,836,961, D452,720, or
  /// 2026/0123456 for an application.
  static std::string Number(const std::string& Digits);
  /// The tags and codes in Xml, and what they stand for.
  std::vector<TEXTESCAPE> FindCodes(const std::string& Xml) const;
  /// The text of a piece of the XML, on one line.
  std::string Plain(const std::string& Xml) const;
  /// Looks at one of the documents in a file. If it is a patent, its element goes
  /// from *Start to *End, and the result is true. Error says what is wrong
  /// with it.
  static bool FindPatent(const std::string& Xml, size_t* Start, size_t* End,
			 std::string* Error);
};

typedef USPTO* PUSPTO;

#endif
