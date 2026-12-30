/*@@@
File:		schemadoc.cxx
Description:	Class SCHEMADOC - what document types for one schema of XML have
		in common
@@@*/

#include <expat.h>

#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string.h>

#include "isearch.hxx"
#include "common.hxx"
#include "date.hxx"
#include "schemadoc.hxx"

// Between the pieces of a text. It has two characters, so that no phrase goes
// from one to the next.
static const char* const Gap = "\n\n";
// Of the attributes that say where the schema is.
static const char* const SchemaInstance =
  "http://www.w3.org/2001/XMLSchema-instance";


/// Whether this byte is part of a word.
static bool
InWord(const char c) {
  return CharTable().Alnum[(UCHR)c] != 0;
}


/// Whether the text at Next begins with a small letter.
static bool
IsSmall(const char* Next, const size_t Length) {
  const UCHR c = (UCHR)Next[0], d = (Length > 1) ? (UCHR)Next[1] : 0;
  return islower(c) || (c == 0xC3 && d >= 0x9F && d != 0xB7) ||
    (c == 0xC5 && d == 0x93);
}


/// The name of the tag that begins at At, such as "/em".
static std::string
TagName(const std::string& Xml, const size_t At) {
  size_t End = At + 1;
  while (End < Xml.size() && !strchr(" \t\r\n>", Xml[End]) &&
	 !(Xml[End] == '/' && End > At + 1))
    End++;
  return Xml.substr(At + 1, End - At - 1);
}


/// Writes blanks over the tag that begins at At.
static void
EraseTag(std::string* Xml, size_t At) {
  char Quote = 0;
  for (bool More = true; More && At < Xml->size(); At++) {
    const char c = (*Xml)[At];
    if (Quote) {
      if (c == Quote) Quote = 0;
    } else if (c == '"' || c == '\'') {
      Quote = c;
    }
    More = (c != '>' || Quote);
    if (c != '\n') (*Xml)[At] = ' ';
  }
}


// ----------------------------------------------------- SCHEMADOC::READER

class SCHEMADOC::READER {
public:
  /// Writes what it finds to NewContents.
  READER(const SCHEMADOC& NewType, CONTENTS* NewContents);
  /// Closes the XML parser.
  ~READER() { XML_ParserFree(Parser); }
  /// Reads all of the file.
  bool Read(const std::string& Xml);
  /// Why that was not possible.
  std::string GetError() const;

private:
  READER(const READER&);
  READER& operator=(const READER&);

  /// What is due before the next character of the text.
  enum BREAK { NONE, BLANK, LINE, PIECE };
  /// An attribute, with the names of its two fields.
  struct ATTRIBUTE {
    std::string Short, Full, Text;
    INT Order;			// as in PLACE
    bool operator==(const ATTRIBUTE& Other) const {
      return Full == Other.Full && Text == Other.Text;
    }
  };
  /// An element that has not ended yet.
  struct OPEN {
    size_t      Tag;		// where it is in the file
    size_t      Inside;		// where its start tag has ended
    std::string Field, Qualified;
    KIND        Kind;
    size_t      Start;		// of its text, or npos
    bool        IsRecord, Again;
    std::vector<ATTRIBUTE> Attributes;
  };

  static void XMLCALL OnStart(void* User, const XML_Char* Name,
			      const XML_Char** Attributes) {
    static_cast<READER*>(User)->Start(Name, Attributes);
  }
  static void XMLCALL OnEnd(void* User, const XML_Char*) {
    static_cast<READER*>(User)->End();
  }
  static void XMLCALL OnText(void* User, const XML_Char* Value, int Length) {
    static_cast<READER*>(User)->Add(Value, (size_t)Length);
  }
  static int XMLCALL OnEntity(XML_Parser, const XML_Char*, const XML_Char*,
			      const XML_Char*, const XML_Char*) {
    return XML_STATUS_ERROR;	// never open other files
  }

  /// A name as the parser gives it, without its namespace.
  static NAME Split(const XML_Char* Name);
  /// A start tag.
  void Start(const XML_Char* Name, const XML_Char** Attributes);
  /// An end tag.
  void End();
  /// A part of the text.
  void Add(const char* Value, const size_t Length);
  /// Ends the text of the record, and adds it to the contents.
  void Finish();
  /// Adds these to the attributes of the record, each once.
  void AddAttributes(const std::vector<ATTRIBUTE>& New);
  /// Notes where a field is in the file, if that is searched in place.
  void AddPlace(const std::string& Field, const size_t Start, const size_t End);
  /// Adds a piece to the text of the record. Returns where it begins.
  size_t AddPiece(const std::string& Piece);

  const SCHEMADOC& Type;
  CONTENTS*  Contents;
  const std::string* File;
  XML_Parser Parser;
  std::vector<NAME> Path;
  std::vector<OPEN> Stack;
  bool        InRecord;
  ENTRY       Entry;		// this record
  std::string Text;
  BREAK       Due;
  std::vector<ATTRIBUTE> Attributes;	// of the record and what it is in
  std::vector<size_t> Joins;	// where words were put together
};


SCHEMADOC::READER::READER(const SCHEMADOC& NewType, CONTENTS* NewContents)
  : Type(NewType), Contents(NewContents), File(nullptr),
    Parser(XML_ParserCreateNS(nullptr, '\x1f')), InRecord(false), Entry(),
    Due(NONE) {
  if (!Parser) return;
  XML_SetUserData(Parser, this);
  XML_SetElementHandler(Parser, OnStart, OnEnd);
  XML_SetCharacterDataHandler(Parser, OnText);
  XML_SetExternalEntityRefHandler(Parser, OnEntity);
  XML_SetParamEntityParsing(Parser, XML_PARAM_ENTITY_PARSING_NEVER);
}


bool
SCHEMADOC::READER::Read(const std::string& Xml) {
  if (!Parser) return false;
  File = &Xml;
  size_t At = 0;
  do {
    const size_t Length = std::min<size_t>(Xml.size() - At, 1 << 20);
    if (XML_Parse(Parser, Xml.data() + At, (int)Length,
		  At + Length == Xml.size()) == XML_STATUS_ERROR)
      return false;
    At += Length;
  } while (At < Xml.size());
  return true;
}


std::string
SCHEMADOC::READER::GetError() const {
  if (!Parser) return "cannot create XML parser";
  return std::string(XML_ErrorString(XML_GetErrorCode(Parser))) +
    " at line " + std::to_string(XML_GetCurrentLineNumber(Parser));
}


XMLNORM::NAME
SCHEMADOC::READER::Split(const XML_Char* Name) {
  const char* Separator = strchr(Name, '\x1f');
  if (!Separator) return { "", Name };
  return { std::string(Name, Separator - Name), Separator + 1 };
}


void
SCHEMADOC::READER::Start(const XML_Char* Name, const XML_Char** Atts) {
  Path.push_back(Split(Name));
  const std::string& Local = Path.back().Local;
  const auto Known = Type.Kinds.find(Local);
  OPEN Open;
  Open.Tag = (size_t)XML_GetCurrentByteIndex(Parser);
  Open.Inside = Open.Tag + (size_t)XML_GetCurrentByteCount(Parser);
  Open.Field = Type.MapField(Path, false, false);
  Open.Qualified = Type.QualifiedField(Path);
  Open.Kind = (Known == Type.Kinds.end()) ? INLINE : Known->second;
  Open.Start = std::string::npos;
  Open.IsRecord = !InRecord && Type.Records.count(Local) > 0;
  Open.Again = false;
  if (Known == Type.Kinds.end()) Contents->Unknown.insert("<" + Local + ">");
  for (const OPEN& Outer : Stack)
    if (!Open.Field.empty() && Outer.Field == Open.Field) Open.Again = true;

  // The parser gives them in the order in which they are in the file.
  std::vector<SETTING> InFile;
  if (Type.Storage == IN_PLACE && (InRecord || Open.IsRecord))
    ReadTag(*File, Open.Tag, &InFile);
  std::vector<std::pair<std::string, RANGE> > Places;
  for (size_t x = 0; *Atts; Atts += 2, x++) {
    const NAME Attribute = Split(Atts[0]);
    if (Type.LeavesOut(Attribute)) continue;
    Path.push_back(Attribute);
    Open.Attributes.push_back({ Type.MapField(Path, true, false),
				Type.MapField(Path, true, true), Atts[1],
				InRecord ? 2 : 0 });
    if (x < InFile.size())
      for (const std::string& Field : { Open.Attributes.back().Short,
					Open.Attributes.back().Full })
	Places.push_back({ Field, InFile[x].Value });
    if (Open.Attributes.back().Short.empty())
      Contents->Unknown.insert(Attribute.Local + "= in <" + Local + ">");
    Path.pop_back();
  }

  if (Open.IsRecord) {
    InRecord = true;
    Entry = ENTRY();
    Entry.XmlStart = Open.Tag;
    Text.clear();
    Joins.clear();
    Attributes.clear();
    // In the file, those of what it is in are not in the record.
    if (Type.Storage == COPIED)
      for (const OPEN& Outer : Stack) AddAttributes(Outer.Attributes);
  }
  if (InRecord) {
    for (const auto& Place : Places)
      AddPlace(Place.first, Place.second.first, Place.second.second);
    AddAttributes(Open.Attributes);
    if (Open.Kind == EMPTY) Due = std::max(Due, LINE);
    else if (Open.Kind != INLINE && Open.Kind != VALUE) Due = PIECE;
  }
  Stack.push_back(Open);
}


void
SCHEMADOC::READER::End() {
  const OPEN Open = Stack.back();
  Stack.pop_back();
  Path.pop_back();
  if (!InRecord) return;
  if (Open.Start != std::string::npos) {
    const size_t Tag = (size_t)XML_GetCurrentByteIndex(Parser);
    // <date> can also have other elements in it, and is no date then.
    const std::string Type = SCHEMADOC::READER::Type.GetFieldType(Open.Field);
    if (Open.Kind == TEXT || (Type != "NUM" && Type != "DATE"))
      AddPlace(Open.Field, Open.Inside, Tag);
    if (Open.Kind == TEXT) AddPlace(Open.Qualified, Open.Inside, Tag);
    // The names say where it is, so these do not contain one another.
    const bool Both = Open.Kind == TEXT && !Open.Qualified.empty();
    if (Both)
      Entry.Places.push_back({ Open.Qualified, Open.Start, Text.size(), TEXT, 1,
			       false });
    if (!Open.Field.empty())
      Entry.Places.push_back({ Open.Field, Open.Start, Text.size(),
			       Both ? INLINE : Open.Kind, 1, Open.Again });
    if (Open.Kind == VALUE && !Stack.empty() && Stack.back().Kind == GROUP)
      Stack.back().Kind = TEXT;
  }
  if (Open.Kind == GROUP || Open.Kind == TEXT) Due = PIECE;
  if (Open.IsRecord) {
    Entry.XmlEnd = (size_t)XML_GetCurrentByteIndex(Parser) +
      (size_t)XML_GetCurrentByteCount(Parser);
    Finish();
    InRecord = false;
  }
}


void
SCHEMADOC::READER::Add(const char* Value, const size_t Length) {
  for (size_t x = 0; x < Length; x++) {
    const char c = Value[x];
    if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
      Due = std::max(Due, BLANK);
      continue;
    }
    if (!InRecord) {
      Contents->Outside = true;
      return;
    }
    if (Due != NONE && !Text.empty()) {
      const size_t Size = Text.size();
      if (Due == LINE && Size > 1 && Text[Size-1] == '-' &&
	  (isalpha((UCHR)Text[Size-2]) || (Text[Size-2] & 0x80)) &&
	  IsSmall(Value + x, Length - x)) {
	// "Depart-<br/>ment" is one word.
	Text.pop_back();
	Joins.push_back(Size - 1);
	for (size_t y = Entry.Places.size();
	     y > 0 && Entry.Places[y-1].End == Size; y--)
	  Entry.Places[y-1].End--;
      } else if (Due == PIECE) {
	Text += Gap;
      } else {
	Text += (Due == LINE) ? '\n' : ' ';
      }
    }
    Due = NONE;
    for (size_t y = Stack.size();
	 y > 0 && Stack[y-1].Start == std::string::npos; y--)
      Stack[y-1].Start = Text.size();
    Text += c;
  }
}


void
SCHEMADOC::READER::AddPlace(const std::string& Field, const size_t Start,
			    const size_t End) {
  if (Type.Storage == IN_PLACE && !Field.empty() && Start >= Entry.XmlStart &&
      Start < End)
    Entry.InFile[Field].push_back({ Start - Entry.XmlStart,
				    End - Entry.XmlStart });
}


size_t
SCHEMADOC::READER::AddPiece(const std::string& Piece) {
  if (!Text.empty()) Text += Gap;
  Text += Piece;
  return Text.size() - Piece.size();
}


void
SCHEMADOC::READER::AddAttributes(const std::vector<ATTRIBUTE>& New) {
  for (const ATTRIBUTE& Attribute : New)
    if (std::find(Attributes.begin(), Attributes.end(), Attribute) ==
	Attributes.end())
      Attributes.push_back(Attribute);
}


void
SCHEMADOC::READER::Finish() {
  const size_t Size = Text.size();
  // The record is in these.
  for (OPEN& Outer : Stack) {
    AddPlace(Outer.Field, Entry.XmlStart, Entry.XmlEnd);
    if (Size > 0 && !Outer.Field.empty())
      Entry.Places.push_back({ Outer.Field, 0, Size, Outer.Kind, 1, false });
    Outer.Start = std::string::npos;
  }

  // A search finds the words that begin in a field and does not look where they
  // end, and it finds the places of a field only if they do not overlap.
  for (PLACE& Place : Entry.Places) {
    if (Place.Start >= Place.End) continue;
    const bool Divided =
      (Place.Start > 0 && InWord(Text[Place.Start-1]) &&
       InWord(Text[Place.Start])) ||
      (Place.End < Size && InWord(Text[Place.End-1]) && InWord(Text[Place.End]));
    if (Place.Again || Divided) {
      const size_t Length = Place.End - Place.Start;
      Place.Start = AddPiece(Text.substr(Place.Start, Length));
      Place.End = Place.Start + Length;
    }
  }
  // Now and then the "-" belongs there, as in "co-<br/>author".
  for (const size_t Join : Joins) {
    size_t Start = Join, End = Join;
    while (Start > 0 && InWord(Text[Start-1])) Start--;
    while (End < Size && InWord(Text[End])) End++;
    AddPiece(Text.substr(Start, Join - Start) + " " +
	     Text.substr(Join, End - Join));
  }
  for (const ATTRIBUTE& Value : Attributes) {
    auto AddValue = [&](const std::string& Piece, const KIND Kind) {
      const size_t Start = AddPiece(Piece);
      for (const std::string& Field : { Value.Short, Value.Full })
	if (!Field.empty())
	  Entry.Places.push_back({ Field, Start, Text.size(), Kind, Value.Order,
				   false });
    };
    if (Value.Text.empty()) continue;
    AddValue(Value.Text, TEXT);
    // "_" is a letter in a search. Find the words of "Index_To_Names" too.
    std::string Words = Value.Text;
    std::replace(Words.begin(), Words.end(), '_', ' ');
    Words.erase(0, Words.find_first_not_of(' '));
    if (!Words.empty() && Words != Value.Text)
      AddValue(Words, INLINE);
  }

  if (Type.Storage == IN_PLACE)
    Type.Arrange(File->substr(Entry.XmlStart, Entry.XmlEnd - Entry.XmlStart),
		 &Entry, &Contents->Wrong);
  if (Text.empty()) Text = " ";
  Entry.Start = Contents->Text.size();
  Contents->Text += Text;
  Entry.End = Contents->Text.size();
  Contents->Text += '\n';
  Contents->Entries.push_back(Entry);
  Due = NONE;
}


// ------------------------------------------------------------- SCHEMADOC

SCHEMADOC::SCHEMADOC(PIDBOBJ DbParent, const char* Name, const SCHEMA& Schema,
		     const std::set<std::string>& NewRecords,
		     const STORAGE NewStorage)
  : XMLNORM(DbParent), TypeName(Name), Storage(NewStorage),
    Records(NewRecords) {
  std::string Word;
  auto AddKind = [&](const char* Names, const KIND Kind) {
    std::istringstream List(Names);
    while (List >> Word) Kinds[Word] = Kind;
  };
  AddKind(Schema.Groups, GROUP);
  AddKind(Schema.Texts, TEXT);
  AddKind(Schema.Inlines, INLINE);
  AddKind(Schema.Values, VALUE);
  AddKind(Schema.Empties, EMPTY);
  std::istringstream List(Schema.Attributes);
  while (List >> Word) {
    const size_t Sign = Word.find('@');
    Attributes.insert({ Word.substr(0, Sign), Word.substr(Sign + 1) });
  }
  std::istringstream Numbers(Schema.Numbers), Dates(Schema.Dates);
  while (Numbers >> Word) Types[FieldName(Word)] = "NUM";
  while (Dates >> Word) Types[FieldName(Word)] = "DATE";
}


std::string
SCHEMADOC::GetFieldType(const std::string& Field) const {
  if (Storage == COPIED || Field.find('@') != std::string::npos) return "";
  // The names of elements could have dots too.
  auto Found = Types.find(Field);
  if (Found == Types.end()) Found = Types.find(Field.substr(Field.rfind('.') + 1));
  return (Found == Types.end()) ? "" : Found->second;
}


bool
SCHEMADOC::ReadValue(const std::string& Type, const std::string& Xml,
		     DOUBLE* Numbers) const {
  const std::string Text = Decoded(Xml);
  if (Type == "DATE") {
    const SRCH_DATE Date(Text.c_str());
    Numbers[0] = Numbers[1] = Date.GetValue();
    return Date.GetPrecision() != BAD_DATE;
  }
  char* End;
  Numbers[0] = strtod(Text.c_str(), &End);
  return Type == "NUM" && End != Text.c_str() && *End == '\0' &&
    isfinite(Numbers[0]);
}


bool
SCHEMADOC::FindElement(const std::string& Xml, const std::string& Name,
		       std::string* Text, std::string* Tag) const {
  size_t Start = std::string::npos;
  std::string FullName;
  for (const PART& Part : Split(Xml)) {
    const size_t At = Part.Range.first;
    if (Part.Kind != PART::MARKUP || Xml[At] != '<') continue;
    const std::string Found = TagName(Xml, At);
    if (Start != std::string::npos) {
      if (Found != "/" + FullName) continue;
      *Text = Decoded(Xml.substr(Start, At - Start));
      return true;
    }
    if (Found.substr(Found.find(':') + 1) != Name || Found[0] == '/') continue;
    std::vector<SETTING> Unused;
    Start = ReadTag(Xml, At, &Unused);
    FullName = Found;
    if (Tag) *Tag = Xml.substr(At, Start - At);
    if (Xml[Start-1] == '>' && Xml[Start-2] == '/') return false;
  }
  return false;
}


DOUBLE
SCHEMADOC::ParseNumeric(const CHR* Buffer) {
  DOUBLE Result = 0;
  return ReadValue("NUM", (const char*)Buffer, &Result) ? Result : 0;
}


void
SCHEMADOC::ParseDate(const CHR* Buffer, DOUBLE* fStart, DOUBLE* fEnd) {
  DOUBLE Dates[2];
  const bool Good = ReadValue("DATE", (const char*)Buffer, Dates);
  *fStart = Good ? Dates[0] : DATE_ERROR;
  *fEnd = Good ? Dates[1] : DATE_ERROR;
}


void
SCHEMADOC::ParseDateRange(const CHR* Buffer, DOUBLE* fStart, DOUBLE* fEnd) {
  DOUBLE Dates[2];
  const bool Good = ReadValue("DATE-RANGE", (const char*)Buffer, Dates);
  *fStart = Good ? Dates[0] : DATE_ERROR;
  *fEnd = Good ? Dates[1] : DATE_ERROR;
}


INT
SCHEMADOC::ParseGPoly(const CHR* Buffer, DOUBLE Vertices[]) {
  return ReadValue("GPOLY", (const char*)Buffer, Vertices) ? 2 : 0;
}


std::string
SCHEMADOC::QualifiedField(const std::vector<NAME>&) const {
  return "";
}


bool
SCHEMADOC::LeavesOut(const NAME& Attribute) const {
  return Attribute.Uri == SchemaInstance;
}


std::string
SCHEMADOC::MapField(const std::vector<NAME>& Path, bool Attribute,
		    bool FullPath) const {
  const size_t Size = Path.size();
  if (Attribute) {
    const std::string& Element = Path[Size-2].Local;
    if (Attributes.count({ Element, Path[Size-1].Local }) == 0 &&
	Attributes.count({ "*", Path[Size-1].Local }) == 0)
      return "";
    return (FullPath ? FieldName(Element) : "") + "@" +
      FieldName(Path[Size-1].Local);
  }
  const auto Found = Kinds.find(Path[Size-1].Local);
  if (Found == Kinds.end() || Found->second == EMPTY || Found->second == VALUE)
    return "";
  return FieldName(Found->first);
}


size_t
SCHEMADOC::ReadTag(const std::string& Xml, size_t At,
		   std::vector<SETTING>* Found) {
  static const char* const Blanks = " \t\r\n";
  At = std::min(Xml.size(), Xml.find_first_of(" \t\r\n/>", At));
  while (At < Xml.size() && Xml[At] != '>') {
    if (strchr(" \t\r\n/", Xml[At])) {
      At++;
      continue;
    }
    SETTING New;
    const size_t Start = At;
    At = std::min(Xml.size(), Xml.find('=', At));
    New.Name = Xml.substr(Start, At - Start);
    New.Name.resize(std::min(New.Name.size(), New.Name.find_first_of(Blanks)));
    At = std::min(Xml.size(), Xml.find_first_of("\"'", At));
    if (At == Xml.size()) break;
    const size_t End = std::min(Xml.size(), Xml.find(Xml[At], At + 1));
    New.Value = { At + 1, End };
    At = std::min(Xml.size(), End + 1);
    if (New.Name != "xmlns" && New.Name.compare(0, 6, "xmlns:") != 0)
      Found->push_back(New);
  }
  return std::min(Xml.size(), At + 1);
}


std::vector<SCHEMADOC::PART>
SCHEMADOC::Split(const std::string& Xml) const {
  std::vector<PART> Result;
  auto Add = [&](const decltype(PART::Kind) Kind, const size_t Start,
		 const size_t End, const bool InAttribute) {
    if (Start < End) Result.push_back({ Kind, { Start, End }, InAttribute });
  };
  // A text, with the codes in it.
  auto AddText = [&](size_t Start, const size_t End, const bool InAttribute) {
    while (Start < End) {
      const size_t Code = std::min(End, Xml.find('&', Start));
      Add(PART::TEXT, Start, Code, InAttribute);
      Start = (Code < End) ? std::min(End - 1, Xml.find(';', Code)) + 1 : End;
      Add(PART::CODE, Code, Start, InAttribute);
    }
  };
  // Where Mark has ended.
  auto Behind = [&](const char* Mark, const size_t At) {
    const size_t Found = Xml.find(Mark, At);
    return (Found == std::string::npos) ? Xml.size() : Found + strlen(Mark);
  };

  for (size_t At = 0; At < Xml.size(); ) {
    const size_t Tag = std::min(Xml.size(), Xml.find('<', At));
    AddText(At, Tag, false);
    At = Tag;
    if (Tag == Xml.size()) break;
    if (Xml.compare(Tag, 4, "<!--") == 0) {
      At = Behind("-->", Tag + 4);
    } else if (Xml.compare(Tag, 2, "<?") == 0) {
      At = Behind("?>", Tag);
    } else if (Xml.compare(Tag, 9, "<![CDATA[") == 0) {
      const size_t End = std::min(Xml.size(), Xml.find("]]>", Tag));
      Add(PART::MARKUP, Tag, Tag + 9, false);
      Add(PART::TEXT, Tag + 9, End, false);
      At = End;
      Add(PART::MARKUP, At, std::min(Xml.size(), At + 3), false);
      At = std::min(Xml.size(), At + 3);
      continue;
    } else if (Xml.compare(Tag, 2, "</") == 0) {
      At = Behind(">", Tag);
    } else {
      std::vector<SETTING> Found;
      At = ReadTag(Xml, Tag, &Found);
      size_t Next = Tag;
      for (const SETTING& Setting : Found) {
	const size_t Colon = Setting.Name.find(':');
	NAME Name = { "", Setting.Name.substr(Colon + 1) };
	if (Setting.Name.compare(0, Colon + 1, "xsi:") == 0)
	  Name.Uri = SchemaInstance;
	if (LeavesOut(Name)) continue;
	Add(PART::MARKUP, Next, Setting.Value.first, false);
	AddText(Setting.Value.first, Setting.Value.second, true);
	Next = Setting.Value.second;
      }
      Add(PART::MARKUP, Next, At, false);
      continue;
    }
    Add(PART::MARKUP, Tag, At, false);
  }
  return Result;
}


void
SCHEMADOC::Arrange(const std::string& Xml, ENTRY* Entry,
		   std::vector<std::string>* Wrong) const {
  // The record with blanks for its tags, and Cut for its attributes.
  const char Cut = 1;
  std::string Texts(Xml.size(), ' ');
  for (const PART& Part : Split(Xml))
    if (Part.Kind != PART::MARKUP)
      for (size_t x = Part.Range.first; x < Part.Range.second; x++)
	Texts[x] = Part.InAttribute ? Cut : Xml[x];

  for (auto& Field : Entry->InFile) {
    std::vector<RANGE>& Ranges = Field.second;
    std::sort(Ranges.begin(), Ranges.end(), [](const RANGE& a, const RANGE& b) {
      return a.first != b.first ? a.first < b.first : a.second > b.second; });
    const std::string Type = GetFieldType(Field.first);
    const bool Whole = !Type.empty() || Field.first.find('@') != std::string::npos;
    const std::string& From = Whole ? Xml : Texts;
    const char Ends[] = { ' ', '\t', '\r', '\n', Whole ? ' ' : Cut };
    std::vector<RANGE> Result;
    size_t Done = 0;
    for (const RANGE& Range : Ranges) {
      // This one is in an element of the same name.
      if (Range.first < Done) continue;
      Done = Range.second;
      for (size_t At = Range.first; At < Done; ) {
	At = std::min(Done, From.find_first_not_of(Ends, At, sizeof(Ends)));
	size_t End = Whole ? Done : std::min(Done, From.find(Cut, At));
	const size_t Next = End;
	while (End > At && memchr(Ends, From[End-1], sizeof(Ends))) End--;
	DOUBLE Unused[4];
	if (At < End && !Type.empty() &&
	    !ReadValue(Type, Xml.substr(At, End - At), Unused))
	  Wrong->push_back("\"" + Decoded(Xml.substr(At, End - At)) + "\" in " +
			   Field.first);
	else if (At < End)
	  Result.push_back({ At, End });
	At = Next;
      }
    }
    Ranges.swap(Result);
  }
}


bool
SCHEMADOC::ReadFile(const std::string& FileName, CONTENTS* Contents,
		    std::string* Error) const {
  std::ifstream Input(FileName, std::ios::binary);
  std::string Xml((std::istreambuf_iterator<char>(Input)),
		  std::istreambuf_iterator<char>());
  if (!Input) {
    *Error = "cannot read it";
    return false;
  }
  if (Storage == IN_PLACE && (Xml.find('\0') != std::string::npos ||
			      Xml.compare(0, 2, "\xFF\xFE") == 0 ||
			      Xml.compare(0, 2, "\xFE\xFF") == 0)) {
    *Error = "it is in UTF-16. Convert it to UTF-8 first";
    return false;
  }
  READER Reader(*this, Contents);
  Contents->FileName = FileName;
  if (Reader.Read(Xml)) return true;
  *Error = Reader.GetError();
  return false;
}


void
SCHEMADOC::ParseRecords(const RECORD& FileRecord) {
  STRING Name;
  FileRecord.GetFullFileName(&Name);
  std::shared_ptr<CONTENTS> Contents = std::make_shared<CONTENTS>();
  std::string Error;
  const bool Good = ReadFile((const CHR*)Name, Contents.get(), &Error);
  if (Good && Contents->Entries.empty()) {
    for (const std::string& Record : Records)
      Error += (Error.empty() ? "there is no <" : "> or <") + Record;
    Error += "> in it";
  }
  if (!Good || Contents->Entries.empty()) {
    std::cerr << "Not indexed: '" << Name << "': " << Error.c_str() << ".\n";
    return;
  }
  for (const std::string& Unknown : Contents->Unknown)
    if (Reported.insert(Unknown).second)
      std::cerr << "Warning: '" << Name << "': " << Unknown.c_str()
		<< " is not in the schema of " << TypeName.c_str()
		<< ". Its text is only found without the name of a field.\n";
  for (const std::string& Wrong : Contents->Wrong)
    std::cerr << "Warning: '" << Name << "': " << Wrong.c_str()
	      << " is no value for that field. It is only found as words, "
		 "without the name of a field.\n";
  if (Contents->Outside)
    std::cerr << "Warning: '" << Name
	      << "': text that is not in a record is not indexed.\n";

  Last = Contents;
  if (Storage == IN_PLACE) {
    for (const ENTRY& Entry : Contents->Entries)
      AddRecord(FileRecord, Entry.XmlStart, Entry.XmlEnd);
    return;
  }
  RECORD TextRecord;
  PFILE Output = CreateText(FileRecord, &TextRecord);
  if (!Output) return;
  const std::string& Text = Contents->Text;
  const bool Written = fwrite(Text.data(), 1, Text.size(), Output) == Text.size();
  if (fclose(Output) != 0 || !Written) {
    std::cerr << "Not indexed: cannot write the text of '" << Name << "'.\n";
    return;
  }
  for (const ENTRY& Entry : Contents->Entries)
    AddRecord(TextRecord, Entry.Start, Entry.End);
}


const SCHEMADOC::ENTRY*
SCHEMADOC::FindEntry(const STRING& PathName, const STRING& FileName,
		     const GPTYPE Start, const GPTYPE End) {
  STRING Path = PathName, Name = FileName;
  const bool InPlace = (Storage == IN_PLACE);
  if (!InPlace && !OriginalFile(&Path, &Name)) return nullptr;
  Path.Cat(Name);
  const std::string Full = (const CHR*)Path;
  if (!Last || Last->FileName != Full) {
    std::shared_ptr<CONTENTS> Contents = std::make_shared<CONTENTS>();
    std::string Error;
    Last.reset();
    if (!ReadFile(Full, Contents.get(), &Error)) return nullptr;
    Last = Contents;
    if (!InPlace) std::string().swap(Last->Text);
  }
  const auto Found =
    std::lower_bound(Last->Entries.begin(), Last->Entries.end(), Start,
		     [=](const ENTRY& Entry, const GPTYPE Value) {
		       return (InPlace ? Entry.XmlStart : Entry.Start) < Value;
		     });
  // Not if the file has changed since then.
  if (Found == Last->Entries.end() ||
      (InPlace ? Found->XmlStart : Found->Start) != Start ||
      (InPlace ? Found->XmlEnd : Found->End) != End + 1)
    return nullptr;
  return &*Found;
}


const SCHEMADOC::ENTRY*
SCHEMADOC::FindEntry(const RESULT& ResultRecord, std::string* Text) {
  STRING Path, Name, Record;
  ResultRecord.GetPathName(&Path);
  ResultRecord.GetFileName(&Name);
  const ENTRY* Entry = FindEntry(Path, Name, ResultRecord.GetRecordStart(),
				 ResultRecord.GetRecordEnd());
  if (Entry && Storage == IN_PLACE) {
    *Text = Last->Text.substr(Entry->Start, Entry->End - Entry->Start);
  } else {
    ResultRecord.GetRecordData(&Record);
    *Text = (const CHR*)Record;
  }
  return Entry;
}


void
SCHEMADOC::ReplaceWithSpace(PCHR Data, INT Length) {
  if (Storage == IN_PLACE)
    for (const PART& Part : Split(std::string((const char*)Data, (size_t)Length)))
      if (Part.Kind != PART::TEXT)
	memset(Data + Part.Range.first, ' ',
	       Part.Range.second - Part.Range.first);
  XMLNORM::ReplaceWithSpace(Data, Length);
}


/// What a code such as "&amp;" or "&#233;" stands for. A blank, if the file
/// itself says what that is.
static std::string
ReadCode(const std::string& Code) {
  static const struct { const char *Code, *Text; } Known[] = {
    { "&amp;", "&" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" },
    { "&apos;", "'" }
  };
  for (const auto& Entry : Known)
    if (Code == Entry.Code) return Entry.Text;
  if (Code.compare(0, 2, "&#") != 0) return " ";
  const bool Hex = Code.size() > 2 && Code[2] == 'x';
  const unsigned long Letter =
    strtoul(Code.c_str() + (Hex ? 3 : 2), nullptr, Hex ? 16 : 10);
  std::string Result;
  if (Letter > 0 && Letter < 0x110000) AppendUtf8((UINT4)Letter, &Result);
  return Result.empty() ? " " : Result;
}


void
SCHEMADOC::FindEscapes(const CHR* Text, const INT Length,
		       std::vector<TEXTESCAPE>* Escapes) {
  if (Storage != IN_PLACE) return;
  const std::string Xml((const char*)Text, (size_t)Length);
  for (const PART& Part : Split(Xml)) {
    if (Part.Kind == PART::TEXT) continue;
    const size_t Size = Part.Range.second - Part.Range.first;
    Escapes->push_back({ (INT)Part.Range.first, (INT)Size,
			 (Part.Kind == PART::MARKUP) ? " " :
			 ReadCode(Xml.substr(Part.Range.first, Size)) });
  }
}


void
SCHEMADOC::ParseFields(PRECORD NewRecord) {
  STRING Path, Name;
  NewRecord->GetPathName(&Path);
  NewRecord->GetFileName(&Name);
  const ENTRY* Entry = FindEntry(Path, Name, NewRecord->GetRecordStart(),
				 NewRecord->GetRecordEnd());
  if (!Entry) {
    std::cerr << "Cannot find the XML fields of '" << Path << Name
	      << "'. Index the original file again.\n";
    return;
  }
  std::map<std::string, FCT> Places;
  auto AddPlace = [&](const std::string& Field, const size_t Start,
		      const size_t End) {
    if (Start >= End) return;
    FC Fc;
    Fc.SetFieldStart((GPTYPE)Start);
    Fc.SetFieldEnd((GPTYPE)End - 1);
    Places[Field].AddEntry(Fc);
  };
  if (Storage == IN_PLACE) {
    for (const auto& Field : Entry->InFile)
      for (const RANGE& Range : Field.second)
	AddPlace(Field.first, Range.first, Range.second);
  } else {
    for (const PLACE& Place : Entry->Places)
      AddPlace(Place.Field, Place.Start, Place.End);
  }
  DFT Fields;
  for (const auto& Place : Places) {
    if (!DefineField(Place.first, GetFieldType(Place.first))) continue;
    DF Field;
    Field.SetFieldName(Place.first.c_str());
    Field.SetFct(Place.second);
    Fields.AddEntry(Field);
  }
  NewRecord->SetDft(Fields);
}


std::string
SCHEMADOC::Decoded(const std::string& Xml) const {
  std::string Result;
  bool Blank = false;
  for (const PART& Part : Split(Xml)) {
    std::string Piece = Xml.substr(Part.Range.first,
				   Part.Range.second - Part.Range.first);
    if (Part.Kind == PART::CODE) Piece = ReadCode(Piece);
    if (Part.Kind == PART::MARKUP || Part.InAttribute) Piece = " ";
    for (const char c : Piece) {
      if (strchr(" \t\r\n", c)) {
	Blank = !Result.empty();
	continue;
      }
      if (Blank) Result += ' ';
      Blank = false;
      Result += c;
    }
  }
  return Result;
}


std::vector<std::string>
SCHEMADOC::GetValues(const RESULT& ResultRecord, const char* Name) const {
  STRLIST Values;
  std::vector<std::string> Result;
  Db->GetFieldData(ResultRecord, Name, &Values);
  for (INT x = 1; x <= Values.GetTotalEntries(); x++) {
    STRING Value;
    Values.GetEntry(x, &Value);
    Result.push_back((const CHR*)Value);
    if (Storage == IN_PLACE) Result.back() = Decoded(Result.back());
    std::replace(Result.back().begin(), Result.back().end(), '\n', ' ');
  }
  return Result;
}


std::string
SCHEMADOC::GetTitle(const RESULT& ResultRecord) {
  std::string Text;
  // If a file that is searched in place has changed, there is only XML.
  if (!FindEntry(ResultRecord, &Text) && Storage == IN_PLACE) return "";
  return Text.substr(0, Text.find(Gap));
}


void
SCHEMADOC::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		   PSTRING StringBuffer) {
  Present(ResultRecord, ElementSet, SutrsRecordSyntax, StringBuffer);
}


void
SCHEMADOC::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		   const STRING& RecordSyntax, PSTRING StringBuffer) {
  const bool Html = RecordSyntax.Equals(HtmlRecordSyntax);
  std::string Result;
  if (ElementSet.Equals("B")) {
    Result = Shown(Shortened(GetTitle(ResultRecord), 100), Html);
  } else if (ElementSet.Equals("F") || ElementSet.Equals("S")) {
    std::string Text;
    const ENTRY* Entry = FindEntry(ResultRecord, &Text);
    if (!Entry) {
      Result = Shown(Text, Html);
    } else if (ElementSet.Equals("F")) {
      std::ifstream Input(Last->FileName, std::ios::binary);
      Result.resize(Entry->XmlEnd - Entry->XmlStart);
      Input.seekg((std::streamoff)Entry->XmlStart);
      Input.read(&Result[0], (std::streamsize)Result.size());
      Result = Shown(Result, Html);
    } else {
      std::vector<PLACE> Places;
      for (const PLACE& Place : Entry->Places)
	if (Place.Kind == TEXT && Place.Field[0] != '@')
	  Places.push_back(Place);
      std::stable_sort(Places.begin(), Places.end(),
		       [](const PLACE& a, const PLACE& b) {
	return a.Order != b.Order ? a.Order < b.Order : a.Start < b.Start; });
      for (const PLACE& Place : Places) {
	if (Place.End > Text.size() || Place.Start >= Place.End) continue;
	std::string Value = Text.substr(Place.Start, Place.End - Place.Start);
	std::replace(Value.begin(), Value.end(), '\n', ' ');
	Result += Html ? "<b>" + Place.Field + "</b>: " : Place.Field + ": ";
	Result += Shown(Value, Html) + (Html ? "<br>\n" : "\n");
      }
    }
  } else if (Storage == IN_PLACE) {
    STRING Name = ElementSet;
    Name.UpperCase();
    std::string Text;
    std::vector<RANGE> Ranges;
    if (const ENTRY* Entry = FindEntry(ResultRecord, &Text))
      for (const PLACE& Place : Entry->Places)
	if (Name.Equals(Place.Field.c_str()) && Place.Start < Place.End &&
	    !Place.Again)
	  Ranges.push_back({ Place.Start, Place.End });
    std::sort(Ranges.begin(), Ranges.end());
    // The same mark between several values as IDB::GetFieldData().
    for (const RANGE& Range : Ranges)
      Result += (Result.empty() ? "" : "|") +
	Shown(Text.substr(Range.first, Range.second - Range.first), Html);
  } else {
    STRING Value;
    Db->GetFieldData(ResultRecord, ElementSet, &Value);
    Result = Shown((const CHR*)Value, Html);
  }
  *StringBuffer = STRING(Result.data(), (STRINGINDEX)Result.size());
}
