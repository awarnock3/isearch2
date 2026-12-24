// ISEARCH2-CLEANUP: processed 2026-08-08
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*-@@@
File:		marcdump.hxx
Version:	$Revision: 1.1 $
Description:	Class MARCDUMP - output from Yaz utility marcdump
Author:		Archibald Warnock (warnock@clark.net), A/WWW Enterprises
Copyright:	A/WWW Enterprises, Columbia, MD
@@@-*/

#ifndef MARCDUMP_HXX
#define MARCDUMP_HXX

#ifndef DTREG_HXX
# include "defs.hxx"
# include "doctype.hxx"
#endif

// A DOCTYPE for MARC records as dumped by the Yaz `marcdump` utility:
// one record per run of lines starting at a line whose tag is "001",
// continuing until the next "001" line or end of file. ParseFields()
// then splits each record into tag/value pairs (see parse_tags() in
// the source) and maps MARC field numbers to named fields via
// UnifiedName()/marcdumpFieldNumToName().
class MARCDUMP
  : public DOCTYPE {
public:
    /// A document type for the text that the Yaz program marcdump writes.
    MARCDUMP(PIDBOBJ DbParent);
    void AddFieldDefs();
    /// Returns the tag as it is.
    CHR* UnifiedName (CHR *tag);
    void ParseRecords(const RECORD& FileRecord);
    void ParseFields(RECORD *NewRecord);

    void BeforeSearching(SQUERY* SearchQueryPtr);

    void Present(const RESULT& ResultRecord, const STRING& ElementSet,
		 STRING *StringBuffer);
    void Present(const RESULT& ResultRecord, const STRING& ElementSet,
		 const STRING& RecordSyntax, STRING* StringBufferPtr);
    /// B is the title, F the whole record, and everything else a field, as
    /// plain text.
    void PresentSutrs(const RESULT& ResultRecord, 
		      const STRING& ElementSet,
		      STRING *StringBufferPtr);
    /// The same as a page of HTML, with a line for each field for F.
    void PresentHtml(const RESULT& ResultRecord, 
		     const STRING& ElementSet, 
		     STRING *StringBufferPtr);

    /// Nothing to free.
    ~MARCDUMP();

};
typedef MARCDUMP* PMARCDUMP;

#endif
