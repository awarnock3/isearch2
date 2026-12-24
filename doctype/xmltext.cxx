/*@@@
File:		xmltext.cxx
Description:	Class XMLTEXT - reads XML and XHTML piece by piece
@@@*/

#include <algorithm>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "isearch.hxx"
#include "common.hxx"
#include "xmltext.hxx"

// The entities of XHTML, in the order of strcmp().
static const struct { const char* Name; UINT4 Character; } Entities[] = {
  {"AElig",198}, {"Aacute",193}, {"Acirc",194}, {"Agrave",192},
  {"Alpha",913}, {"Aring",197}, {"Atilde",195}, {"Auml",196}, {"Beta",914},
  {"Ccedil",199}, {"Chi",935}, {"Dagger",8225}, {"Delta",916}, {"ETH",208},
  {"Eacute",201}, {"Ecirc",202}, {"Egrave",200}, {"Epsilon",917},
  {"Eta",919}, {"Euml",203}, {"Gamma",915}, {"Iacute",205}, {"Icirc",206},
  {"Igrave",204}, {"Iota",921}, {"Iuml",207}, {"Kappa",922}, {"Lambda",923},
  {"Mu",924}, {"Ntilde",209}, {"Nu",925}, {"OElig",338}, {"Oacute",211},
  {"Ocirc",212}, {"Ograve",210}, {"Omega",937}, {"Omicron",927},
  {"Oslash",216}, {"Otilde",213}, {"Ouml",214}, {"Phi",934}, {"Pi",928},
  {"Prime",8243}, {"Psi",936}, {"Rho",929}, {"Scaron",352}, {"Sigma",931},
  {"THORN",222}, {"Tau",932}, {"Theta",920}, {"Uacute",218}, {"Ucirc",219},
  {"Ugrave",217}, {"Upsilon",933}, {"Uuml",220}, {"Xi",926}, {"Yacute",221},
  {"Yuml",376}, {"Zeta",918}, {"aacute",225}, {"acirc",226}, {"acute",180},
  {"aelig",230}, {"agrave",224}, {"alefsym",8501}, {"alpha",945}, {"amp",38},
  {"and",8743}, {"ang",8736}, {"apos",39}, {"aring",229}, {"asymp",8776},
  {"atilde",227}, {"auml",228}, {"bdquo",8222}, {"beta",946}, {"brvbar",166},
  {"bull",8226}, {"cap",8745}, {"ccedil",231}, {"cedil",184}, {"cent",162},
  {"chi",967}, {"circ",710}, {"clubs",9827}, {"cong",8773}, {"copy",169},
  {"crarr",8629}, {"cup",8746}, {"curren",164}, {"dArr",8659},
  {"dagger",8224}, {"darr",8595}, {"deg",176}, {"delta",948}, {"diams",9830},
  {"divide",247}, {"eacute",233}, {"ecirc",234}, {"egrave",232},
  {"empty",8709}, {"emsp",8195}, {"ensp",8194}, {"epsilon",949},
  {"equiv",8801}, {"eta",951}, {"eth",240}, {"euml",235}, {"euro",8364},
  {"exist",8707}, {"fnof",402}, {"forall",8704}, {"frac12",189},
  {"frac14",188}, {"frac34",190}, {"frasl",8260}, {"gamma",947}, {"ge",8805},
  {"gt",62}, {"hArr",8660}, {"harr",8596}, {"hearts",9829}, {"hellip",8230},
  {"iacute",237}, {"icirc",238}, {"iexcl",161}, {"igrave",236},
  {"image",8465}, {"infin",8734}, {"int",8747}, {"iota",953}, {"iquest",191},
  {"isin",8712}, {"iuml",239}, {"kappa",954}, {"lArr",8656}, {"lambda",955},
  {"lang",9001}, {"laquo",171}, {"larr",8592}, {"lceil",8968},
  {"ldquo",8220}, {"le",8804}, {"lfloor",8970}, {"lowast",8727},
  {"loz",9674}, {"lrm",8206}, {"lsaquo",8249}, {"lsquo",8216}, {"lt",60},
  {"macr",175}, {"mdash",8212}, {"micro",181}, {"middot",183},
  {"minus",8722}, {"mu",956}, {"nabla",8711}, {"nbsp",160}, {"ndash",8211},
  {"ne",8800}, {"ni",8715}, {"not",172}, {"notin",8713}, {"nsub",8836},
  {"ntilde",241}, {"nu",957}, {"oacute",243}, {"ocirc",244}, {"oelig",339},
  {"ograve",242}, {"oline",8254}, {"omega",969}, {"omicron",959},
  {"oplus",8853}, {"or",8744}, {"ordf",170}, {"ordm",186}, {"oslash",248},
  {"otilde",245}, {"otimes",8855}, {"ouml",246}, {"para",182}, {"part",8706},
  {"permil",8240}, {"perp",8869}, {"phi",966}, {"pi",960}, {"piv",982},
  {"plusmn",177}, {"pound",163}, {"prime",8242}, {"prod",8719},
  {"prop",8733}, {"psi",968}, {"quot",34}, {"rArr",8658}, {"radic",8730},
  {"rang",9002}, {"raquo",187}, {"rarr",8594}, {"rceil",8969},
  {"rdquo",8221}, {"real",8476}, {"reg",174}, {"rfloor",8971}, {"rho",961},
  {"rlm",8207}, {"rsaquo",8250}, {"rsquo",8217}, {"sbquo",8218},
  {"scaron",353}, {"sdot",8901}, {"sect",167}, {"shy",173}, {"sigma",963},
  {"sigmaf",962}, {"sim",8764}, {"spades",9824}, {"sub",8834}, {"sube",8838},
  {"sum",8721}, {"sup",8835}, {"sup1",185}, {"sup2",178}, {"sup3",179},
  {"supe",8839}, {"szlig",223}, {"tau",964}, {"there4",8756}, {"theta",952},
  {"thetasym",977}, {"thinsp",8201}, {"thorn",254}, {"tilde",732},
  {"times",215}, {"trade",8482}, {"uArr",8657}, {"uacute",250},
  {"uarr",8593}, {"ucirc",251}, {"ugrave",249}, {"uml",168}, {"upsih",978},
  {"upsilon",965}, {"uuml",252}, {"weierp",8472}, {"xi",958}, {"yacute",253},
  {"yen",165}, {"yuml",255}, {"zeta",950}, {"zwj",8205}, {"zwnj",8204},
};


/// Whether c is a blank in XML.
static bool
IsBlank(const char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}


/// Whether c can be in the name of a tag or an attribute.
static bool
IsNameLetter(const char c) {
  return isalnum((UCHR)c) || (c & 0x80) || c == ':' || c == '_' || c == '-' ||
    c == '.';
}


/// Text from Start to End in small letters, without what is before a ":".
static std::string
LocalName(const std::string& Text, size_t Start, const size_t End) {
  for (size_t x = Start; x < End; x++)
    if (Text[x] == ':') Start = x + 1;
  std::string Result = Text.substr(Start, End - Start);
  for (char& c : Result) c = (char)tolower((UCHR)c);
  return Result;
}


XMLTEXT::XMLTEXT(const std::string& NewData)
  : Data(ToUtf8(NewData)), At(0), IsClosing(false), IsEmpty(false) {
}


std::string
XMLTEXT::ToUtf8(const std::string& Data) {
  std::string Result;
  const UCHR First = Data.size() > 1 ? (UCHR)Data[0] : 0;
  const UCHR Second = Data.size() > 1 ? (UCHR)Data[1] : 0;
  const bool Low = (First == 0xFF && Second == 0xFE) ||
    (First == '<' && Second == 0);
  if (Low || (First == 0xFE && Second == 0xFF) || (First == 0 && Second == '<')) {
    // UTF-16. The low byte comes first if Low is true.
    UINT4 High = 0;
    for (size_t x = 0; x + 1 < Data.size(); x += 2) {
      const UINT4 Unit = Low ? (UCHR)Data[x] | (UINT4)(UCHR)Data[x+1] << 8
	: (UCHR)Data[x+1] | (UINT4)(UCHR)Data[x] << 8;
      if (Unit >= 0xD800 && Unit < 0xDC00) {
	High = Unit;
      } else if (Unit >= 0xDC00 && Unit < 0xE000) {
	if (High) AppendUtf8(0x10000 + ((High - 0xD800) << 10) + Unit - 0xDC00,
			     &Result);
	High = 0;
      } else if (Unit != 0xFEFF) {
	AppendUtf8(Unit, &Result);
	High = 0;
      }
    }
    return Result;
  }
  std::string Head = Data.substr(0, 100);
  for (char& c : Head) c = (char)tolower((UCHR)c);
  Head.resize(std::min(Head.size(), Head.find("?>")));
  const bool Is8Bit = Head.find("8859-1") != std::string::npos ||
    Head.find("windows-1252") != std::string::npos;
  size_t x = (Data.compare(0, 3, "\xEF\xBB\xBF") == 0) ? 3 : 0;
  Result.reserve(Data.size());
  while (x < Data.size()) {
    const INT Size = Is8Bit ? ((Data[x] & 0x80) ? 0 : 1)
      : Utf8Length(Data.data() + x, Data.size() - x);
    if (Size == 0) AppendUtf8(Windows1252((UCHR)Data[x]), &Result);
    else Result.append(Data, x, (size_t)Size);
    x += Size ? (size_t)Size : 1;
  }
  return Result;
}


std::string
XMLTEXT::Decoded(const std::string& Text) {
  std::string Result;
  for (size_t x = 0; x < Text.size(); x++) {
    const size_t End = (Text[x] == '&') ? Text.find_first_of(";&< ", x + 1)
      : std::string::npos;
    if (End == std::string::npos || Text[End] != ';' || End - x > 12) {
      Result += Text[x];
      continue;
    }
    const std::string Found = Text.substr(x + 1, End - x - 1);
    UINT4 Character = 0;
    if (Found.size() > 1 && Found[0] == '#') {
      const bool Hex = (Found[1] == 'x' || Found[1] == 'X');
      char* Rest;
      const unsigned long Value =
	strtoul(Found.c_str() + (Hex ? 2 : 1), &Rest, Hex ? 16 : 10);
      if (*Rest == '\0' && Value < 0x110000 && (Value & 0x1FF800) != 0xD800)
	Character = (UINT4)Value;
      // Pages for old browsers use the codes of Windows.
      if (Character >= 0x80 && Character < 0xA0)
	Character = Windows1252((UCHR)Character);
    } else {
      const auto Last = Entities + sizeof(Entities) / sizeof(Entities[0]);
      const auto Entity =
	std::lower_bound(Entities, Last, Found.c_str(),
			 [](const decltype(Entities[0])& a, const char* b) {
			   return strcmp(a.Name, b) < 0; });
      if (Entity != Last && Found == Entity->Name) Character = Entity->Character;
    }
    if (Character == 0) {
      Result += Text[x];
      continue;
    }
    AppendUtf8(Character, &Result);
    x = End;
  }
  return Result;
}


std::string
XMLTEXT::GetAttribute(const char* Attribute) const {
  const auto Found = Attributes.find(Attribute);
  return Found == Attributes.end() ? "" : Found->second;
}


bool
XMLTEXT::ReadTag() {
  size_t x = At + 1;
  IsClosing = (x < Data.size() && Data[x] == '/');
  if (IsClosing) x++;
  const size_t Start = x;
  while (x < Data.size() && IsNameLetter(Data[x])) x++;
  if (x == Start) return false;
  const std::string NewName = LocalName(Data, Start, x);
  std::map<std::string, std::string> Found;
  bool Slash = false;
  for (;;) {
    while (x < Data.size() && !IsNameLetter(Data[x]) && Data[x] != '>') {
      if (Data[x] == '<') return false;
      Slash = (Data[x] == '/') || (Slash && IsBlank(Data[x]));
      x++;
    }
    if (x >= Data.size()) return false;
    if (Data[x] == '>') break;
    Slash = false;
    const size_t First = x;
    while (x < Data.size() && IsNameLetter(Data[x])) x++;
    const std::string Attribute = LocalName(Data, First, x);
    while (x < Data.size() && IsBlank(Data[x])) x++;
    std::string Value;
    if (x < Data.size() && Data[x] == '=') {
      x++;
      while (x < Data.size() && IsBlank(Data[x])) x++;
      if (x >= Data.size()) return false;
      const char Quote = Data[x];
      size_t End;
      if (Quote == '"' || Quote == '\'') {
	End = Data.find(Quote, ++x);
	if (End == std::string::npos) return false;
      } else {
	End = x;
	while (End < Data.size() && !IsBlank(Data[End]) && Data[End] != '>') End++;
      }
      Value = Decoded(Data.substr(x, End - x));
      x = (End < Data.size() && Data[End] == Quote) ? End + 1 : End;
    }
    Found.emplace(Attribute, Value);
  }
  Name = NewName;
  Attributes.swap(Found);
  IsEmpty = Slash && !IsClosing;
  At = x + 1;
  return true;
}


XMLTEXT::KIND
XMLTEXT::Next() {
  if (IsEmpty) {
    IsEmpty = false;
    return CLOSE;
  }
  Text.clear();
  while (At < Data.size()) {
    if (Data[At] == '<') {
      // Comments, instructions and declarations say nothing. After one without
      // an end there is nothing left.
      const char* End = nullptr;
      if (Data.compare(At, 4, "<!--") == 0) End = "-->";
      else if (Data.compare(At, 2, "<?") == 0) End = "?>";
      else if (Data.compare(At, 9, "<![CDATA[") == 0) End = "]]>";
      else if (Data.compare(At, 2, "<!") == 0) End = ">";
      if (End) {
	const size_t Found = Data.find(End, At + 2);
	const size_t Stop = std::min(Found, Data.size());
	const bool IsText = strcmp(End, "]]>") == 0;
	if (IsText && Stop > At + 9) Text = Data.substr(At + 9, Stop - At - 9);
	At = (Found == std::string::npos) ? Data.size() : Found + strlen(End);
	if (IsText && !Text.empty()) return TEXT;
	continue;
      }
      if (ReadTag()) return IsClosing ? CLOSE : OPEN;
    }
    const size_t End = std::min(Data.find('<', At + 1), Data.size());
    Text = Decoded(Data.substr(At, End - At));
    At = End;
    return TEXT;
  }
  return DONE;
}
