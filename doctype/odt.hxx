/*@@@
File:		odt.hxx
Description:	Class ODT - documents of LibreOffice and other OpenDocument files
@@@*/

#ifndef ODT_HXX
#define ODT_HXX

#include "zipdoc.hxx"

// OpenDocument files: texts (.odt), and also tables (.ods) and slides (.odp).
// Each file is a record.
class ODT : public ZIPDOC {
public:
  /// A document type for OpenDocument files.
  ODT(PIDBOBJ DbParent);

protected:
  /// Reads the text with its foot and end notes, and the properties of the
  /// document. Deleted text, comments and page headers are left out.
  void Unpack(ZIPFILE* Zip, std::vector<PART>* Parts, std::string* Error);
};

typedef ODT* PODT;

#endif
