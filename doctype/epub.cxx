/*@@@
File:		epub.cxx
Description:	Class EPUB - electronic books
@@@*/

#include <set>
#include <string.h>

#include "isearch.hxx"
#include "epub.hxx"


EPUB::EPUB(PIDBOBJ DbParent) : ZIPDOC(DbParent) {
}


void
EPUB::ReadContents(const std::string& Name, const std::string& Data,
		   CONTENTS* Contents) {
  XMLTEXT Xml(Data);
  std::string Label;
  INT Nav = 0, Points = 0;	// open elements of that kind
  for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
    const std::string Tag = Xml.GetName();
    const bool Opens = Kind == XMLTEXT::OPEN;
    std::string Link;
    if (Kind == XMLTEXT::TEXT) {
      continue;
    } else if (Tag == "nav") {
      // There are others, such as the list of the pages of the printed book.
      if (!Opens) Nav = 0;
      else if (Xml.GetAttribute("type").find("toc") != std::string::npos) Nav = 1;
    } else if (Tag == "navpoint") {
      Points += Opens ? 1 : -1;
    } else if (Opens && Nav > 0 && Tag == "a") {
      Link = Xml.GetAttribute("href");
      Label = ReadElement(&Xml);
    } else if (Opens && Points > 0 && Tag == "navlabel") {
      Label = ReadElement(&Xml);
    } else if (Opens && Points > 0 && Tag == "content") {
      Link = Xml.GetAttribute("src");
    }
    if (Link.empty() || Label.empty()) continue;
    ENTRY Entry;
    Entry.Label = Label;
    const std::string Page = Resolve(Name, Link, &Entry.Fragment);
    (*Contents)[Page].push_back(Entry);
  }
}


/// Whether a tag begins and ends a paragraph.
static bool
IsBlock(const std::string& Tag) {
  static const std::set<std::string> Tags = {
    "address", "article", "aside", "blockquote", "body", "caption", "center",
    "dd", "div", "dl", "dt", "figcaption", "figure", "footer", "form",
    "header", "hr", "main", "ol", "p", "pre", "section", "table", "ul" };
  return Tags.count(Tag) != 0;
}


void
EPUB::ReadPage(const std::string& Data, const std::vector<ENTRY>& Entries,
	       std::string* Label, std::vector<PART>* Chapters) {
  std::map<std::string, std::string> Labels;	// by their place
  for (const ENTRY& Entry : Entries) {
    std::string& Known = Labels[Entry.Fragment];
    if (Known.empty()) Known = Entry.Label;
  }
  // Where chapters begin, and their titles.
  std::vector<std::pair<size_t, std::string> > Starts;
  Starts.emplace_back(0, *Label);
  bool IsNamed = Labels.count("") != 0;
  if (IsNamed) Starts[0].second = Labels[""];

  TEXTWRITER Writer;
  XMLTEXT Xml(Data);
  INT Skip = 0, AsItIs = 0;
  for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
    if (Kind == XMLTEXT::TEXT) {
      if (Skip == 0) Writer.Add(Xml.GetText(), AsItIs > 0);
      continue;
    }
    const std::string Tag = Xml.GetName();
    const bool Opens = Kind == XMLTEXT::OPEN;
    // "rt" and "rp" are the small letters over Chinese and Japanese words,
    // which are in the middle of the word for a program.
    if (Skip > 0 || Tag == "head" || Tag == "script" || Tag == "style" ||
	Tag == "title" || Tag == "rt" || Tag == "rp") {
      Skip = std::max((INT)0, Skip + (Opens ? 1 : -1));
      continue;
    }
    const bool IsHeading = Tag.size() == 2 && Tag[0] == 'h' && Tag[1] >= '1' &&
      Tag[1] <= '6';
    if (IsHeading) {
      if (Opens) Writer.Heading(Tag[1] - '0');
      else Writer.EndHeading();
    } else if (IsBlock(Tag)) {
      Writer.Break(2);
      if (Tag == "pre") AsItIs = Opens ? 1 : 0;
    } else if (Tag == "br" || Tag == "li") {
      Writer.Break(1);
    } else if (Tag == "tr") {
      Writer.Row();
    } else if (Opens && (Tag == "td" || Tag == "th")) {
      Writer.Cell();
    }
    if (!Opens) continue;
    std::string Id = Xml.GetAttribute("id");
    if (Id.empty() && Tag == "a") Id = Xml.GetAttribute("name");
    const auto Found = Id.empty() ? Labels.end() : Labels.find(Id);
    if (Found == Labels.end()) continue;
    const size_t Place = Writer.GetParagraph();
    // A part and its first chapter may begin at the same place.
    if (Place > Starts.back().first) Starts.emplace_back(Place, Found->second);
    else if (Starts.size() == 1 && !IsNamed) Starts[0].second = Found->second;
    else if (Starts.back().second != Found->second)
      Starts.back().second += " / " + Found->second;
    IsNamed = true;
    Labels.erase(Found);
  }

  const std::string& Text = Writer.GetText();
  for (size_t x = 0; x < Starts.size(); x++) {
    const size_t End = (x + 1 < Starts.size()) ? Starts[x+1].first : Text.size();
    PART Part;
    Part.Text = Text.substr(Starts[x].first, End - Starts[x].first);
    while (!Part.Text.empty() && Part.Text.back() == '\n') Part.Text.pop_back();
    Part.Text.erase(0, Part.Text.find_first_not_of('\n'));
    if (Part.Text.empty()) continue;
    AddLine(&Part, "Chapter", Starts[x].second);
    Chapters->push_back(Part);
  }
  *Label = Starts.back().second;
}


void
EPUB::Unpack(ZIPFILE* Zip, std::vector<PART>* Parts, std::string* Error) {
  std::string Data, Package;
  if (Zip->Read("META-INF/container.xml", &Data)) {
    XMLTEXT Xml(Data);
    for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; )
      if (Kind == XMLTEXT::OPEN && Xml.GetName() == "rootfile" && Package.empty())
	Package = Resolve("", Xml.GetAttribute("full-path"), nullptr);
  }
  if (Package.empty()) {
    *Error = "it is not a book in EPUB";
    return;
  }

  // Books that were bought are often locked. Some only have locked fonts.
  std::set<std::string> Locked;
  if (Zip->Read("META-INF/encryption.xml", &Data)) {
    XMLTEXT Xml(Data);
    for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; )
      if (Kind == XMLTEXT::OPEN && Xml.GetName() == "cipherreference")
	Locked.insert(Resolve("", Xml.GetAttribute("uri"), nullptr));
  }

  if (Locked.count(Package) || !Zip->Read(Package, &Data)) {
    *Error = Locked.count(Package) ? "the book is locked (DRM)" : Zip->GetError();
    return;
  }
  // The lines that all of the records have, and that only the first one has.
  PART Book, First;
  struct ITEM { std::string Name, Type, Properties; };
  std::map<std::string, ITEM> Items;
  std::vector<std::string> Order, Spine;
  std::string OldContents;
  XMLTEXT Xml(Data);
  bool InMetadata = false;
  for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
    const std::string Tag = Xml.GetName();
    if (Kind != XMLTEXT::TEXT && Tag == "metadata") InMetadata = Kind == XMLTEXT::OPEN;
    if (Kind != XMLTEXT::OPEN) continue;
    if (InMetadata) {
      static const struct { const char *Tag, *Name; } Lines[] = {
	{ "title", "Title" }, { "creator", "Author" },
	{ "contributor", "Contributor" }, { "publisher", "Publisher" },
	{ "date", "Date" }, { "language", "Language" }, { "subject", "Subject" },
	{ "identifier", "Identifier" }, { "description", "Description" } };
      for (const auto& Line : Lines) {
	if (Tag != Line.Tag) continue;
	std::string Value = ReadElement(&Xml);
	if (Tag == "date") Value = OnlyDate(Value);
	if (Tag == "description") {
	  // It is often a page in HTML of its own.
	  TEXTWRITER Writer;
	  XMLTEXT Html(Value);
	  for (XMLTEXT::KIND Piece; (Piece = Html.Next()) != XMLTEXT::DONE; ) {
	    if (Piece == XMLTEXT::TEXT) Writer.Add(Html.GetText());
	    else if (Html.GetName() == "br" || IsBlock(Html.GetName())) Writer.Add(" ");
	  }
	  Value = Writer.GetText();
	}
	const bool Everywhere = Tag != "description" && Tag != "identifier" &&
	  Tag != "contributor";
	AddLine(Everywhere ? &Book : &First, Line.Name, Value);
	break;
      }
    } else if (Tag == "item") {
      const std::string Id = Xml.GetAttribute("id");
      ITEM Item;
      Item.Name = Resolve(Package, Xml.GetAttribute("href"), nullptr);
      Item.Type = Xml.GetAttribute("media-type");
      Item.Properties = " " + Xml.GetAttribute("properties") + " ";
      if (Items.count(Id) == 0) Order.push_back(Id);
      Items[Id] = Item;
    } else if (Tag == "spine") {
      OldContents = Xml.GetAttribute("toc");
    } else if (Tag == "itemref") {
      Spine.push_back(Xml.GetAttribute("idref"));
    }
  }

  CONTENTS Contents;
  std::string Navigation;
  for (const auto& Item : Items)
    if (Item.second.Properties.find(" nav ") != std::string::npos)
      Navigation = Item.second.Name;
  if (!Navigation.empty() && Zip->Read(Navigation, &Data))
    ReadContents(Navigation, Data, &Contents);
  for (const auto& Item : Items)
    if (Contents.empty() && (Item.first == OldContents ||
			     Item.second.Type == "application/x-dtbncx+xml") &&
	Zip->Read(Item.second.Name, &Data))
      ReadContents(Item.second.Name, Data, &Contents);

  if (Spine.empty()) Spine = Order;
  std::set<std::string> Seen;
  std::string Label;
  std::vector<PART> Chapters;
  for (const std::string& Id : Spine) {
    const auto Item = Items.find(Id);
    if (Item == Items.end() || !Seen.insert(Id).second) continue;
    const std::string& Name = Item->second.Name;
    // The table of contents would be found for every chapter.
    if (Name == Navigation || Item->second.Type.find("html") == std::string::npos)
      continue;
    if (Locked.count(Name)) {
      *Error = "the book is locked (DRM)";
      continue;
    }
    if (!Zip->Read(Name, &Data)) *Error = Zip->GetError();
    ReadPage(Data, Contents[Name], &Label, &Chapters);
  }

  if (GetOption("records") == "book" && !Chapters.empty()) {
    PART Whole;
    for (const PART& Chapter : Chapters) {
      if (!Whole.Text.empty()) Whole.Text += "\n\n";
      Whole.Text += Chapter.Text;
    }
    Chapters.assign(1, Whole);
  }
  for (PART& Chapter : Chapters) {
    // The title, the chapter, and then the rest.
    std::vector<std::pair<std::string, std::string> > Head = Book.Head;
    size_t Titles = 0;
    while (Titles < Head.size() && Head[Titles].first == "Title") Titles++;
    Head.insert(Head.begin() + (long)Titles, Chapter.Head.begin(),
		Chapter.Head.end());
    if (Parts->empty())
      Head.insert(Head.end(), First.Head.begin(), First.Head.end());
    Chapter.Head = Head;
    Parts->push_back(Chapter);
  }
}
