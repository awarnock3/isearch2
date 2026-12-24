/*@@@
File:		docx.hxx
Description:	Class DOCX - documents of Word and other word processors
@@@*/

#ifndef DOCX_HXX
#define DOCX_HXX

#include "zipdoc.hxx"

// Office Open XML text documents (.docx, .docm, .dotx). Each file is a record.
class DOCX : public ZIPDOC {
public:
  /// A document type for .docx files.
  DOCX(PIDBOBJ DbParent);

protected:
  /// Reads the text with its foot and end notes, and the properties of the
  /// document. Deleted text, comments and page headers are left out.
  void Unpack(ZIPFILE* Zip, std::vector<PART>* Parts, std::string* Error);
};

typedef DOCX* PDOCX;

#endif
