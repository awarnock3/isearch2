/*@@@
File:		taxon.cxx
Description:	Class TAXON - Taxonomic Literature of the Smithsonian
@@@*/

#include "isearch.hxx"
#include "taxon.hxx"

// Made with doctype/xsd2table.py from taxonomic-literature.xsd (TL-2 data v1.2).
static const SCHEMADOC::SCHEMA Schema = {
  {
    { "Author", SCHEMADOC::GROUP },
    { "Authors", SCHEMADOC::GROUP },
    { "Entries", SCHEMADOC::GROUP },
    { "Entry", SCHEMADOC::TEXT },
    { "Full_Title", SCHEMADOC::TEXT },
    { "Index", SCHEMADOC::GROUP },
    { "Indexes", SCHEMADOC::GROUP },
    { "Name", SCHEMADOC::TEXT },
    { "Notes", SCHEMADOC::TEXT },
    { "Number", SCHEMADOC::TEXT },
    { "Page", SCHEMADOC::GROUP },
    { "Pages", SCHEMADOC::GROUP },
    { "Section", SCHEMADOC::TEXT },
    { "Sections", SCHEMADOC::GROUP },
    { "Short_Title", SCHEMADOC::TEXT },
    { "TL2", SCHEMADOC::GROUP },
    { "Table", SCHEMADOC::EMPTY },
    { "Title", SCHEMADOC::GROUP },
    { "Titles", SCHEMADOC::GROUP },
    { "Volume", SCHEMADOC::GROUP },
    { "br", SCHEMADOC::EMPTY },
    { "em", SCHEMADOC::INLINE },
    { "sm", SCHEMADOC::INLINE },
  },
  {
    { "Index", "Type" },
    { "Page", "Number" },
    { "Volume", "Number" },
    { "Volume", "supplemental_volume" },
  }
};


TAXON::TAXON(PIDBOBJ DbParent)
  : SCHEMADOC(DbParent, "TAXON", Schema, { "Author", "Index" }) {
}


std::string
TAXON::GetTitle(const RESULT& ResultRecord) {
  const std::string Name = GetField(ResultRecord, "NAME");
  if (!Name.empty()) return Name;
  // Such as "Index_To_Names|Index To Names".
  std::string Type = GetField(ResultRecord, "INDEX@TYPE");
  Type.erase(0, Type.find('|') + 1);
  if (Type.empty()) return SCHEMADOC::GetTitle(ResultRecord);
  const bool More =
    GetField(ResultRecord, "VOLUME@SUPPLEMENTAL_VOLUME") == "yes";
  return Type + (More ? ", supplement " : ", volume ") +
    GetField(ResultRecord, "VOLUME@NUMBER");
}
