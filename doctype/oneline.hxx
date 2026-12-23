// ISEARCH2-CLEANUP: processed 2026-08-08
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*

File:        oneline.hxx
Version:     1
Description: class ONELINE - documents one per line
Author:      Erik Scott, Scott Technologies, Inc.
*/


#ifndef ONELINE_HXX
#define ONELINE_HXX

#ifndef DOCTYPE_HXX
#include "defs.hxx"
#include "doctype.hxx"
#endif

// A DOCTYPE that indexes one record per newline-terminated line (e.g.
// a phonebook-style file, one entry per line). ParseFields() is
// inherited unchanged from DOCTYPE; Present() differs only for the "B"
// element set, which is the line itself.
class ONELINE : public DOCTYPE {
public:
   /// A document type for files with one record on each line.
   ONELINE(PIDBOBJ DbParent);
   void ParseRecords(const RECORD& FileRecord);
   /// B is the line, without the line end.
   void Present(const RESULT& ResultRecord, const STRING& ElementSet,
                PSTRING StringBuffer);
   /// Nothing to free.
   ~ONELINE();
};

typedef ONELINE* PONELINE;

#endif
