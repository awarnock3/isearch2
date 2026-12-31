/*@@@
File:		uspto.cxx
Description:	Class USPTO - US patents in the files of the patent office
@@@*/

#include <ctype.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <set>

#include "isearch.hxx"
#include "common.hxx"
#include "greenbook.hxx"
#include "uspat.hxx"
#include "uspto.hxx"

// Each patent refers to a DTD for its characters and pictures. That is never
// read, but without this line the XML parser would not accept their names.
static const std::string Prolog = "<!DOCTYPE x SYSTEM \"x\">";

/// The last elements on the way to a value, and the field that it is.
static const struct { const char *Path, *Field; } Places[] = {
  // From 2005 on
  { "/publication-reference/document-id/doc-number", "PN" },
  { "/publication-reference/document-id/kind", "KD" },
  { "/publication-reference/document-id/date", "ISD" },
  { "/application-reference/document-id/doc-number", "APN" },
  { "/application-reference/document-id/date", "APD" },
  { "/invention-title", "TTL" },
  { "/classification-ipc/main-classification", "ICL" },
  { "/classification-ipc/further-classification", "ICL" },
  { "/us-bibliographic-data-grant/classification-national/main-classification",
    "CCL" },
  { "/us-bibliographic-data-grant/classification-national/further-classification",
    "CCL" },
  { "/us-bibliographic-data-application/classification-national/"
    "main-classification", "CCL" },
  { "/us-bibliographic-data-application/classification-national/"
    "further-classification", "CCL" },
  { "/us-bibliographic-data-grant/classification-locarno/main-classification",
    "LOC" },
  { "/patcit/document-id/doc-number", "REF" },
  { "/nplcit/othercit", "OREF" },
  { "/abstract", "ABST" },
  { "/description", "SPEC" },
  { "/claims", "CLMS" },
  // From 2002 to 2004
  { "/B110", "PN" }, { "/B130", "KD" }, { "/B140", "ISD" }, { "/B210", "APN" },
  { "/B220", "APD" }, { "/B540", "TTL" }, { "/B511", "ICL" }, { "/B512", "ICL" },
  { "/B521", "CCL" }, { "/B522", "CCL" }, { "/B561/PCIT/DOC/DNUM", "REF" },
  { "/B562", "OREF" }, { "/SDOAB", "ABST" }, { "/SDODE", "SPEC" },
  { "/SDOCL", "CLMS" }
};

/// The fields for somebody who is named in a patent.
struct PARTY {
  const char *Name, *City, *State, *Country;
};
static const PARTY Inventor = { "IN", "IC", "IS", "ICN" };
static const PARTY Applicant = { "AANM", "AACI", "AAST", "AACO" };
static const std::map<std::string, PARTY> Parties = {
  { "inventor", Inventor }, { "deceased-inventor", Inventor },
  { "applicant", Applicant }, { "us-applicant", Applicant },
  { "assignee", { "AN", "AC", "AS", "ACN" } },
  { "agent", { "LREP", nullptr, nullptr, nullptr } },
  { "primary-examiner", { "EXP", nullptr, nullptr, nullptr } },
  { "assistant-examiner", { "EXA", nullptr, nullptr, nullptr } },
  { "B721", Inventor }, { "B731", { "AN", "AC", "AS", "ACN" } },
  { "B741", { "LREP", nullptr, nullptr, nullptr } },
  { "B746", { "EXP", nullptr, nullptr, nullptr } },
  { "B747", { "EXA", nullptr, nullptr, nullptr } }
};


/// Whether a patent is in this element, and all of the document.
static bool
IsPatent(const std::string& Element) {
  return Element == "us-patent-grant" || Element == "us-patent-application" ||
    Element == "PATDOC";
}


/// Whether an element is only another way to write letters in a word.
static bool
IsInWord(const std::string& Element) {
  static const std::set<std::string> Names = {
    "b", "i", "u", "o", "sub", "sub2", "smallcaps",
    "PDAT", "HIL", "BOLD", "ITALIC", "ULINE", "OLINE", "SB", "SB2", "SMALLCAPS"
  };
  return Names.count(Element) > 0;
}


/// Whether the letters in an element are above the line.
static bool
IsPower(const std::string& Element) {
  return Element == "sup" || Element == "sup2" || Element == "SP" ||
    Element == "SP2";
}


/// What a code such as "&ldquo;" stands for. The files until 2004 have these,
/// and names of their own for Greek letters and a few signs.
static std::string
ReadName(const std::string& Code) {
  static const std::map<std::string, const char*> Signs = {
    { "equals", "=" }, { "num", "#" }, { "plus", "+" }, { "percnt", "%" },
    { "dollar", "$" }, { "ast", "*" }, { "commat", "@" }, { "sol", "/" },
    { "lsqb", "[" }, { "rsqb", "]" }, { "lcub", "{" }, { "rcub", "}" },
    { "lpar", "(" }, { "rpar", ")" }, { "colon", ":" }, { "semi", ";" },
    { "excl", "!" }, { "quest", "?" }, { "lowbar", "_" }, { "verbar", "|" },
    { "bsol", "\\" }, { "hyphen", "-" }, { "it", "" }
  };
  // In the order of the Greek alphabet, from U+03B1. The last s is another one.
  static const char* const Greek[] = {
    "a", "b", "g", "d", "e", "z", "ee", "th", "i", "k", "l", "m", "n", "x", "o",
    "p", "r", "sf", "s", "t", "u", "ph", "kh", "ps", "oh"
  };
  const std::string Name = Code.substr(1, Code.size() - 2);
  const auto Sign = Signs.find(Name);
  if (Sign != Signs.end()) return Sign->second;
  std::string Result;
  if (Name.size() > 2 && Name.compare(Name.size() - 2, 2, "gr") == 0) {
    std::string Letter = Name.substr(0, Name.size() - 2);
    const bool Capital = isupper((UCHR)Letter[0]);
    for (char& c : Letter) c = (char)tolower((UCHR)c);
    for (size_t x = 0; x < sizeof(Greek) / sizeof(char*); x++)
      if (Letter == Greek[x])
	AppendUtf8((UINT4)((Capital ? 0x391 : 0x3B1) + x), &Result);
  }
  if (Result.empty())
    ReadHtmlCode((const CHR*)Code.c_str(), Code.size(), &Result);
  return Result.empty() ? " " : Result;
}


/// Whether a code is one that every XML parser knows.
static bool
IsPlainCode(const std::string& Code) {
  return Code.compare(0, 2, "&#") == 0 || Code == "&amp;" || Code == "&lt;" ||
    Code == "&gt;" || Code == "&quot;" || Code == "&apos;";
}


// --------------------------------------------------------- USPTO::READER

class USPTO::READER : public PARSER {
public:
  /// A field and where it is.
  struct FOUND {
    std::string Field;
    RANGE       Range;
  };
  std::vector<FOUND> Found;	// in the order in which they end

private:
  /// An element that has not ended yet.
  struct OPEN {
    std::string Name;
    size_t      Path;		// the length of Path before it
    size_t      Inside;		// where its start tag has ended
    PARTY       Party;		// that it is in
    bool        IsParty;	// this element itself
  };

  void Start(const NAME& Name, const ATTRIBUTES& Attributes) override;
  void End() override;
  void Add(const char*, const size_t) override {}
  /// Notes a field.
  void AddField(const char* Field, const size_t Start, const size_t End);

  std::string Path;		// such as "/PATDOC/SDOBI/B100"
  std::vector<OPEN> Stack;
  RANGE Name;			// of the party, or 0 to 0
  size_t Section = 0;		// where the class begins, or 0
};


void
USPTO::READER::Start(const NAME& Name, const ATTRIBUTES& Attributes) {
  OPEN Open;
  Open.Name = Name.Local;
  Open.Path = Path.size();
  Open.Inside = GetTagEnd();
  Open.Party = Stack.empty() ? PARTY() : Stack.back().Party;
  const auto Party = Parties.find(Open.Name);
  Open.IsParty = Party != Parties.end();
  if (Open.IsParty) {
    Open.Party = Party->second;
    // Until 2012, there was no other list of the inventors.
    if (Open.Name == "applicant")
      for (const auto& Attribute : Attributes)
	if (Attribute.first.Local == "app-type" &&
	    Attribute.second.find("inventor") != std::string::npos)
	  Open.Party = Inventor;
    this->Name = RANGE(0, 0);
  }
  if (Open.Name.compare(0, 15, "classification-") == 0) Section = 0;
  if (Open.Name == "section") Section = Open.Inside;
  Path += "/" + Open.Name;
  Stack.push_back(Open);
}


void
USPTO::READER::AddField(const char* Field, const size_t Start,
			const size_t End) {
  if (Field && Start < End)
    Found.push_back({ Field, { Start - Prolog.size(), End - Prolog.size() } });
}


void
USPTO::READER::End() {
  static const std::set<std::string> Names = {
    "last-name", "first-name", "middle-name", "suffix", "orgname", "name", "NAM"
  };
  const OPEN Open = Stack.back();
  const size_t Start = Open.Inside, End = GetTagStart();
  Stack.pop_back();
  const std::string& Element = Open.Name;
  for (const auto& Place : Places) {
    const size_t Length = strlen(Place.Path);
    if (Path.size() >= Length &&
	Path.compare(Path.size() - Length, Length, Place.Path) == 0)
      AddField(Place.Field, Start, End);
  }
  const std::string Around = Stack.empty() ? "" : Stack.back().Name;
  // <classification-cpc-text> is for classes in which somebody has looked.
  if (Element == "subgroup" && Section > 0) {
    if (Around == "classification-ipcr") AddField("ICL", Section, End);
    if (Around == "classification-cpc") AddField("CPC", Section, End);
  }

  if (Open.IsParty) {
    AddField(Open.Party.Name, Name.first, Name.second);
  } else if (Names.count(Element) > 0) {
    if (Name.second == 0) Name.first = Start;
    Name.second = End;
  } else if (Element == "city" || Element == "CITY") {
    AddField(Open.Party.City, Start, End);
  } else if (Element == "state" || Element == "STATE") {
    AddField(Open.Party.State, Start, End);
  } else if ((Element == "country" && Around == "address") ||
	     Element == "CTRY") {
    AddField(Open.Party.Country, Start, End);
  }
  Path.resize(Open.Path);
}


// ----------------------------------------------------------------- USPTO

USPTO::USPTO(PIDBOBJ DbParent) : XMLNORM(DbParent) {
}


bool
USPTO::LeavesOut(const NAME&) const {
  return true;
}


std::string
USPTO::GetFieldType(const std::string& Field) const {
  // "OR", "IN", "IT" and "US" are common words elsewhere.
  static const std::set<std::string> Codes = {
    "PN", "KD", "APN", "REF", "ICL", "CPC", "CCL", "LOC", "IS", "ICN", "AS", "ACN",
    "AAST", "AACO"
  };
  if (Field == "ISD" || Field == "APD") return "DATE";
  return Codes.count(Field) > 0 ? "CODE" : "";
}


bool
USPTO::FindPatent(const std::string& Xml, size_t* Start, size_t* End,
		  std::string* Error) {
  /// Finds the first element, and whether all of the XML is right.
  class ROOT : public PARSER {
  public:
    std::string Element;
    size_t First = 0, Last = 0;
  private:
    void Start(const NAME& Name, const ATTRIBUTES&) override {
      if (Element.empty()) {
	Element = Name.Local;
	First = GetTagStart();
      }
    }
    void End() override { Last = GetTagEnd(); }
    void Add(const char*, const size_t) override {}
  } Root;
  const bool Good = Root.Read(Xml, Error);
  // Not a word about the lists of genes, which are documents of their own.
  if (!Root.Element.empty() && !IsPatent(Root.Element)) Error->clear();
  *Start = Root.First;
  *End = Root.Last;
  return Good && IsPatent(Root.Element);
}


void
USPTO::ParseRecords(const RECORD& FileRecord) {
  STRING Name;
  FileRecord.GetFullFileName(&Name);
  if (IsUtf16(Name)) return;
  PFILE Fp = fopen(Name, "rb");
  if (!Fp) {
    std::cerr << "Not indexed: '" << Name << "': cannot read it.\n";
    return;
  }
  std::string Mark;		// at the beginning of every document
  bool IsBook = false;		// in the format until 2001
  std::string Text;		// what is not done yet
  std::vector<char> Buffer(1 << 20);
  GPTYPE Place = 0;		// of Text in the file
  size_t Count = 0, Looked = 1;	// there is no mark before Looked
  auto AddDocument = [&](const size_t Length) {
    size_t Start = 0, End = 0;
    std::string Error;
    if (IsBook) {
      // Before the first patent is a line about the file.
      const std::string Patent = Text.substr(0, Length);
      if (!GREENBOOK::IsPatent(Patent)) return;
      AddRecord(FileRecord, Place, Place + Patent.find_last_not_of(" \t\r\n") + 1);
      Count++;
    } else if (FindPatent(Text.substr(0, Length), &Start, &End, &Error)) {
      AddRecord(FileRecord, Place + Start, Place + End);
      Count++;
    } else if (!Error.empty() &&
	       Text.find_first_not_of(" \t\r\n") < Length) {
      std::cerr << "Not indexed: the document at byte " << Place << " of '" << Name
		<< "': " << Error.c_str() << " of it.\n";
    }
  };
  for (;;) {
    const size_t Got = fread(Buffer.data(), 1, Buffer.size(), Fp);
    Text.append(Buffer.data(), Got);
    if (Mark.empty()) {
      IsBook = GREENBOOK::IsPatent(Text) ||
	(Text.compare(0, 3, "HHH") == 0 && Text.find("\nPATN") != std::string::npos);
      Mark = IsBook ? "PATN" : "<?xml ";
    }
    size_t Next, Done = 0;
    while ((Next = Text.find(Mark, Looked)) != std::string::npos) {
      // What comes after it is not read yet.
      if (IsBook && Next + Mark.size() == Text.size() && Got > 0) break;
      Looked = Next + 1;
      // Somebody's patent may be about XML.
      if (Text[Next-1] != '\n' && (IsBook || Text[Next-1] != '>')) continue;
      if (IsBook && !GREENBOOK::IsPatent(Text.substr(Next, Mark.size() + 1)))
	continue;
      Text.erase(0, Done);
      Place += Done;
      Next -= Done;
      AddDocument(Next);
      Done = Next;
      Looked = Next + 1;
    }
    Text.erase(0, Done);
    Place += Done;
    Looked = std::max<size_t>(1, Text.size() - std::min(Text.size(), Mark.size()));
    if (Got == 0) break;
  }
  const bool Good = !ferror(Fp);
  fclose(Fp);
  AddDocument(Text.size());
  if (!Good)
    std::cerr << "Not indexed: the end of '" << Name << "': cannot read it.\n";
  else if (Count == 0)
    std::cerr << "Not indexed: '" << Name << "': there is no US patent in it, as "
      "the files of the patent office have them.\n";
}


void
USPTO::ParseFields(PRECORD NewRecord) {
  FIELDDOC::ParseFields(NewRecord);
}


void
USPTO::FindValues(const STRING&, const std::string& Text,
		  std::vector<VALUE>* Values, std::string* Error) {
  if (GREENBOOK::IsPatent(Text)) {
    FindOldValues(Text, Values);
    return;
  }
  READER Reader;
  Reader.Read(Prolog + Text, Error);
  std::stable_sort(Reader.Found.begin(), Reader.Found.end(),
		   [](const READER::FOUND& a, const READER::FOUND& b) {
    return a.Range.first < b.Range.first; });
  for (const READER::FOUND& Found : Reader.Found) {
    const size_t Start = Found.Range.first, Length = Found.Range.second - Start;
    std::string Value = Text.substr(Start, Length);
    if (Found.Field == "CCL" || Found.Field == "ICL") {
      // Without the tags in it, if there are some.
      const std::string Class = WithoutTags(Value);
      Value = Found.Field == "CCL" ? GREENBOOK::UsClass(Class) :
	Value.find("<class>") == std::string::npos ? GREENBOOK::WorldClass(Class) :
	Plain(Value);
    } else {
      Value = Plain(Value);
      // Nobody writes the zeros of 07640626 and D0452720.
      size_t Zeros = 0;
      while (Zeros < Value.size() && isalpha((UCHR)Value[Zeros])) Zeros++;
      if (Found.Field == "PN")
	while (Zeros + 1 < Value.size() && Value[Zeros] == '0')
	  Value.erase(Zeros, 1);
    }
    Values->push_back({ Found.Field, Start,
			ClassLength(Found.Field, Value, Length, Text.size() - Start),
			Value, false });
  }
}


size_t
USPTO::ClassLength(const std::string& Field, const std::string& Value,
		   const size_t Length, const size_t Most) {
  // "5085215" is searched as "508/521.5", which goes on after the field: the "5"
  // would be outside it. What comes next is always a name or a tag.
  if (Field != "CCL" && Field != "ICL") return Length;
  return std::min(std::max(Length, Value.size()), std::max(Length, Most));
}


void
USPTO::FindOldValues(const std::string& Text,
		     std::vector<VALUE>* Values) const {
  static const std::map<std::string, const char*> Fields = {
    { "PATN WKU", "PN" }, { "PATN APN", "APN" }, { "PATN APD", "APD" },
    { "PATN TTL", "TTL" }, { "PATN ISD", "ISD" }, { "PATN EXP", "EXP" },
    { "PATN EXA", "EXA" }, { "INVT NAM", "IN" }, { "INVT CTY", "IC" },
    { "INVT STA", "IS" }, { "INVT CNT", "ICN" }, { "ASSG NAM", "AN" },
    { "ASSG CTY", "AC" }, { "ASSG STA", "AS" }, { "ASSG CNT", "ACN" },
    { "CLAS OCL", "CCL" }, { "CLAS XCL", "CCL" }, { "CLAS ICL", "ICL" },
    { "UREF PNO", "REF" }, { "FREF PNO", "REF" }, { "OREF PAL", "OREF" },
    { "LREP FRM", "LREP" }, { "LREP FR2", "LREP" }
  };
  // These are fields as a whole.
  static const std::map<std::string, const char*> Sections = {
    { "ABST", "ABST" }, { "PARN", "SPEC" }, { "GOVT", "SPEC" }, { "BSUM", "SPEC" },
    { "DRWD", "SPEC" }, { "DETD", "SPEC" }, { "CLMS", "CLMS" }, { "DCLM", "CLMS" }
  };
  const std::vector<GREENBOOK::ENTRY> Entries = GREENBOOK::Read(Text);
  std::string Series;
  bool IsDesign = false;
  for (size_t x = 0; x < Entries.size(); x++) {
    const GREENBOOK::ENTRY& Entry = Entries[x];
    const std::string Written = Text.substr(Entry.Start, Entry.End - Entry.Start);
    if (Entry.Name == "SRC") Series = Written;
    const auto Section = Sections.find(Entry.Section);
    if (Section != Sections.end()) {
      const size_t Start = Entry.Start;
      while (x + 1 < Entries.size() && Entries[x+1].Section == Entry.Section) x++;
      Values->push_back({ Section->second, Start, Entries[x].End - Start,
			  Plain(Text.substr(Start, Entries[x].End - Start), true), false });
      continue;
    }
    const auto Found = Fields.find(Entry.Section + " " + Entry.Name);
    if (Found == Fields.end() || Written.empty()) continue;
    std::string Field = Found->second, Value;
    if (Field == "PN") {
      Value = GREENBOOK::Number(Written);
      IsDesign = Value[0] == 'D';
    } else if (Field == "APN") {
      Value = GREENBOOK::Application(Written, Series);
    } else if (Field == "CCL") {
      Value = GREENBOOK::UsClass(Written);
    } else if (Field == "ICL") {
      if (IsDesign) Field = "LOC";
      Value = GREENBOOK::WorldClass(Written);
    } else if (Field == "ICN" || Field == "ACN") {
      // Codes with an X, such as JPX.
      Value = Written.substr(0, 2);
    } else {
      Value = Plain(Written, true);
    }
    Values->push_back({ Field, Entry.Start,
			ClassLength(Field, Value, Entry.End - Entry.Start,
				    Text.size() - Entry.Start), Value, false });
  }
}


std::string
USPTO::WithoutTags(const std::string& Xml) {
  std::string Result;
  bool InTag = false;
  for (const char c : Xml) {
    if (c == '<') InTag = true;
    if (!InTag) Result += c;
    if (c == '>') InTag = false;
  }
  return Result;
}


std::vector<TEXTESCAPE>
USPTO::FindCodes(const std::string& Xml) const {
  std::vector<TEXTESCAPE> Result;
  const std::vector<PART> Parts = Split(Xml);
  auto IsBlank = [&](const PART& Part) {
    if (Part.Kind != PART::TEXT) return false;
    for (size_t x = Part.Range.first; x < Part.Range.second; x++)
      if (!strchr(" \t\r\n", Xml[x])) return false;
    return true;
  };
  bool InNumber = false;	// of the patent itself
  std::string Tag, List;	// the last one, and that for the list of a class
  std::string Class;		// one that the next tags are written with
  size_t ClassStart = 0;
  for (size_t x = 0; x < Parts.size(); x++) {
    size_t Start = Parts[x].Range.first;
    if (Parts[x].Kind == PART::TEXT) {
      const std::string Written =
	Xml.substr(Start, Parts[x].Range.second - Start);
      if (List == "classification-national" || List == "B521" || List == "B522")
	Class = GREENBOOK::UsClass(Written);
      else if (List == "classification-ipc" || List == "B511" || List == "B512")
	Class = GREENBOOK::WorldClass(Written);
      if (Class == Written || (Tag != "PDAT" && Tag != "main-classification" &&
			       Tag != "further-classification"))
	Class.clear();
      if (!Class.empty()) {
	ClassStart = Start;
	continue;
      }
      // Nobody writes the zeros of 07640626 and D0452720.
      if (!InNumber || (Tag != "doc-number" && Tag != "PDAT")) continue;
      while (Start < Parts[x].Range.second && !isdigit((UCHR)Xml[Start])) Start++;
      size_t End = Start;
      while (End + 1 < Parts[x].Range.second && Xml[End] == '0') End++;
      if (Start < End) Result.push_back({ (INT)Start, (INT)(End - Start), "" });
      continue;
    }
    if (Parts[x].Kind == PART::CODE) {
      const size_t Size = Parts[x].Range.second - Start;
      const std::string Code = Xml.substr(Start, Size);
      Class.clear();
      Result.push_back({ (INT)Start, (INT)Size,
			 IsPlainCode(Code) ? Decoded(Code) : ReadName(Code) });
      continue;
    }
    // All tags up to the next text, with the ends of lines between them.
    std::string Text;
    bool InWord = true, Power = false;
    const char* Between = nullptr; // the parts of a class
    size_t End = Start, Last = x;
    for (size_t y = x; y < Parts.size(); y++) {
      if (IsBlank(Parts[y])) continue;
      if (Parts[y].Kind != PART::MARKUP) break;
      if (y > Last + 1) InWord = false;
      Last = y;
      const size_t At = Parts[y].Range.first;
      End = Parts[y].Range.second;
      const bool Closes = Xml.compare(At, 2, "</") == 0;
      const size_t First = At + (Closes ? 2 : 1);
      const std::string Name =
	Xml.substr(First, Xml.find_first_of(" \t\r\n/>", First) - First);
      Tag = Name;
      if (Name == "classification-national" || Name == "classification-ipc" ||
	  Name.compare(0, 3, "B51") == 0 || Name.compare(0, 3, "B52") == 0)
	List = Closes ? "" : Name;
      if (Name == "publication-reference" || Name == "B110") InNumber = !Closes;
      if (IsPower(Name)) Power = !Closes;
      else if (!IsInWord(Name)) InWord = false;
      if (!Closes && (Name == "class" || Name == "subclass")) Between = "";
      if (!Closes && Name == "subgroup") Between = "/";
    }
    const bool Letter = End < Xml.size() && isalnum((UCHR)Xml[End]);
    if (Between) Text = Between;
    else if (!InWord) Text = " ";
    else if (Power) Text = "^";
    // "m<sup>2</sup>K" is not "m2K".
    else if (Letter && Xml.compare(End - 1, 1, ">") == 0 &&
	     (Xml.compare(Start, 5, "</sup") == 0 ||
	      Xml.compare(Start, 4, "</SP") == 0)) Text = " ";
    // A class can be longer with its "/" than it was, but not with the tag.
    if (!Class.empty()) {
      Start = ClassStart;
      Text = Class + " ";
      Class.clear();
    }
    Result.push_back({ (INT)Start, (INT)(End - Start), Text });
    x = Last;
  }
  return Result;
}


void
USPTO::ReplaceWithSpace(PCHR Data, INT Length) {
  const std::string Text((const char*)Data, (size_t)Length);
  if (!GREENBOOK::IsPatent(Text)) {
    XMLNORM::ReplaceWithSpace(Data, Length);
    return;
  }
  size_t Last = 0;
  for (const GREENBOOK::ENTRY& Entry : GREENBOOK::Read(Text)) {
    memset(Data + Last, ' ', Entry.Start - Last);
    Last = Entry.End;
    for (const GREENBOOK::PIECE& Piece : GREENBOOK::FindPieces(Text, Entry))
      memset(Data + Piece.Start, ' ', Piece.End - Piece.Start);
  }
  DOCTYPE::ReplaceWithSpace(Data, Length);
}


void
USPTO::FindEscapes(const CHR* Text, const INT Length,
		   std::vector<TEXTESCAPE>* Escapes) {
  const std::string All((const char*)Text, (size_t)Length);
  const std::vector<TEXTESCAPE> Found =
    GREENBOOK::IsPatent(All) ? GREENBOOK::FindCodes(All) : FindCodes(All);
  Escapes->insert(Escapes->end(), Found.begin(), Found.end());
}


std::string
USPTO::Plain(const std::string& Xml, const bool Book) const {
  std::string Text, Result;
  size_t Next = 0;
  // What is no XML is from an older patent.
  for (const TEXTESCAPE& Code :
       Book ? GREENBOOK::FindCodes(Xml, true) : FindCodes(Xml)) {
    Text.append(Xml, Next, (size_t)Code.Start - Next);
    Text += Code.Text;
    Next = (size_t)(Code.Start + Code.Length);
  }
  Text.append(Xml, std::min(Next, Xml.size()), std::string::npos);
  for (const char c : Text) {
    const bool Blank = strchr(" \t\r\n", c) != nullptr;
    if (!Blank) Result += c;
    else if (!Result.empty() && Result.back() != ' ') Result += ' ';
  }
  if (!Result.empty() && Result.back() == ' ') Result.pop_back();
  return Result;
}


std::string
USPTO::Number(const std::string& Digits) {
  // Published applications have 11 digits, and the first ones are the year.
  if (Digits.size() == 11 &&
      Digits.find_first_not_of("0123456789") == std::string::npos)
    return Digits.substr(0, 4) + "/" + Digits.substr(4);
  // "0D990004" is the design D990,004.
  const size_t Zeros = std::min(Digits.find_first_not_of('0'), Digits.size());
  std::string Result, Rest = Digits.substr(Zeros);
  while (!Rest.empty() && !isdigit((UCHR)Rest[0])) {
    Result += Rest[0];
    Rest.erase(0, 1);
  }
  Rest.erase(0, std::min(Rest.find_first_not_of('0'), Rest.size()));
  // Others, such as "2003/0123456", are written already.
  if (Rest.size() > 8 || Rest.find_first_not_of("0123456789") != std::string::npos)
    return Digits;
  for (size_t x = Rest.size(); x > 3; ) Rest.insert(x -= 3, ",");
  return Result + Rest;
}


std::string
USPTO::FindTitle(const std::vector<VALUE>& Values) const {
  std::string Patent, Title;
  for (const VALUE& Value : Values) {
    if (Value.Name == "PN" && Patent.empty()) Patent = Number(Value.Text);
    if (Value.Name == "TTL" && Title.empty()) Title = Value.Text;
  }
  return Patent.empty() ? Title : "(" + Patent + ") " + Title;
}


// ----------------------------------------------------------- USPTO::TREE

class USPTO::TREE : public PARSER {
public:
  /// An element with what is in it, or a piece of text, which has no name.
  struct NODE {
    std::string Name, Text;
    std::map<std::string, std::string> Attributes;
    std::vector<NODE> Children;

    /// The first element with one of these names in this one, or null.
    const NODE* Find(const std::set<std::string>& Names) const {
      for (const NODE& Child : Children) {
	if (Names.count(Child.Name) > 0) return &Child;
	if (const NODE* Found = Child.Find(Names)) return Found;
      }
      return nullptr;
    }
    /// All of them, but none in another one.
    void FindAll(const std::set<std::string>& Names,
		 std::vector<const NODE*>* Found) const {
      for (const NODE& Child : Children) {
	if (Names.count(Child.Name) > 0) Found->push_back(&Child);
	else Child.FindAll(Names, Found);
      }
    }
    /// All the text in it, with its blanks.
    std::string GetWritten() const {
      std::string Result = Text;
      for (const NODE& Child : Children) Result += Child.GetWritten();
      return Result;
    }
    /// All the text in it, on one line.
    std::string GetText() const {
      std::string All, Result;
      AddText(&All);
      for (const char c : All) {
	if (!strchr(" \t\r\n", c)) Result += c;
	else if (!Result.empty() && Result.back() != ' ') Result += ' ';
      }
      if (!Result.empty() && Result.back() == ' ') Result.pop_back();
      return Result;
    }
    /// The text of the first element with one of these names.
    std::string GetText(const std::set<std::string>& Names) const {
      const NODE* const Found = Find(Names);
      return Found ? Found->GetText() : "";
    }

  private:
    void AddText(std::string* All) const {
      *All += Text;
      for (const NODE& Child : Children) Child.AddText(All);
      if (!Name.empty() && !IsInWord(Name) && !IsPower(Name)) *All += ' ';
    }
  };

  /// Reads the XML of a patent. If there is an error in it, that is all until there.
  /// One until 2001 becomes a tree with the same names.
  explicit TREE(const std::string& Xml) {
    if (GREENBOOK::IsPatent(Xml)) {
      ReadBook(Xml);
      return;
    }
    std::string Error;
    Stack.push_back(&Root);
    Read(Prolog + Xml, &Error);
  }
  NODE Root;			// the patent is in it

private:
  void Start(const NAME& Name, const ATTRIBUTES& Attributes) override {
    NODE New;
    New.Name = Name.Local;
    for (const auto& Attribute : Attributes)
      New.Attributes[Attribute.first.Local] = Attribute.second;
    Stack.back()->Children.push_back(New);
    // Nothing is added to an element before the one in it has ended.
    Stack.push_back(&Stack.back()->Children.back());
  }
  void End() override { Stack.pop_back(); }
  void Add(const char* Value, const size_t Length) override {
    std::vector<NODE>& Children = Stack.back()->Children;
    if (Children.empty() || !Children.back().Name.empty())
      Children.push_back(NODE());
    Children.back().Text.append(Value, Length);
  }

  /// Reads a patent until 2001.
  void ReadBook(const std::string& Text);
  /// An element with one entry of such a patent in it.
  static NODE MakeNode(const std::string& Name, const std::string& Text,
		       const GREENBOOK::ENTRY& Entry);
  /// An element with this text in it.
  static NODE MakeNode(const std::string& Name, const std::string& Text) {
    NODE Result, Inside;
    Result.Name = Name;
    Inside.Text = Text;
    Result.Children.push_back(Inside);
    return Result;
  }

  std::vector<NODE*> Stack;
};


USPTO::TREE::NODE
USPTO::TREE::MakeNode(const std::string& Name, const std::string& Text,
		      const GREENBOOK::ENTRY& Entry) {
  NODE Result, High;		// what is above or below the line
  Result.Name = Name;
  auto Add = [&](const std::string& New) {
    NODE Piece;
    Piece.Text = New;
    (High.Name.empty() ? Result : High).Children.push_back(Piece);
  };
  size_t Next = Entry.Start;
  for (const GREENBOOK::PIECE& Piece : GREENBOOK::FindPieces(Text, Entry)) {
    Add(Text.substr(Next, Piece.Start - Next));
    Next = Piece.End;
    if (Piece.Kind == GREENBOOK::PIECE::SIGN) {
      Add(Piece.Text);
      continue;
    }
    if (!High.Name.empty()) Result.Children.push_back(High);
    High = NODE();
    if (Piece.Kind == GREENBOOK::PIECE::LOW) High.Name = "sub";
    if (Piece.Kind == GREENBOOK::PIECE::HIGH) High.Name = "sup";
  }
  Add(Text.substr(Next, Entry.End - Next));
  return Result;
}


void
USPTO::TREE::ReadBook(const std::string& Text) {
  NODE Patent, Number, Filed, Abstract, Description, Claims;
  Number.Name = "publication-reference";
  Filed.Name = "application-reference";
  Abstract.Name = "abstract";
  Description.Name = "description";
  Claims.Name = "claims";
  Patent.Name = "us-patent-grant";
  std::string Series;
  // Whoever or whatever the last entries were about.
  NODE Item, Classes, Claim;
  bool IsDesign = false;
  auto Finish = [&]() {
    if (!Item.Name.empty()) Patent.Children.push_back(Item);
    Item = NODE();
    if (!Claim.Name.empty()) Claims.Children.push_back(Claim);
    Claim = NODE();
  };
  // A name is "Linden; Ada" if it is that of a person.
  auto AddPerson = [&](NODE* Party, const std::string& Name) {
    const size_t Sign = Name.find(';');
    if (Sign == std::string::npos) {
      Party->Children.push_back(MakeNode("orgname", Name));
    } else {
      Party->Children.push_back(MakeNode("last-name", Name.substr(0, Sign)));
      Party->Children.push_back(MakeNode("first-name", Name.substr(Sign + 1)));
    }
  };
  // Whether a claim is about another one, as in "the cup of claim 1".
  auto Refers = [](const std::string& Words) {
    for (size_t At = 0; (At = Words.find("claim", At)) != std::string::npos; ) {
      At += 5;
      if (At < Words.size() && Words[At] == 's') At++;
      At = std::min(Words.find_first_not_of(" \t\r\n", At), Words.size());
      if (At < Words.size() && isdigit((UCHR)Words[At])) return true;
    }
    return false;
  };

  for (const GREENBOOK::ENTRY& Entry : GREENBOOK::Read(Text)) {
    const std::string& Section = Entry.Section;
    const std::string& Name = Entry.Name;
    const std::string Written = Text.substr(Entry.Start, Entry.End - Entry.Start);
    const bool IsText = Name.compare(0, 2, "PA") == 0;
    if (Section == "PATN") {
      if (Name == "WKU") {
	const std::string Digits = GREENBOOK::Number(Written);
	IsDesign = Digits[0] == 'D';
	Number.Children.push_back(MakeNode("doc-number", Digits));
      } else if (Name == "ISD") {
	Number.Children.push_back(MakeNode("date", Written));
      } else if (Name == "SRC") {
	Series = Written;
      } else if (Name == "APN") {
	Filed.Children.push_back(
	  MakeNode("doc-number", GREENBOOK::Application(Written, Series)));
      } else if (Name == "APD") {
	Filed.Children.push_back(MakeNode("date", Written));
      } else if (Name == "TTL") {
	Patent.Children.push_back(MakeNode("invention-title", Text, Entry));
      } else if (Name == "EXP") {
	NODE Party;
	Party.Name = "primary-examiner";
	AddPerson(&Party, Written);
	Patent.Children.push_back(Party);
      }
    } else if (Section == "INVT" || Section == "ASSG" || Section == "UREF" ||
	       Section == "FREF") {
      // The first entry of each one.
      if (Name == "NAM" || Name == "PNO") {
	if (Section[1] != 'R' || Name == "PNO") Finish();
	if (Item.Name.empty())
	  Item.Name = Section == "INVT" ? "inventor" :
	    Section == "ASSG" ? "assignee" : "patcit";
      }
      if (Item.Name.empty()) continue;
      if (Name == "PNO") Item.Children.push_back(MakeNode("doc-number", Written));
      else if (Name == "ISD") Item.Children.push_back(MakeNode("date", Written));
      else if (Name == "NAM" && Item.Name == "patcit")
	Item.Children.push_back(MakeNode("name", Written));
      else if (Name == "NAM") AddPerson(&Item, Written);
      else if (Name == "CTY") Item.Children.push_back(MakeNode("city", Written));
      else if (Name == "STA") Item.Children.push_back(MakeNode("state", Written));
      else if (Name == "CNT") {
	NODE Address;
	Address.Name = "address";
	Address.Children.push_back(MakeNode("country", Written.substr(0, 2)));
	Item.Children.push_back(Address);
      }
    } else if (Section == "CLAS") {
      if (Name == "OCL" || Name == "XCL" || (Name == "ICL" && !IsDesign)) {
	NODE List;
	List.Name = Name == "ICL" ? "classification-ipc" : "classification-national";
	List.Children.push_back(MakeNode("main-classification", Written));
	Classes.Children.push_back(List);
      }
    } else if (Section == "OREF") {
      if (IsText) {
	Finish();
	Patent.Children.push_back(MakeNode("othercit", Text, Entry));
      }
    } else if (Section == "ABST") {
      if (IsText) Abstract.Children.push_back(MakeNode("p", Text, Entry));
    } else if (Section == "CLMS" || Section == "DCLM") {
      if (Name == "NUM" || (Section == "DCLM" && IsText)) Finish();
      if (Claim.Name.empty() && (Name == "NUM" || IsText)) Claim.Name = "claim";
      if (IsText || Name == "TBL" || Name == "EQU") {
	const bool First = Claim.Children.empty();
	Claim.Name = "claim";
	Claim.Children.push_back(MakeNode(Name == "TBL" ? "pre" :
					  First ? "claim-text" : "CLMSTEP",
					  Text, Entry));
	if (Refers(Written)) Claim.Children.push_back(MakeNode("claim-ref", ""));
      }
    } else if (Section == "PARN" || Section == "GOVT" || Section == "BSUM" ||
	       Section == "DRWD" || Section == "DETD") {
      if (Name == "PAC" || IsText || Name == "TBL" || Name == "EQU")
	Description.Children.push_back(
	  MakeNode(Name == "PAC" ? "heading" : Name == "TBL" ? "pre" : "p",
		   Text, Entry));
    }
  }
  Finish();
  Classes.Name = "us-bibliographic-data-grant";
  for (const NODE& Child : { Number, Filed, Classes, Abstract, Description, Claims })
    Patent.Children.push_back(Child);
  Root.Children.push_back(Patent);
}


// ----------------------------------------------------------- USPTO::PAGE

class USPTO::PAGE {
public:
  /// The parts of a page. Each has a name as an element set.
  typedef std::set<std::string> PARTS;

  /// Prepares to write HTML or text.
  explicit PAGE(const bool IsHtml)
    : Html(IsHtml), Line(0), Step(0), InClaim(false) {}
  /// These parts of a patent.
  std::string Write(const TREE::NODE& Patent, const PARTS& Parts);
  /// The parts that an element set such as "F" or "FRO,CLM" stands for. None if
  /// something else is in it.
  static PARTS PartsOf(const std::string& ElementSet);

private:
  typedef TREE::NODE NODE;
  /// Somebody who is named, and where from.
  static std::string PersonOf(const NODE& Party);
  /// A date such as 20260428 as people write it. There can be no day.
  static std::string DateOf(const std::string& Digits);
  /// Adds tags, if this is HTML.
  void Tag(const std::string& Text) { if (Html) Out += Text; }
  /// Adds text.
  void Say(const std::string& Text);
  /// Ends the line, or, if Lines is 2, the paragraph. Not in HTML.
  void Break(const size_t Lines) { Line = std::max(Line, Lines); }
  /// A heading.
  void Head(const std::string& Text);
  /// A line of the table at the start, unless there is nothing to say.
  void Detail(const std::string& Name, const std::vector<std::string>& Values,
	      const char* Between);
  /// What is in an element of the text.
  void Inside(const NODE& Node) {
    for (const NODE& Child : Node.Children) Body(Child);
  }
  /// An element of the text.
  void Body(const NODE& Node);
  /// The same, between two tags of HTML.
  void Wrap(const NODE& Node, const std::string& HtmlTag, const size_t Lines);
  /// A table. It can have several parts with other columns, such as its head.
  void Table(const NODE& Node);
  /// The number and the title, and who has made it, when, and so on.
  void Front(const NODE& Patent);
  /// The patents and papers that it refers to.
  void Cited(const NODE& Patent);

  const bool Html;
  std::string Out;
  size_t Line;			// ends that are due before the next text
  size_t Step;			// how far to indent a line, in text
  bool InClaim;			// the next <claim-text> is a step in it
  bool InTable = false;		// blanks and ends of lines count
  size_t Margin = 0;		// blanks to leave out in this line of a table
};


void
USPTO::PAGE::Say(const std::string& Text) {
  if (InTable) {
    if (!Html && Line > 0 && !Out.empty()) Out += "\n\n";
    Line = 0;
    std::string Drawn;
    for (const char c : Text) {
      // The first line has a name in front instead of these blanks.
      if (c == '\r') continue;
      if (c == ' ' && Margin > 0) {
	Margin--;
	continue;
      }
      Margin = (c == '\n') ? 5 : 0;
      Drawn += c;
    }
    Out += Html ? Shown(Drawn, true) : Drawn;
    return;
  }
  if (Html) {
    Out += Shown(Text, true);
    return;
  }
  for (const char c : Text) {
    if (strchr(" \t\r\n", c)) {
      if (Line == 0 && !Out.empty() && Out.back() != ' ' && Out.back() != '\n')
	Out += ' ';
      continue;
    }
    if (Line > 0) {
      while (!Out.empty() && Out.back() == ' ') Out.pop_back();
      size_t Ends = 0;
      while (Ends < Out.size() && Out[Out.size()-1-Ends] == '\n') Ends++;
      if (!Out.empty() && Ends < Line) Out.append(Line - Ends, '\n');
      Out.append(2 * Step, ' ');
      Line = 0;
    }
    Out += c;
  }
}


void
USPTO::PAGE::Head(const std::string& Text) {
  Break(2);
  Tag("<h2>");
  Say(Text);
  Tag("</h2>\n");
  Break(2);
}


std::string
USPTO::PAGE::DateOf(const std::string& Digits) {
  static const char* const Months[] = {
    "January", "February", "March", "April", "May", "June", "July", "August",
    "September", "October", "November", "December"
  };
  if (Digits.size() != 8) return Digits;
  const int Month = atoi(Digits.substr(4, 2).c_str());
  const int Day = atoi(Digits.substr(6).c_str());
  if (Month < 1 || Month > 12) return Digits.substr(0, 4);
  return std::string(Months[Month-1]) + " " +
    (Day > 0 ? std::to_string(Day) + ", " : "") + Digits.substr(0, 4);
}


std::string
USPTO::PAGE::PersonOf(const NODE& Party) {
  std::string Result = Party.GetText({ "orgname", "ONM" });
  if (Result.empty())
    for (const std::set<std::string>& Part :
	 { std::set<std::string>{ "first-name", "FNM" }, { "middle-name", "MNM" },
	   { "last-name", "SNM", "name" }, { "suffix", "SFX" } }) {
      const std::string Name = Party.GetText(Part);
      if (!Name.empty()) Result += (Result.empty() ? "" : " ") + Name;
    }
  std::string Where = Party.GetText({ "city", "CITY" });
  std::string Land = Party.GetText({ "state", "STATE" });
  const NODE* const Address = Party.Find({ "address", "ADR" });
  if (Land.empty() && Address) Land = Address->GetText({ "country", "CTRY" });
  if (Land == "unknown") Land.clear();
  if (!Where.empty() && !Land.empty()) Where += ", ";
  Where += Land;
  return Result + (Result.empty() || Where.empty() ? "" : " (" + Where + ")");
}


void
USPTO::PAGE::Detail(const std::string& Name,
		    const std::vector<std::string>& Values, const char* Between) {
  std::vector<std::string> Good;
  for (const std::string& Value : Values)
    if (!Value.empty() &&
	std::find(Good.begin(), Good.end(), Value) == Good.end())
      Good.push_back(Value);
  if (Good.empty()) return;
  Break(1);
  Tag("<dt>");
  Say(Name + (Html ? "" : ":"));
  Tag("</dt><dd>");
  Say(" ");
  for (size_t x = 0; x < Good.size(); x++) Say((x ? Between : "") + Good[x]);
  Tag("</dd>\n");
}


void
USPTO::PAGE::Wrap(const NODE& Node, const std::string& HtmlTag,
		  const size_t Lines) {
  if (Lines > 0) Break(Lines);
  Tag("<" + HtmlTag + ">");
  Inside(Node);
  Tag("</" + HtmlTag.substr(0, HtmlTag.find(' ')) + ">");
  if (Lines > 0) {
    Tag("\n");
    Break(Lines);
  }
}


void
USPTO::PAGE::Table(const NODE& Node) {
  // Where the columns of each part begin and end, in points. The names of the
  // columns are only those of their part.
  struct PLACE {
    const NODE* Group;
    std::map<std::string, size_t> Names;
    std::vector<int> Edges;
  };
  std::vector<PLACE> Places;
  std::vector<const NODE*> Found;
  if (Node.Name == "tgroup") Found.push_back(&Node);
  else Node.FindAll({ "tgroup" }, &Found);
  auto Get = [](const NODE& From, const char* Name) {
    const auto Value = From.Attributes.find(Name);
    return Value == From.Attributes.end() ? std::string() : Value->second;
  };
  for (const NODE* Group : Found) {
    PLACE Place{ Group, {}, { 0 } };
    std::vector<const NODE*> Columns;
    Group->FindAll({ "colspec" }, &Columns);
    for (const NODE* Column : Columns) {
      Place.Names.insert({ Get(*Column, "colname"), Place.Names.size() });
      const int Width = atoi(Get(*Column, "colwidth").c_str());
      Place.Edges.push_back(Place.Edges.back() +
			    (Width > 2 && Width < 10000 ? Width : 50));
    }
    Places.push_back(Place);
  }
  // Each edge is one of the whole table. Two that are this near are the same.
  std::set<int> All, Edges;
  for (const PLACE& Place : Places) All.insert(Place.Edges.begin(), Place.Edges.end());
  for (const int Edge : All)
    if (Edges.empty() || Edge > *Edges.rbegin() + 2) Edges.insert(Edge);
  auto IndexOf = [&](const int Edge) {
    return (int)std::distance(Edges.begin(), Edges.upper_bound(Edge)) - 1;
  };

  Break(2);
  Tag("<div class=\"table\"><table>\n");
  bool HasLine = false;		// above the next row
  std::map<size_t, int> Taken;	// rows that a cell from above still has, by column
  for (const PLACE& Place : Places) {
    Taken.clear();
    for (const NODE& Part : Place.Group->Children) {
      if (Part.Name != "thead" && Part.Name != "tbody") continue;
      const std::string Cell = (Part.Name == "thead") ? "th" : "td";
      for (const NODE& Row : Part.Children) {
	if (Row.Name != "row") continue;
	// An empty row is there for its line.
	if (Row.GetText().empty() && !Row.Find({ "img", "math" }) && Taken.empty()) {
	  HasLine = true;
	  continue;
	}
	Break(1);
	Tag(HasLine ? "<tr class=\"line\">" : "<tr>");
	HasLine = false;
	size_t Column = 0;
	const std::map<size_t, int> Above = Taken;
	const size_t Count = Place.Edges.size() - 1;
	auto Span = [&](const size_t From, const size_t To) {
	  const int Width = IndexOf(Place.Edges[std::min(To, Count)]) -
	    IndexOf(Place.Edges[std::min(From, Count)]);
	  return Width > 1 ? " colspan=\"" + std::to_string(Width) + "\"" : "";
	};
	bool First = true;
	for (const NODE& Entry : Row.Children) {
	  if (Entry.Name != "entry") continue;
	  auto From = Place.Names.find(Get(Entry, "namest"));
	  if (From == Place.Names.end()) From = Place.Names.find(Get(Entry, "colname"));
	  const auto To = Place.Names.find(Get(Entry, "nameend"));
	  // Columns without an entry before this one.
	  while (Above.count(Column) > 0 ||
		 (From != Place.Names.end() && Column < From->second)) {
	    if (Above.count(Column) == 0) Tag("<td" + Span(Column, Column + 1) + "></td>");
	    Column++;
	  }
	  size_t End = Column + 1;
	  if (To != Place.Names.end()) End = std::max(End, To->second + 1);
	  std::string Attributes = Span(Column, End);
	  if (End > Column + 1) Attributes += " class=\"wide\"";
	  const int Rows = atoi(Get(Entry, "morerows").c_str());
	  if (Rows > 0 && Rows < 1000) {
	    Attributes += " rowspan=\"" + std::to_string(Rows + 1) + "\"";
	    for (size_t x = Column; x < End; x++) Taken[x] = Rows + 1;
	  }
	  Column = End;
	  if (!Html && !First) Say(" | ");
	  First = false;
	  Tag("<" + Cell + Attributes + ">");
	  Inside(Entry);
	  Tag("</" + Cell + ">");
	}
	for (auto Next = Taken.begin(); Next != Taken.end(); )
	  if (--Next->second <= 0) Next = Taken.erase(Next);
	  else Next++;
	Tag("</tr>\n");
      }
    }
  }
  Tag("</table></div>\n");
  Break(2);
}


void
USPTO::PAGE::Body(const NODE& Node) {
  // Elements that HTML has too, or something like them.
  static const std::map<std::string, const char*> Letters = {
    { "b", "b" }, { "BOLD", "b" }, { "i", "i" }, { "ITALIC", "i" }, { "u", "u" },
    { "ULINE", "u" }, { "sub", "sub" }, { "SB", "sub" }, { "sub2", "sub" },
    { "SB2", "sub" }, { "sup", "sup" }, { "SP", "sup" }, { "sup2", "sup" },
    { "SP2", "sup" }
  };
  // Browsers show formulas in MathML.
  static const std::set<std::string> Formula = {
    "math", "mrow", "mi", "mo", "mn", "mtext", "msub", "msup", "msubsup", "mfrac",
    "msqrt", "mroot", "mover", "munder", "munderover", "mtable", "mtr", "mtd",
    "mspace", "mstyle"
  };
  const std::string& Name = Node.Name;
  const auto Letter = Letters.find(Name);
  if (Name.empty()) {
    Say(Node.Text);
  } else if (Letter != Letters.end()) {
    if (!Html && IsPower(Name)) Say("^");
    Wrap(Node, Letter->second, 0);
  } else if (Name == "p" || Name == "PARA") {
    Wrap(Node, "p", 2);
  } else if (Name == "heading" || Name == "H") {
    Wrap(Node, "h3", 2);
  } else if (Name == "claim" || Name == "CLM") {
    // One that refers to another one is only a special case of that.
    const bool Depends = Node.Find({ "claim-ref", "CLREF" }) != nullptr;
    Wrap(Node, Depends ? "div class=\"claim depends\"" : "div class=\"claim\"", 2);
  } else if (Name == "CLMSTEP" || (Name == "claim-text" && InClaim)) {
    Step++;
    Wrap(Node, "div class=\"step\"", 1);
    Step--;
  } else if (Name == "claim-text") {
    InClaim = true;
    Inside(Node);
    InClaim = false;
  } else if (Name == "ul" || Name == "ol" || Name == "UL" || Name == "OL") {
    Wrap(Node, "ul", 1);
  } else if (Name == "li" || Name == "LI") {
    Break(1);
    if (!Html) Say("- ");
    Wrap(Node, "li", 0);
    Break(1);
  } else if (Name == "pre") {
    // A table that was drawn with blanks and lines.
    Break(2);
    Tag("<pre>");
    InTable = true;
    Margin = 0;
    Inside(Node);
    InTable = false;
    Tag("</pre>\n");
    Break(2);
  } else if (Name == "br") {
    Tag("<br>");
    Break(1);
  } else if (Name == "tgroup" ||
	     (Name == "table" && Node.Find({ "tgroup" }))) {
    if (const NODE* const Title = Node.Find({ "title" })) Wrap(*Title, "p", 2);
    Table(Node);
  } else if (Name == "img" || Name == "EMI") {
    Tag("<span class=\"picture\">");
    Say("[picture]");
    Tag("</span>");
  } else if ((Name == "maths" || Name == "MATH-US") && Node.Find({ "math" })) {
    // Without the picture of the same formula.
    std::vector<const NODE*> Found;
    Node.FindAll({ "math" }, &Found);
    for (const NODE* Math : Found) {
      Break(1);
      Tag("<div class=\"formula\">");
      Body(*Math);
      Tag("</div>\n");
      Break(1);
    }
  } else if (Formula.count(Name) > 0) {
    Wrap(Node, Name, 0);
    if (!Html) Say(" ");
  } else {
    Inside(Node);
  }
}


void
USPTO::PAGE::Cited(const NODE& Patent) {
  std::vector<const NODE*> Patents, Papers;
  Patent.FindAll({ "patcit", "PCIT" }, &Patents);
  Patent.FindAll({ "othercit", "NCIT" }, &Papers);
  if (Patents.empty() && Papers.empty()) return;
  Tag("<details><summary>");
  Head("Cited documents (" + std::to_string(Patents.size() + Papers.size()) + ")");
  Tag("</summary><ul>");
  auto AddLine = [&](const std::string& Text) {
    Break(1);
    Tag("<li>");
    Say((Html ? "" : "- ") + Text);
    Tag("</li>\n");
  };
  for (const NODE* Entry : Patents) {
    std::string Land = Entry->GetText({ "country", "CTRY" });
    if (Land.empty()) Land = "US";
    const std::string Digits = Entry->GetText({ "doc-number", "DNUM" });
    std::string Text = Land + " " + (Land == "US" ? Number(Digits) : Digits);
    for (const std::set<std::string>& Part :
	 { std::set<std::string>{ "kind", "KIND" }, { "name", "SNM" } }) {
      const std::string Value = Entry->GetText(Part);
      if (!Value.empty()) Text += (Part.count("kind") ? " " : ", ") + Value;
    }
    const std::string Date = DateOf(Entry->GetText({ "date", "DATE" }));
    AddLine(Text + (Date.empty() ? "" : ", " + Date));
  }
  for (const NODE* Entry : Papers) AddLine(Entry->GetText());
  Tag("</ul></details>\n");
}


void
USPTO::PAGE::Front(const NODE& Patent) {
  auto All = [&](const std::set<std::string>& Names) {
    std::vector<const NODE*> Found;
    Patent.FindAll(Names, &Found);
    return Found;
  };
  auto People = [&](const std::set<std::string>& Names) {
    std::vector<std::string> Result;
    for (const NODE* Party : All(Names)) Result.push_back(PersonOf(*Party));
    return Result;
  };
  // Those that are classes of this patent, not where somebody has looked.
  auto Classes = [&](const std::set<std::string>& Lists, const char* Element) {
    std::vector<std::string> Result;
    for (const NODE* List : All(Lists)) {
      std::vector<const NODE*> Found;
      List->FindAll({ Element }, &Found);
      for (const NODE* Class : Found)
	Result.push_back(Class->GetText({ "section" }) + Class->GetText({ "class" }) +
			 Class->GetText({ "subclass" }) + " " +
			 Class->GetText({ "main-group" }) + "/" +
			 Class->GetText({ "subgroup" }));
    }
    return Result;
  };
  const NODE Empty;
  auto First = [&](const std::set<std::string>& Names) -> const NODE& {
    const NODE* const Found = Patent.Find(Names);
    return Found ? *Found : Empty;
  };

  const NODE& Grant = First({ "publication-reference", "B100" });
  const NODE& Filed = First({ "application-reference", "B200" });
  const std::string Kind = Grant.GetText({ "kind", "B130" });
  Tag("<div>");
  Say("United States Patent " +
      std::string(Patent.Find({ "us-patent-application" }) ? "Application " : "") +
      Number(Grant.GetText({ "doc-number", "B110" })) + " " + Kind);
  Tag("</div>\n<h1>");
  Break(1);
  // <B540> has only the title in it.
  Inside(First({ "invention-title", "B540" }));
  Tag("</h1>\n<dl>\n");
  Break(2);
  Detail(Patent.Find({ "us-patent-application" }) ? "Published" : "Granted",
	 { DateOf(Grant.GetText({ "date", "B140" })) }, "");
  Detail("Filed", { DateOf(Filed.GetText({ "date", "B220" })) }, "");
  Detail("Application", { Filed.GetText({ "doc-number", "B210" }) }, "");
  std::vector<std::string> Inventors =
    People({ "inventor", "deceased-inventor", "B721" });
  std::vector<std::string> Applicants = People({ "applicant", "us-applicant" });
  if (Inventors.empty()) Inventors.swap(Applicants);
  Detail(Inventors.size() > 1 ? "Inventors" : "Inventor", Inventors, "; ");
  const std::vector<std::string> Owners = People({ "assignee", "B731" });
  Detail("Assignee", Owners, "; ");
  for (const std::vector<std::string>& Others : { Inventors, Owners })
    for (const std::string& Other : Others)
      Applicants.erase(std::remove(Applicants.begin(), Applicants.end(), Other),
		       Applicants.end());
  Detail("Applicant", Applicants, "; ");
  Detail("Classes (CPC)", Classes({ "classifications-cpc" }, "classification-cpc"),
	 ", ");
  std::vector<std::string> UsClasses;
  for (const NODE* About : All({ "us-bibliographic-data-grant",
				 "us-bibliographic-data-application", "B500" }))
    for (const NODE& List : About->Children)
      if (List.Name == "classification-national" || List.Name == "B520")
	for (const NODE& Child : List.Children)
	  if (Child.Name == "main-classification" || Child.Name == "B521" ||
	      Child.Name == "further-classification" || Child.Name == "B522")
	    UsClasses.push_back(GREENBOOK::UsClass(Child.GetWritten()));
  Detail("Classes (US)", UsClasses, ", ");
  std::vector<std::string> Known =
    Classes({ "classifications-ipcr" }, "classification-ipcr");
  for (const NODE* List : All({ "classification-ipc", "B510" }))
    for (const NODE& Child : List->Children)
      if (Child.Name == "main-classification" || Child.Name == "B511" ||
	  Child.Name == "further-classification" || Child.Name == "B512")
	Known.push_back(GREENBOOK::WorldClass(Child.GetWritten()));
  Detail("International", Known, ", ");
  Detail("Examiner", People({ "primary-examiner", "B746" }), "; ");
  Tag("</dl>\n");
}


USPTO::PAGE::PARTS
USPTO::PAGE::PartsOf(const std::string& ElementSet) {
  // The names are those of the document type USPAT, and more. "OF" was there to
  // show no marks on the words that were found.
  static const PARTS Whole = { "COMPACT", "AB", "CLM", "DES", "CIT" };
  static const std::map<std::string, PARTS> Names = {
    { "F", Whole }, { "OF", Whole }, { "FT", Whole }, { "FRO", { "COMPACT", "AB" } },
    { "COMPACT", { "COMPACT" } }, { "AB", { "AB" } }, { "CLM", { "CLM" } },
    { "DES", { "DES" } }, { "CIT", { "CIT" } }
  };
  PARTS Result;
  for (size_t At = 0; At <= ElementSet.size(); ) {
    const size_t End = std::min(ElementSet.find(',', At), ElementSet.size());
    const auto Found = Names.find(ElementSet.substr(At, End - At));
    if (Found == Names.end()) return PARTS();
    Result.insert(Found->second.begin(), Found->second.end());
    At = End + 1;
  }
  return Result;
}


std::string
USPTO::PAGE::Write(const NODE& Patent, const PARTS& Parts) {
  Tag("<style>\n"
      ".uspto{line-height:1.5;max-width:48em}\n"
      ".uspto h1{font-size:1.5em;line-height:1.25;margin:.1em 0 .8em}\n"
      ".uspto h2{font-size:1.15em;margin:1.8em 0 .6em;padding-bottom:.25em;"
      "border-bottom:1px solid #b98a2f}\n"
      ".uspto h3{font-size:1em;margin:1.6em 0 .4em}\n"
      ".uspto dl{display:grid;grid-template-columns:minmax(6em,9em) 1fr;"
      "gap:.3em 1em;margin:0}\n"
      ".uspto dt{color:#5a6b70}\n.uspto dd{margin:0}\n"
      ".uspto .claim{margin:.9em 0}\n"
      ".uspto .depends{border-left:3px solid #e4c88a;margin:.5em 0 .5em .8em;"
      "padding-left:.8em}\n"
      ".uspto .step{padding-left:1.4em}\n"
      ".uspto .table{overflow-x:auto}\n"
      ".uspto table{border-collapse:collapse;font-size:.9em}\n"
      ".uspto td,.uspto th{padding:.15em .7em .15em 0;text-align:left;"
      "vertical-align:top}\n"
      ".uspto .line>*{border-top:1px solid #b9c4c6}\n"
      ".uspto .wide{text-align:center}\n"
      ".uspto pre{overflow-x:auto;font-size:.85em}\n"
      ".uspto .picture{color:#5a6b70}\n"
      ".uspto .formula{margin:.8em 0;overflow-x:auto}\n"
      ".uspto summary h2{display:inline-block;margin-bottom:.3em}\n"
      "</style>\n<div class=\"uspto\">\n");
  if (Parts.count("COMPACT") > 0) Front(Patent);
  static const struct {
    const char *Part, *Title;
    std::set<std::string> Names;
  } Texts[] = {
    { "AB", "Abstract", { "abstract", "SDOAB" } },
    { "CLM", "Claims", { "claims", "SDOCL" } },
    { "DES", "Description", { "description", "SDODE" } }
  };
  for (const auto& Text : Texts) {
    if (Parts.count(Text.Part) == 0) continue;
    const NODE* const Found = Patent.Find(Text.Names);
    if (!Found || Found->Children.empty()) continue;
    Head(Text.Title);
    Inside(*Found);
  }
  if (Parts.count("CIT") > 0) Cited(Patent);
  Tag("</div>\n");
  if (!Html) Out += '\n';
  return Out;
}


void
USPTO::Present(const RESULT& ResultRecord, const STRING& ElementSet,
	       PSTRING StringBuffer) {
  Present(ResultRecord, ElementSet, SutrsRecordSyntax, StringBuffer);
}


void
USPTO::Present(const RESULT& ResultRecord, const STRING& ElementSet,
	       const STRING& RecordSyntax, PSTRING StringBuffer) {
  const std::string Set = (const CHR*)ElementSet;
  const PAGE::PARTS Parts = PAGE::PartsOf(Set);
  if (Parts.empty() && Set.find(',') != std::string::npos) {
    // Several fields.
    STRING Text;
    *StringBuffer = "";
    for (size_t At = 0; At <= Set.size(); ) {
      const size_t End = std::min(Set.find(',', At), Set.size());
      Present(ResultRecord, Set.substr(At, End - At).c_str(), RecordSyntax, &Text);
      if (At > 0) StringBuffer->Cat(" | ");
      StringBuffer->Cat(Text);
      At = End + 1;
    }
    return;
  }
  if (Parts.empty() && Set != "SOURCE" && Set != "CLASSIC") {
    XMLNORM::Present(ResultRecord, Set == "TI" ? STRING("TTL") : ElementSet,
		     RecordSyntax, StringBuffer);
    return;
  }
  STRING Record;
  ResultRecord.GetRecordData(&Record);
  const std::string Xml((const char*)(const CHR*)Record, (size_t)Record.GetLength());
  if (Set == "SOURCE") {
    const std::string Source = Shown(Xml, RecordSyntax.Equals(HtmlRecordSyntax));
    *StringBuffer = STRING(Source.data(), (STRINGINDEX)Source.size());
    return;
  }
  if (Set == "CLASSIC" && GREENBOOK::IsPatent(Xml)) {
    USPAT(Db).Present(ResultRecord, "F", RecordSyntax, StringBuffer);
    return;
  }
  std::string Text;
  // The XML parser leaves out codes that it does not know.
  size_t Next = 0;
  for (const PART& Part :
       GREENBOOK::IsPatent(Xml) ? std::vector<PART>() : Split(Xml)) {
    const std::string Code =
      Xml.substr(Part.Range.first, Part.Range.second - Part.Range.first);
    if (Part.Kind != PART::CODE || IsPlainCode(Code)) continue;
    Text.append(Xml, Next, Part.Range.first - Next);
    Text += ReadName(Code);
    Next = Part.Range.second;
  }
  Text.append(Xml, Next, std::string::npos);
  const TREE Tree(Text);
  std::string Result;
  // If the file has changed, there may be something else there now.
  if (Tree.Root.Children.empty() || !IsPatent(Tree.Root.Children[0].Name))
    Result = Shown(Xml, RecordSyntax.Equals(HtmlRecordSyntax));
  else
    Result = PAGE(RecordSyntax.Equals(HtmlRecordSyntax))
      .Write(Tree.Root, Parts.empty() ? PAGE::PartsOf("F") : Parts);
  *StringBuffer = STRING(Result.data(), (STRINGINDEX)Result.size());
}
