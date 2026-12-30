/*@@@
File:		taxon.hxx
Description:	Class TAXON - Taxonomic Literature of the Smithsonian
@@@*/

#ifndef TAXON_HXX
#define TAXON_HXX

#include "schemadoc.hxx"

// The XML files of "Taxonomic Literature", 2nd edition (TL-2), by Stafleu and
// Cowan, as the Smithsonian Institution Libraries give them out, with the schema
// taxonomic-literature.xsd. A file is a volume. Each author in it is a record,
// and so is each index at its end.
class TAXON : public SCHEMADOC {
public:
  /// A document type for the volumes of TL-2.
  TAXON(PIDBOBJ DbParent);

protected:
  /// The name of the author with what is said there about the person, or which
  /// index it is.
  std::string GetTitle(const RESULT& ResultRecord) override;
};

typedef TAXON* PTAXON;

#endif
