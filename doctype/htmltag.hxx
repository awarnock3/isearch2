// ISEARCH2-CLEANUP: processed 2026-08-08
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*@@@
File:		htmltag.hxx
Version:	1.0
Description:	Class HTMLTAG - HTML documents, <HEAD> only
Author:         Nassib Nassar <nassar@etymon.com>
@@@*/

#ifndef HTMLTAG_HXX
#define HTMLTAG_HXX

#include "defs.hxx"
#include "doctype.hxx"

// An HTML DOCTYPE that only ever looks inside <HEAD>...</HEAD>,
// indexing the <TITLE> text and every <META NAME="..." CONTENT="...">
// as its own field, via a character-at-a-time fgetc() tokenizer --
// structurally similar to doctype/eos_guide.cxx, though not derived
// from it.
class HTMLTAG
  : public DOCTYPE {

public:
  /// A document type for HTML that only reads the head of the page.
  HTMLTAG(PIDBOBJ DbParent);
  /// The text of the documents is HTML or SGML.
  GDT_BOOLEAN HasMarkup() const override { return GDT_TRUE; }
  /// Makes a field of the title, and of each META tag with a name and a
  /// content.
  void ParseFields(PRECORD NewRecord) override;
  /// Also takes out codes such as "&eacute;", as their names are no words.
  void ReplaceWithSpace(PCHR data, INT length) override;
  /// Finds the letters that are written as codes, such as "&eacute;".
  void FindEscapes(const CHR* Text, const INT Length,
		   std::vector<TEXTESCAPE>* Escapes) override;
  void Present(const RESULT& ResultRecord, const STRING& ElementSet,
	       STRING* StringBufferPtr) override;
  /// Nothing to free.
  ~HTMLTAG();

private:
    /// Whether a tag such as "<TITLE>" has this name, in upper or lower
    /// case.
    int TagMatch(char* tag, const char* tagType) const;
};

typedef HTMLTAG* PHTMLTAG;

#endif
