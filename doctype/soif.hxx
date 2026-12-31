// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// $Id: soif.hxx,v 1.2 2000/02/24 20:51:21 cnidr Exp $
/*
File:        soif.hxx
Version:     1
$Revision: 1.2 $
Description: Class SOIF - Harvest SOIF records
             (derived from bibtex.cxx by Erik Scott)
Author:      Peter Valkenburg
*/


#ifndef SOIF_HXX
#define SOIF_HXX

#ifndef DOCTYPE_HXX
#include "defs.hxx"
#include "doctype.hxx"
#endif

/// The document type for SOIF (Summary Object Interchange Format), the records of
/// Harvest. Each object of a file is a document. It begins with a line such as
/// `@FILE { http://x.org/`, whose address is the field `url`, and ends with `}`.
/// Between them are attributes such as `title{5}:`, a tab and 5 bytes of text; each
/// is a field.
class SOIF : public DOCTYPE {
public:
   /// A document type for the SOIF records of Harvest.
   SOIF(PIDBOBJ DbParent);
   /// Makes a document of each object. If there is only one, or none, the whole file
   /// is one document.
   void ParseRecords(const RECORD& FileRecord);
   /// Makes a field of each attribute.
   void ParseFields(PRECORD NewRecord);
   /// F is the whole record and B its title.
   void Present(const RESULT& ResultRecord, const STRING& ElementSet,
                PSTRING StringBuffer);
   /// Nothing to free.
   ~SOIF();
};

typedef SOIF* PSOIF;

#endif
