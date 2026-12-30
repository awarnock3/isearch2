/*@@@
File:		iso19115.hxx
Description:	Class ISO19115 - metadata about geographic data
@@@*/

#ifndef ISO19115_HXX
#define ISO19115_HXX

#include "schemadoc.hxx"

// Metadata after the standards ISO 19115 and 19115-2, in the XML of ISO 19139
// and 19139-2. That is what most files called "ISO 19115" or "ISO 19139" are:
// 19115 says what is in them, and 19139 how it is written. The root of a
// document is MD_Metadata or MI_Metadata.
//
// The XML goes back and forth between a property, such as <citation>, and the
// type of what is in it, such as <CI_Citation>, down to a value. Both are fields,
// except the type of a value, such as <CharacterString>. A property with a
// value also has a field with the property around it: citation.title is the title
// of the data, and thesaurusName.title that of a list of keywords.
//
// TimePeriod is the time from its beginPosition to its endPosition, and
// EX_GeographicBoundingBox is an area on the map.
class ISO19115 : public SCHEMADOC {
public:
  /// A document type for these files.
  ISO19115(PIDBOBJ DbParent);

protected:
  /// The title of the data.
  std::string GetTitle(const RESULT& ResultRecord) override;
  /// The property with the one around it, such as CITATION.TITLE.
  std::string QualifiedField(const std::vector<NAME>& Path) const override;
  /// Also leaves out in which list a code is explained. That is the same for
  /// each code of a kind.
  bool LeavesOut(const NAME& Attribute) const override;
  /// Also knows times and areas.
  std::string GetFieldType(const std::string& Field) const override;
  /// Also reads times and areas.
  bool ReadValue(const std::string& Type, const std::string& Xml,
		 DOUBLE* Numbers) const override;
};

typedef ISO19115* PISO19115;

#endif
