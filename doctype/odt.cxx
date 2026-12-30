/*@@@
File:		odt.cxx
Description:	Class ODT - documents of LibreOffice and other OpenDocument files
@@@*/

#include <algorithm>
#include <map>
#include <stdlib.h>

#include "isearch.hxx"
#include "odt.hxx"

typedef std::map<std::string, std::string> STYLES;


/// Adds which style each one is made from, by its name.
static void
ReadStyles(const std::string& Data, STYLES* Parents) {
  XMLTEXT Xml(Data);
  for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; )
    if (Kind == XMLTEXT::OPEN && Xml.GetName() == "style")
      (*Parents)[Xml.GetAttribute("name")] = Xml.GetAttribute("parent-style-name");
}


/// Whether this is the style for the title of a document, or made from it. Its
/// name in the file is the same in all languages.
static bool
IsTitle(const STYLES& Parents, std::string Style) {
  // No more steps than there are styles, in case they go round in a circle.
  for (size_t x = 0; x <= Parents.size() && Style != "Title"; x++) {
    const auto Parent = Parents.find(Style);
    if (Parent == Parents.end()) return false;
    Style = Parent->second;
  }
  return Style == "Title";
}


/// Whether an element in Parent has no text of the document in it: comments,
/// text that was deleted, the numbers of notes and headings, how a word is
/// pronounced, what a table of contents is made with, and what a drawing is
/// called.
static bool
LeavesOut(const std::string& Name, const std::string& Parent) {
  static const char* const Names[] = {
    "annotation", "tracked-changes", "note-citation", "number", "ruby-text",
    "desc"
  };
  // In a sentence, it is the title of the document.
  if (Name == "title" && Parent != "p" && Parent != "h" && Parent != "span" &&
      Parent != "a")
    return true;
  static const std::string Source = "-source";
  return std::find(std::begin(Names), std::end(Names), Name) != std::end(Names) ||
    (Name.size() > Source.size() &&
     Name.compare(Name.size() - Source.size(), Source.size(), Source) == 0);
}


/// The signs of a formula, with blanks between them, or nothing if Data is
/// something else, such as a chart.
static std::string
ReadFormula(const std::string& Data) {
  XMLTEXT Xml(Data);
  std::string Result;
  bool IsFormula = false, Leave = false;
  for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
    if (Kind == XMLTEXT::TEXT) {
      if (IsFormula && !Leave) Result += ' ' + Xml.GetText();
      continue;
    }
    if (!IsFormula && Xml.GetName() != "math") break;
    IsFormula = true;
    // The same formula again, as it was typed.
    if (Xml.GetName() == "annotation") Leave = (Kind == XMLTEXT::OPEN);
  }
  return Result + ' ';
}


/// Writes the text of the document, and then its notes. The first paragraph with
/// the style for titles is copied to Title.
static std::string
ReadText(ZIPFILE* Zip, const std::string& Data, const STYLES& Styles,
	 std::string* Title) {
  TEXTWRITER Text, Notes;
  XMLTEXT Xml(Data);
  std::string Found;
  std::vector<std::string> Parents(1);
  INT Skip = 0;			// how deep it is in something to leave out
  INT Paragraphs = 0;		// a text box in a paragraph has more of them
  INT Note = 0;
  bool InTitle = false;
  for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
    // A note is in the middle of the sentence that it belongs to.
    TEXTWRITER& Writer = (Note > 0) ? Notes : Text;
    if (Kind == XMLTEXT::TEXT) {
      if (Skip == 0 && Paragraphs > 0) {
	Writer.Add(Xml.GetText());
	if (InTitle && Note == 0) Found += Xml.GetText();
      }
      continue;
    }
    const std::string& Name = Xml.GetName();
    const bool Opens = (Kind == XMLTEXT::OPEN);
    if (!Opens && Parents.size() > 1) Parents.pop_back();
    const bool Leave = LeavesOut(Name, Parents.back());
    if (Opens) Parents.push_back(Name);
    if (Skip > 0 || Leave) {
      Skip = std::max(Skip + (Opens ? 1 : -1), (INT)0);
    } else if (Name == "note") {
      Note = std::max(Note + (Opens ? 1 : -1), (INT)0);
      Notes.Break(2);
    } else if (Name == "p" || Name == "h") {
      Paragraphs = std::max(Paragraphs + (Opens ? 1 : -1), (INT)0);
      Writer.EndHeading();
      if (Note > 0) continue;
      if (InTitle && Title->empty()) *Title = Found;
      InTitle = Opens && IsTitle(Styles, Xml.GetAttribute("style-name"));
      Found.clear();
      const INT Level = InTitle ? 1 : atoi(Xml.GetAttribute("outline-level").c_str());
      if (Opens && (InTitle || Name == "h"))
	Writer.Heading(std::min(std::max(Level, (INT)1), (INT)6));
    } else if (Name == "table-row") {
      Writer.Row();
    } else if (Name == "table" || Name == "page") {
      Writer.Break(2);
    } else if (Opens && (Name == "table-cell" || Name == "covered-table-cell")) {
      Writer.Cell();
    } else if (Opens && Name == "object") {
      std::string Object = Xml.GetAttribute("href");
      if (Object.compare(0, 2, "./") == 0) Object.erase(0, 2);
      Object += "/content.xml";
      std::string Content;
      if (Zip->Has(Object) && Zip->Read(Object, &Content))
	Writer.Add(ReadFormula(Content));
    } else if (Opens && Name == "line-break") {
      Writer.Break(1);
      Found += ' ';
    } else if (Opens && (Name == "s" || Name == "tab")) {
      Writer.Add(" ");
      Found += ' ';
    }
  }
  if (!Notes.GetText().empty()) Text.Break(2);
  return Text.GetText() + (Notes.GetText().empty() ? "" : "\n\n") +
    Notes.GetText();
}


ODT::ODT(PIDBOBJ DbParent) : ZIPDOC(DbParent) {
}


void
ODT::Unpack(ZIPFILE* Zip, std::vector<PART>* Parts, std::string* Error) {
  std::string Data;
  if (Zip->Read("META-INF/manifest.xml", &Data) &&
      (Data.find("encryption-data") != std::string::npos ||
       Data.find("encrypted-package") != std::string::npos)) {
    *Error = "it has a password";
    return;
  }
  if (!Zip->Has("content.xml")) {
    *Error = "it is not an OpenDocument file";
    return;
  }
  STYLES Styles;
  if (Zip->Read("styles.xml", &Data)) ReadStyles(Data, &Styles);
  if (!Zip->Read("content.xml", &Data)) *Error = Zip->GetError();
  if (Data.find("opendocument") == std::string::npos && !Data.empty()) {
    *Error = "it is not an OpenDocument file";
    return;
  }
  ReadStyles(Data, &Styles);
  PART Part;
  std::string Title;
  Part.Text = ReadText(Zip, Data, Styles, &Title);

  std::map<std::string, std::string> Properties;
  std::vector<std::string> Keywords;
  if (Zip->Read("meta.xml", &Data)) {
    XMLTEXT Xml(Data);
    for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
      const std::string Name = Xml.GetName();
      if (Kind != XMLTEXT::OPEN || Name == "document-meta" || Name == "meta")
	continue;
      const std::string Value = ReadElement(&Xml);
      if (Name == "keyword") Keywords.push_back(Value);
      else Properties[Name] = Value;
    }
  }
  AddLine(&Part, "Title",
	  Properties["title"].empty() ? Title : Properties["title"]);
  // The creator is who saved the file last.
  AddLine(&Part, "Author", Properties["initial-creator"].empty() ?
	  Properties["creator"] : Properties["initial-creator"]);
  AddLine(&Part, "Subject", Properties["subject"]);
  for (const std::string& Keyword : Keywords)
    AddLine(&Part, "Keywords", Keyword);
  AddLine(&Part, "Date", OnlyDate(Properties["creation-date"].empty() ?
	  Properties["date"] : Properties["creation-date"]));
  AddLine(&Part, "Language", Properties["language"]);
  AddLine(&Part, "Description", Properties["description"]);
  if (!Part.Text.empty() || !Part.Head.empty()) Parts->push_back(Part);
}
