/*@@@
File:		docx.cxx
Description:	Class DOCX - documents of Word and other word processors
@@@*/

#include <map>
#include <stdlib.h>

#include "isearch.hxx"
#include "docx.hxx"

// The level of the style for the title of a document. Headings are 1 to 9.
static const INT TitleLevel = -1;


DOCX::DOCX(PIDBOBJ DbParent) : ZIPDOC(DbParent) {
}


/// What each style is, by its number: the level of a heading, TitleLevel, or 0.
/// The names that people see are in their language, but those in the file are
/// not.
static std::map<std::string, INT>
ReadStyles(const std::string& Data) {
  std::map<std::string, INT> Levels;
  std::map<std::string, std::string> Parents;
  XMLTEXT Xml(Data);
  std::string Id;
  for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
    if (Kind != XMLTEXT::OPEN) continue;
    const std::string Value = Xml.GetAttribute("val");
    if (Xml.GetName() == "style") {
      Id = Xml.GetAttribute("styleid");
    } else if (Xml.GetName() == "name") {
      std::string Name;
      for (const char c : Value) Name += (char)tolower((UCHR)c);
      if (Name == "title") Levels[Id] = TitleLevel;
      else if (Name.compare(0, 8, "heading ") == 0)
	Levels[Id] = atoi(Name.c_str() + 8);
    } else if (Xml.GetName() == "outlinelvl" && Levels.count(Id) == 0) {
      const INT Level = atoi(Value.c_str()) + 1;
      if (Level > 0 && Level < 10) Levels[Id] = Level;
    } else if (Xml.GetName() == "basedon") {
      Parents[Id] = Value;
    }
  }
  for (const auto& Style : Parents) {
    std::string Parent = Style.second;
    // No more steps than there are styles, in case they go round in a circle.
    for (size_t x = 0; x < Parents.size() && Levels.count(Style.first) == 0; x++) {
      if (Levels.count(Parent)) Levels[Style.first] = Levels[Parent];
      else if (Parents.count(Parent)) Parent = Parents[Parent];
      else break;
    }
  }
  return Levels;
}


/// Writes the text of a part of the document, and copies the first paragraph
/// with the style for titles to Title.
static void
ReadText(const std::string& Data, const std::map<std::string, INT>& Styles,
	 TEXTWRITER* Writer, std::string* Title) {
  XMLTEXT Xml(Data);
  std::string Name, Found;
  INT Skip = 0;			// how deep it is in something to leave out
  bool InText = false, InTitle = false;
  for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
    if (Kind == XMLTEXT::TEXT) {
      if (InText && Skip == 0) {
	Writer->Add(Xml.GetText());
	if (InTitle) Found += Xml.GetText();
      }
      continue;
    }
    Name = Xml.GetName();
    const bool Opens = Kind == XMLTEXT::OPEN;
    // A text box is there twice, the second time for old programs. Moved text
    // is still at its old place. The first two notes are only lines.
    const std::string Type = Opens ? Xml.GetAttribute("type") : "";
    if (Skip > 0 || (Opens && (Name == "fallback" || Name == "movefrom" ||
	Name == "del" || ((Name == "footnote" || Name == "endnote") &&
			  Type.find("eparator") != std::string::npos)))) {
      Skip += Opens ? 1 : -1;
      continue;
    }
    if (Name == "t") {
      InText = Opens;
    } else if (Name == "p") {
      if (!Opens && InTitle && Title->empty()) *Title = Found;
      InTitle = false;
      Writer->EndHeading();
    } else if (Name == "tr") {
      Writer->Row();
    } else if (Name == "tbl") {
      Writer->Break(2);
    } else if (!Opens) {
      continue;
    } else if (Name == "pstyle") {
      const auto Style = Styles.find(Xml.GetAttribute("val"));
      const INT Level = (Style == Styles.end()) ? 0 : Style->second;
      if (Level != 0) Writer->Heading(Level < 0 ? 1 : std::min(Level, (INT)6));
      InTitle = (Level == TitleLevel);
      Found.clear();
    } else if (Name == "tc") {
      Writer->Cell();
    } else if (Name == "br" || Name == "cr") {
      Writer->Break(1);
      Found += ' ';
    } else if (Name == "tab" || Name == "ptab") {
      Writer->Add(" ");
      Found += ' ';
    } else if (Name == "nobreakhyphen") {
      Writer->Add("-");
      Found += '-';
    }
  }
  Writer->Break(2);
}


void
DOCX::Unpack(ZIPFILE* Zip, std::vector<PART>* Parts, std::string* Error) {
  std::string Data, Main = "word/document.xml", Core = "docProps/core.xml";
  if (Zip->Read("_rels/.rels", &Data)) {
    XMLTEXT Xml(Data);
    for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
      if (Kind != XMLTEXT::OPEN || Xml.GetName() != "relationship") continue;
      const std::string Type = Xml.GetAttribute("type");
      const std::string Target = Resolve("", Xml.GetAttribute("target"), nullptr);
      const std::string Last = Type.substr(Type.rfind('/') + 1);
      if (Last == "officeDocument") Main = Target;
      if (Last == "core-properties") Core = Target;
    }
  }
  const std::string Folder = Main.substr(0, Main.rfind('/') + 1);
  std::map<std::string, INT> Styles;
  if (Zip->Read(Folder + "styles.xml", &Data)) Styles = ReadStyles(Data);

  if (!Zip->Has(Main)) {
    *Error = "it is not a Word document";
    return;
  }
  TEXTWRITER Writer;
  std::string Title;
  if (!Zip->Read(Main, &Data)) *Error = Zip->GetError();
  if (Data.find("wordprocessingml") == std::string::npos && !Data.empty()) {
    *Error = "it is not a Word document";
    return;
  }
  ReadText(Data, Styles, &Writer, &Title);
  for (const char* Notes : { "footnotes.xml", "endnotes.xml" }) {
    if (!Zip->Has(Folder + Notes)) continue;
    std::string Unused;
    if (!Zip->Read(Folder + Notes, &Data)) *Error = Zip->GetError();
    ReadText(Data, Styles, &Writer, &Unused);
  }

  std::map<std::string, std::string> Properties;
  if (Zip->Read(Core, &Data)) {
    XMLTEXT Xml(Data);
    for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
      if (Kind != XMLTEXT::OPEN || Xml.GetName() == "coreproperties") continue;
      const std::string Name = Xml.GetName();
      Properties[Name] = ReadElement(&Xml);
    }
  }
  PART Part;
  Part.Text = Writer.GetText();
  AddLine(&Part, "Title",
	  Properties["title"].empty() ? Title : Properties["title"]);
  AddLine(&Part, "Author", Properties["creator"]);
  AddLine(&Part, "Subject", Properties["subject"]);
  AddLine(&Part, "Keywords", Properties["keywords"]);
  AddLine(&Part, "Category", Properties["category"]);
  AddLine(&Part, "Date", OnlyDate(Properties["created"]));
  AddLine(&Part, "Language", Properties["language"]);
  AddLine(&Part, "Description", Properties["description"]);
  if (!Part.Text.empty() || !Part.Head.empty()) Parts->push_back(Part);
}
