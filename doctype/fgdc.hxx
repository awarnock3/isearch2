/*@@@
File:           fgdc.hxx
Description:    FGDC geospatial metadata
@@@*/

#ifndef FGDC_HXX
#define FGDC_HXX

#include "schemadoc.hxx"

/// Geographic metadata after FGDC-STD-001-1998. Each metadata element is a
/// document, and the elements in it are its fields. Unlike with the other types
/// of XML, the fields are whole elements, with the XML in them.
class FGDC : public SCHEMADOC {
public:
  /// Like the constructor of DOCTYPE.
  explicit FGDC(PIDBOBJ DbParent);
  /// Makes the numbers and the area known. Ends the program if the database
  /// has other types for them.
  void AddFieldDefs() override;
  /// Makes a document of each metadata element. A file with an error in its
  /// XML is not indexed.
  void ParseRecords(const RECORD& FileRecord) override;
  /// Finds the elements with a value. Numbers that are none, such as
  /// "unknown", are left out.
  void ParseFields(PRECORD NewRecord) override;
  /// Blanks the tags and comments, so that they are not found as words.
  void ReplaceWithSpace(PCHR Data, INT Length) override;
  /// Finds the letters written as codes, except for those in attributes.
  void FindEscapes(const CHR* Text, INT Length,
                   std::vector<TEXTESCAPE>* Escapes) override;
  /// Reads a number.
  DOUBLE ParseNumeric(const CHR* Buffer) override;
  /// Reads the four edges of a bounding element. 0 if one is missing.
  INT ParseGPoly(const CHR* Buffer, DOUBLE Vertices[]) override;

protected:
  /// The name of the field for an element, or "" for attributes and
  /// formatting such as em.
  std::string MapField(const std::vector<NAME>& Path, bool Attribute,
                       bool FullPath) const override;
  /// The first title.
  std::string GetTitle(const RESULT& ResultRecord) override;

private:
  bool NumericTypesReady = false;
  std::set<std::string> NumericDefined;
  /// The last file that was read. Null if the file cannot be read, with an
  /// Error.
  const struct FGDC_FILE* ReadFile(const std::string& Name,
                                   std::string* Error);
  std::shared_ptr<const struct FGDC_FILE> Last;
};

typedef FGDC* PFGDC;

#endif
