/*@@@
File:		xmlnorm.cxx
Description:	Class XMLNORM - XML files of any kind
@@@*/

#include <expat.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string.h>

#include "isearch.hxx"
#include "common.hxx"
#include "xmlnorm.hxx"

const char* const XMLNORM::SchemaInstance =
  "http://www.w3.org/2001/XMLSchema-instance";
// Between the namespace and the name, as the XML parser gives them.
static const char Separator = '\x1f';


/// Whether this byte is part of a word.
static bool
InWord(const char c) {
  return CharTable().Alnum[(UCHR)c] != 0;
}


/// Finds a character from At on. If it is not there before End, that is End.
static size_t
Find(const std::string& Text, const char c, const size_t At, const size_t End) {
  if (At >= End) return End;
  const void* Found = memchr(Text.data() + At, c, End - At);
  return Found ? (size_t)((const char*)Found - Text.data()) : End;
}


// ------------------------------------------------------- XMLNORM::PARSER

struct XMLNORM::PARSER::EVENTS {
  /// A name as the parser gives it, without its namespace.
  static NAME Split(const XML_Char* Name) {
    const char* Mark = strchr(Name, Separator);
    if (!Mark) return { "", Name };
    return { std::string(Name, Mark - Name), Mark + 1 };
  }
  static void XMLCALL OnStart(void* User, const XML_Char* Name,
			      const XML_Char** Attributes) {
    PARSER* const This = static_cast<PARSER*>(User);
    // BUGFIX #1 (docs/BUG_CATALOG.md#doctypexmlnormcxx): each element has the
    // names of all those around it, so a file of 100 KB could need 700 MB.
    if (++This->Depth > MaxDepth) {
      XML_StopParser(This->Parser, XML_FALSE);
      return;
    }
    ATTRIBUTES Found;
    for (; *Attributes; Attributes += 2)
      Found.push_back({ Split(Attributes[0]), Attributes[1] });
    This->Start(Split(Name), Found);
  }
  static void XMLCALL OnEnd(void* User, const XML_Char*) {
    PARSER* const This = static_cast<PARSER*>(User);
    if (This->Depth-- <= MaxDepth) This->End();
  }
  static void XMLCALL OnText(void* User, const XML_Char* Value, int Length) {
    static_cast<PARSER*>(User)->Add(Value, (size_t)Length);
  }
  static int XMLCALL OnEntity(XML_Parser, const XML_Char*, const XML_Char*,
			      const XML_Char*, const XML_Char*) {
    return XML_STATUS_ERROR;	// never open other files
  }
};


XMLNORM::PARSER::PARSER()
  : Parser(XML_ParserCreateNS(nullptr, Separator)), Depth(0) {
  if (!Parser) return;
  XML_SetUserData(Parser, this);
  XML_SetElementHandler(Parser, EVENTS::OnStart, EVENTS::OnEnd);
  XML_SetCharacterDataHandler(Parser, EVENTS::OnText);
  XML_SetExternalEntityRefHandler(Parser, EVENTS::OnEntity);
  XML_SetParamEntityParsing(Parser, XML_PARAM_ENTITY_PARSING_NEVER);
}


XMLNORM::PARSER::~PARSER() {
  if (Parser) XML_ParserFree(Parser);
}


bool
XMLNORM::PARSER::Read(const std::string& Xml, std::string* Error) {
  if (!Parser) {
    *Error = "cannot create XML parser";
    return false;
  }
  size_t At = 0;
  do {
    const size_t Length = std::min<size_t>(Xml.size() - At, 1 << 20);
    if (XML_Parse(Parser, Xml.data() + At, (int)Length,
		  At + Length == Xml.size()) == XML_STATUS_ERROR) {
      *Error = (Depth > MaxDepth ? "more than " + std::to_string(MaxDepth) +
		" elements inside one another" :
		std::string(XML_ErrorString(XML_GetErrorCode(Parser)))) +
	" at line " + std::to_string(XML_GetCurrentLineNumber(Parser));
      return false;
    }
    At += Length;
  } while (At < Xml.size());
  return true;
}


size_t
XMLNORM::PARSER::GetTagStart() const {
  return (size_t)XML_GetCurrentByteIndex(Parser);
}


size_t
XMLNORM::PARSER::GetTagEnd() const {
  return GetTagStart() + (size_t)XML_GetCurrentByteCount(Parser);
}


// ------------------------------------------------------- XMLNORM::READER

class XMLNORM::READER : public PARSER {
public:
  /// An element or attribute.
  struct FOUND {
    std::string Short, Full;	// the names of its fields
    RANGE       InFile;
    RANGE       InText;		// if it is an element
    std::string Value;		// and if it is an attribute
    bool        IsAttribute;
    bool        HasText;	// not only that of the elements in it
    bool        IsInside;	// of an element that has text
  };

  /// Prepares to read NewXml.
  READER(const XMLNORM& NewType, const std::string& NewXml)
    : Root(0, 0), Type(NewType), Xml(NewXml), Blank(false), Tag(false) {}

  std::vector<FOUND> Found;	// in the order in which they begin
  std::string Text;		// of the file
  RANGE       Root;		// from the first tag to the last one

private:
  void Start(const NAME& Name, const ATTRIBUTES& Attributes) override;
  void End() override;
  void Add(const char* Value, const size_t Length) override;

  const XMLNORM& Type;
  const std::string& Xml;
  std::vector<NAME>   Path;
  std::vector<size_t> Open;	// those of Found that have not ended yet
  bool Blank, Tag;		// were before the next character
};


void
XMLNORM::READER::Start(const NAME& Name, const ATTRIBUTES& Attributes) {
  const size_t Start = GetTagStart(), Inside = GetTagEnd();
  if (Path.empty()) Root.first = Start;
  Path.push_back(Name);
  Open.push_back(Found.size());
  Found.push_back({ Type.MapField(Path, false, false),
		    Type.MapField(Path, false, true), { Inside, Inside },
		    { std::string::npos, 0 }, "", false, false, false });
  // The parser gives them in the order in which they are in the file.
  std::vector<SETTING> InFile;
  if (!Attributes.empty()) ReadTag(Xml, Start, &InFile);
  for (size_t x = 0; x < Attributes.size() && x < InFile.size(); x++) {
    if (Type.LeavesOut(Attributes[x].first)) continue;
    Path.push_back(Attributes[x].first);
    Found.push_back({ Type.MapField(Path, true, false),
		      Type.MapField(Path, true, true), InFile[x].Value,
		      { 0, 0 }, Attributes[x].second, true, true, false });
    Path.pop_back();
  }
  Tag = true;
}


void
XMLNORM::READER::End() {
  FOUND& Element = Found[Open.back()];
  Element.InFile.second = GetTagStart();
  Element.InText.first = std::min(Element.InText.first, Text.size());
  Element.InText.second = Text.size();
  Open.pop_back();
  Path.pop_back();
  for (const size_t Outer : Open)
    if (Found[Outer].HasText) Element.IsInside = true;
  if (Open.empty()) Root.second = GetTagEnd();
  Tag = true;
}


void
XMLNORM::READER::Add(const char* Value, const size_t Length) {
  for (size_t x = 0; x < Length; x++) {
    const char c = Value[x];
    if (strchr(" \t\r\n", c)) {
      Blank = true;
      continue;
    }
    // A search takes "H<sub>2</sub>O" for three words, so show it like that.
    if (!Text.empty() && (Blank || (Tag && InWord(Text.back()) && InWord(c))))
      Text += ' ';
    Blank = Tag = false;
    for (size_t y = Open.size();
	 y > 0 && Found[Open[y-1]].InText.first == std::string::npos; y--)
      Found[Open[y-1]].InText.first = Text.size();
    Found[Open.back()].HasText = true;
    Text += c;
  }
}


// --------------------------------------------------------------- XMLNORM

XMLNORM::XMLNORM(PIDBOBJ DbParent) : TEXTDOC(DbParent) {
}


std::string
XMLNORM::MapField(const std::vector<NAME>& Path, bool Attribute,
                  bool FullPath) const {
  std::string Name;
  const size_t Count = Path.size() - (Attribute ? 1 : 0);
  for (size_t i = FullPath ? 0 : Count - 1; i < Count; ++i) {
    if (!Name.empty()) Name += '.';
    Name += FieldName(Path[i].Local);
  }
  if (Attribute) Name += '@' + FieldName(Path.back().Local);
  return Name;
}


bool
XMLNORM::LeavesOut(const NAME&) const {
  return false;
}


bool
XMLNORM::ReadValue(const std::string& Type, const std::string& Xml,
		   DOUBLE* Numbers) const {
  return FIELDDOC::ReadValue(Type, Decoded(Xml), Numbers);
}


bool
XMLNORM::ReadXml(const std::string& FileName, const bool InPlace,
		 std::string* Xml, std::string* Error) {
  std::ifstream Input(FileName, std::ios::binary);
  Xml->assign((std::istreambuf_iterator<char>(Input)),
	      std::istreambuf_iterator<char>());
  if (!Input) {
    *Error = "cannot read it";
    return false;
  }
  if (InPlace && (Xml->find('\0') != std::string::npos ||
		  Xml->compare(0, 2, "\xFF\xFE") == 0 ||
		  Xml->compare(0, 2, "\xFE\xFF") == 0)) {
    *Error = "it is in UTF-16. Convert it to UTF-8 first";
    return false;
  }
  return true;
}


void
XMLNORM::ParseRecords(const RECORD& FileRecord) {
  STRING Name;
  FileRecord.GetFullFileName(&Name);
  std::string Xml, Error;
  READER Reader(*this, Xml);
  if (!ReadXml((const CHR*)Name, true, &Xml, &Error) ||
      !Reader.Read(Xml, &Error)) {
    std::cerr << "Not indexed: '" << Name << "': " << Error.c_str() << ".\n";
    return;
  }
  AddRecord(FileRecord, Reader.Root.first, Reader.Root.second);
}


void
XMLNORM::ParseFields(PRECORD NewRecord) {
  STRING Name;
  NewRecord->GetFullFileName(&Name);
  std::string Xml, Error;
  READER Reader(*this, Xml);
  // Not if the file has changed since then.
  if (!ReadXml((const CHR*)Name, true, &Xml, &Error) ||
      !Reader.Read(Xml, &Error) ||
      Reader.Root.first != NewRecord->GetRecordStart() ||
      Reader.Root.second != NewRecord->GetRecordEnd() + 1) {
    std::cerr << "Cannot find the XML fields of '" << Name
	      << "'. Index the original file again.\n";
    return;
  }
  FIELDS Fields;
  const size_t Start = Reader.Root.first;
  for (const READER::FOUND& Found : Reader.Found) {
    if (Found.InFile.first >= Found.InFile.second) continue;
    const RANGE Range(Found.InFile.first - Start, Found.InFile.second - Start);
    if (!Found.Short.empty()) Fields[Found.Short].push_back(Range);
    if (!Found.Full.empty() && Found.Full != Found.Short)
      Fields[Found.Full].push_back(Range);
  }
  std::vector<WRONGVALUE> Wrong;
  Arrange(Xml.substr(Start, Reader.Root.second - Start), &Fields, &Wrong);
  for (const WRONGVALUE& Value : Wrong) AddWrong(Value.first, Value.second);
  for (const auto& Field : Fields)
    if (!GetFieldType(Field.first).empty())
      for (size_t x = 0; x < Field.second.size(); x++) AddRight(Field.first);
  SetFields(Fields, NewRecord);
}


void
XMLNORM::SetFields(const FIELDS& Fields, PRECORD Record) {
  DFT Table;
  for (const auto& Found : Fields) {
    if (Found.second.empty() ||
	!DefineField(Found.first, GetFieldType(Found.first)))
      continue;
    FCT Places;
    for (const RANGE& Range : Found.second) {
      FC Place;
      Place.SetFieldStart((GPTYPE)Range.first);
      Place.SetFieldEnd((GPTYPE)Range.second - 1);
      Places.AddEntry(Place);
    }
    DF Field;
    Field.SetFieldName(Found.first.c_str());
    Field.SetFct(Places);
    Table.AddEntry(Field);
  }
  Record->SetDft(Table);
}


void
XMLNORM::FindValues(const STRING& FileName, const std::string&,
		    std::vector<VALUE>* Values, std::string* Error) {
  std::string Xml;
  READER Reader(*this, Xml);
  if (!ReadXml((const CHR*)FileName, true, &Xml, Error) ||
      !Reader.Read(Xml, Error))
    return;
  std::map<std::string, size_t> Done;	// where the last one with a name ended
  for (const READER::FOUND& Found : Reader.Found) {
    const std::string Text = Found.IsAttribute ? Found.Value :
      Reader.Text.substr(Found.InText.first,
			 Found.InText.second - Found.InText.first);
    auto AddValue = [&](const std::string& Name, const bool IsGroup) {
      // Not one that is in an element of the same name.
      if (Name.empty() || Text.empty() || Found.InFile.first < Done[Name]) return;
      Done[Name] = Found.InFile.second;
      Values->push_back({ Name, Found.InFile.first,
			  Found.InFile.second - Found.InFile.first, Text,
			  IsGroup });
    };
    AddValue(Found.Short, !Found.HasText || Found.IsInside);
    if (Found.Full != Found.Short) AddValue(Found.Full, true);
  }
}


std::string
XMLNORM::FindTitle(const std::vector<VALUE>& Values) const {
  for (const VALUE& Value : Values)
    if (Value.Name == "TITLE") return Value.Text;
  return TEXTDOC::FindTitle(Values);
}


std::string
XMLNORM::GetFull(const RESULT& ResultRecord, const std::string&) const {
  STRING Name;
  std::string Xml, Error;
  ResultRecord.GetFullFileName(&Name);
  ReadXml((const CHR*)Name, false, &Xml, &Error);
  return Xml;
}


size_t
XMLNORM::ReadTag(const std::string& Xml, size_t At,
		   std::vector<SETTING>* Found) {
  static const char* const Blanks = " \t\r\n";
  // It is in the text that such a code stands for.
  if (Xml[At] == '&') return At;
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


std::vector<XMLNORM::PART>
XMLNORM::Split(const std::string& Xml) const {
  std::vector<PART> Result;
  auto Add = [&](const decltype(PART::Kind) Kind, const size_t Start,
		 const size_t End, const bool InAttribute) {
    if (Start < End) Result.push_back({ Kind, { Start, End }, InAttribute });
  };
  // A text, with the codes in it.
  auto AddText = [&](size_t Start, const size_t End, const bool InAttribute) {
    while (Start < End) {
      const size_t Code = Find(Xml, '&', Start, End);
      Add(PART::TEXT, Start, Code, InAttribute);
      Start = std::min(End, Find(Xml, ';', Code, End) + 1);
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
XMLNORM::Arrange(const std::string& Xml, FIELDS* Fields,
		 std::vector<WRONGVALUE>* Wrong) const {
  // The record with blanks for its tags, and Cut for its attributes.
  const char Cut = 1;
  std::string Texts(Xml.size(), ' ');
  for (const PART& Part : Split(Xml))
    if (Part.Kind != PART::MARKUP)
      for (size_t x = Part.Range.first; x < Part.Range.second; x++)
	Texts[x] = Part.InAttribute ? Cut : Xml[x];

  for (auto& Field : *Fields) {
    std::vector<RANGE>& Ranges = Field.second;
    std::sort(Ranges.begin(), Ranges.end(), [](const RANGE& a, const RANGE& b) {
      return a.first != b.first ? a.first < b.first : a.second > b.second; });
    const std::string Type = GetFieldType(Field.first);
    std::vector<RANGE> Result;
    size_t Done = 0;
    for (const RANGE& Range : Ranges) {
      // This one is in an element of the same name.
      if (Range.first < Done) continue;
      Done = Range.second;
      const bool Whole = !Type.empty() || Texts[Range.first] == Cut;
      const std::string& From = Whole ? Xml : Texts;
      const char Ends[] = { ' ', '\t', '\r', '\n', Whole ? ' ' : Cut };
      auto IsEnd = [&](const size_t At) {
	return memchr(Ends, From[At], sizeof(Ends)) != nullptr;
      };
      for (size_t At = Range.first; At < Done; ) {
	while (At < Done && IsEnd(At)) At++;
	size_t End = Whole ? Done : Find(From, Cut, At, Done);
	const size_t Next = End;
	while (End > At && IsEnd(End - 1)) End--;
	DOUBLE Unused[4];
	if (At < End && !Type.empty() &&
	    !ReadValue(Type, Xml.substr(At, End - At), Unused))
	  Wrong->push_back({ Field.first, Decoded(Xml.substr(At, End - At)) });
	else if (At < End)
	  Result.push_back({ At, End });
	At = Next;
      }
    }
    Ranges.swap(Result);
  }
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


std::string
XMLNORM::Decoded(const std::string& Xml) const {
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


void
XMLNORM::ReplaceWithSpace(PCHR Data, INT Length) {
  for (const PART& Part : Split(std::string((const char*)Data, (size_t)Length)))
    if (Part.Kind != PART::TEXT)
      memset(Data + Part.Range.first, ' ', Part.Range.second - Part.Range.first);
  DOCTYPE::ReplaceWithSpace(Data, Length);
}


void
XMLNORM::FindEscapes(const CHR* Text, const INT Length,
		     std::vector<TEXTESCAPE>* Escapes) {
  const std::string Xml((const char*)Text, (size_t)Length);
  for (const PART& Part : Split(Xml)) {
    if (Part.Kind == PART::TEXT) continue;
    const size_t Size = Part.Range.second - Part.Range.first;
    Escapes->push_back({ (INT)Part.Range.first, (INT)Size,
			 (Part.Kind == PART::MARKUP) ? " " :
			 ReadCode(Xml.substr(Part.Range.first, Size)) });
  }
}
