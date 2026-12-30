/*@@@
File:		taxon.cxx
Description:	Class TAXON - Taxonomic Literature of the Smithsonian
@@@*/

#include "isearch.hxx"
#include "taxon.hxx"

// Made with doctype/xsd2table.py from taxonomic-literature.xsd (TL-2 data v1.2).
static const SCHEMADOC::SCHEMA Schema = {
  // GROUP
  "Author Authors Entries Index Indexes Page Pages Sections TL2 Title Titles "
  "Volume",
  // TEXT
  "Entry Full_Title Name Notes Number Section Short_Title",
  // INLINE
  "em sm",
  // VALUE
  "",
  // EMPTY
  "Table br",
  // Attributes
  "Index@Type Page@Number Volume@Number Volume@supplemental_volume",
  // NUMBER
  "",
  // DATE
  ""
};


TAXON::TAXON(PIDBOBJ DbParent)
  : SCHEMADOC(DbParent, "TAXON", Schema, { "Author", "Index" }, COPIED) {
}


std::string
TAXON::GetTitle(const RESULT& ResultRecord) {
  std::vector<std::string> Name = GetValues(ResultRecord, "NAME");
  if (!Name.empty()) return Name.front();
  // Such as "Index_To_Names" and "Index To Names".
  const std::vector<std::string> Type = GetValues(ResultRecord, "INDEX@TYPE");
  if (Type.empty()) return SCHEMADOC::GetTitle(ResultRecord);
  const bool More = !GetValues(ResultRecord, "VOLUME@SUPPLEMENTAL_VOLUME").empty()
    && GetValues(ResultRecord, "VOLUME@SUPPLEMENTAL_VOLUME").front() == "yes";
  Name = GetValues(ResultRecord, "VOLUME@NUMBER");
  return Type.back() + (More ? ", supplement " : ", volume ") +
    (Name.empty() ? "?" : Name.front());
}
