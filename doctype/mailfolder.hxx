/*-@@@
File:		mailfolder.hxx
Version:	1.00
Description:	Class MAILFOLDER - Mail Folder Document Type
Author:		Edward C. Zimmermann, edz@bsn.com
Copyright:	Basis Systeme netzwerk, Munich
@@@-*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef MAILFOLDER_HXX
#define MAILFOLDER_HXX

#ifndef DTREG_HXX
# include "defs.hxx"
# include "doctype.hxx"
#endif

// A Unix mail-folder (mbox-style) DOCTYPE: splits a folder into
// per-message records at blank-line-then-"From "/"Article " boundaries
// (ParseRecords()), then parses each message's RFC822-ish headers into
// fields plus a "Message-body" field for everything after the blank
// line separating headers from the body (ParseFields()). See the
// format comment above accept_tag() in mailfolder.cxx for the full
// grammar and known limitations (MIME/encodings not handled).
class MAILFOLDER
  :  public DOCTYPE {
public:
    /// A document type for Unix mail folders.
    MAILFOLDER(PIDBOBJ DbParent);
    void AddFieldDefs();
    void ParseRecords(const RECORD& FileRecord);
    /// Makes a field of each header, and the field Message-body of the
    /// text.
    void ParseFields(PRECORD NewRecord);
    void Present(const RESULT& ResultRecord, const STRING& ElementSet,
		 const STRING& RecordSyntax, STRING *StringBuffer);
    /// Nothing to free.
    ~MAILFOLDER();
    // To Manipulate the "acceptable" mail fields
    /// Whether a header is one of those that become a field.
    GDT_BOOLEAN accept_tag(const CHR *tag) const;
    // Utility functions
    /// Whether a line is one of those with "From ", a sender and a date
    /// that start a message.
    GDT_BOOLEAN IsMailFromLine(const char *line) const;
    /// Whether a line is one of those such as "Article 12 of" that start a
    /// news article.
    GDT_BOOLEAN IsNewsLine(const char *line) const;
    /// Takes the name out of a sender such as "Jane (jane@host)" or
    /// "jane@host (Jane)", or the address if name is false. Changes buf and
    /// returns it.
    CHR *NameKey(CHR *buf, GDT_BOOLEAN name = GDT_TRUE) const;

private:
    /// Finds the headers and the start of the text. The caller frees the
    /// array, which ends with a null.
    PCHR *parse_tags(CHR *b, GPTYPE len) const;
};

typedef MAILFOLDER* PMAILFOLDER;

#endif
