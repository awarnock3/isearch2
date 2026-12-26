// ISEARCH2-CLEANUP: processed 2026-08-08
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// $Id: bibtex.cxx,v 1.6 1998/05/12 16:48:27 cnidr Exp $
/*

File:        bibtex.cxx
Version:     1
$Revision $
Description: class BIBTEX - index BibTeX files
Author:      Erik Scott, Scott Technologies, Inc.
*/

#include <ctype.h>
#include <map>
#include <set>
#include <stdlib.h>
#include <string.h>

#include "isearch.hxx"
#include "common.hxx"
#include "bibtex.hxx"

// A name of an entry that is longer is not one.
static const size_t MaxKey = 500;


BIBTEX::BIBTEX(PIDBOBJ DbParent) : TEXTDOC(DbParent) {
}


BIBTEX::~BIBTEX() {
}


bool
BIBTEX::ReadStart(FILEREADER* File, std::string* Type, INT* Bracket) {
  Type->clear();
  while (File->Peek() != EOF && isspace(File->Peek())) File->Get();
  while (File->Peek() != EOF && isalpha(File->Peek()) && Type->size() < MaxKey)
    *Type += (char)tolower(File->Get());
  while (File->Peek() != EOF && isspace(File->Peek())) File->Get();
  *Bracket = File->Peek();
  if (Type->empty() || (*Bracket != '{' && *Bracket != '(')) return false;
  File->Get();
  return true;
}


bool
BIBTEX::IsStart(FILEREADER* File) {
  const GPTYPE Here = File->GetPosition();
  std::string Type;
  INT Bracket;
  bool Result = ReadStart(File, &Type, &Bracket);
  if (Result && Type != "string" && Type != "preamble" && Type != "comment") {
    // The name of the entry and a comma have to follow.
    size_t Length = 0;
    while (File->Peek() == ' ') File->Get();
    while (File->Peek() != EOF && !isspace(File->Peek()) && Length < MaxKey &&
	   !strchr(",{}()\"=", File->Peek())) {
      File->Get();
      Length++;
    }
    while (File->Peek() == ' ') File->Get();
    Result = Length > 0 && File->Peek() == ',';
  }
  File->SetPosition(Here);
  return Result;
}


// BUGFIX #6 (docs/BUG_CATALOG.md#doctypebibtexcxx): each "}" was the end of a
// record, also the one after a value. An entry ends at the bracket that belongs
// to its first one. As in BibTeX, a quote only counts outside of braces, and
// "\" changes nothing.
bool
BIBTEX::SkipEntry(FILEREADER* File, const INT Bracket, const bool IsComment,
		  GPTYPE* End) {
  INT Depth = 0;		// of braces, not counting that of the entry
  bool Quoted = false, LineStart = false;
  *End = File->GetPosition();
  for (INT c; (c = File->Get()) != EOF; ) {
    if (c == '@' && LineStart && !IsComment && IsStart(File)) {
      File->SetPosition(File->GetPosition() - 1);
      return false;
    }
    if (c == '\n' || c == '\r') LineStart = true;
    if (isspace(c)) continue;
    LineStart = false;
    *End = File->GetPosition();
    if (Depth == 0 && !Quoted && c == (Bracket == '{' ? '}' : ')')) return true;
    if (c == '{') Depth++;
    else if (c == '}' && Depth > 0) Depth--;
    else if (c == '"' && Depth == 0 && !IsComment) Quoted = !Quoted;
  }
  return false;
}


// -------------------------------------------------------------- TeX to text

/// The letters with an accent: the sign for it in TeX, and for each letter that
/// can have it, the character for both.
static const std::map<char, std::map<char, UINT4> > Accents = {
  { '\'', { {'A',0xC1}, {'E',0xC9}, {'I',0xCD}, {'O',0xD3}, {'U',0xDA},
      {'Y',0xDD}, {'C',0x106}, {'G',0x1F4}, {'K',0x1E30}, {'L',0x139},
      {'M',0x1E3E}, {'N',0x143}, {'P',0x1E54}, {'R',0x154}, {'S',0x15A},
      {'W',0x1E82}, {'Z',0x179}, {'a',0xE1}, {'e',0xE9}, {'i',0xED},
      {'o',0xF3}, {'u',0xFA}, {'y',0xFD}, {'c',0x107}, {'g',0x1F5},
      {'k',0x1E31}, {'l',0x13A}, {'m',0x1E3F}, {'n',0x144}, {'p',0x1E55},
      {'r',0x155}, {'s',0x15B}, {'w',0x1E83}, {'z',0x17A} } },
  { '`', { {'A',0xC0}, {'E',0xC8}, {'I',0xCC}, {'O',0xD2}, {'U',0xD9},
      {'Y',0x1EF2}, {'N',0x1F8}, {'W',0x1E80}, {'a',0xE0}, {'e',0xE8},
      {'i',0xEC}, {'o',0xF2}, {'u',0xF9}, {'y',0x1EF3}, {'n',0x1F9},
      {'w',0x1E81} } },
  { '^', { {'A',0xC2}, {'E',0xCA}, {'I',0xCE}, {'O',0xD4}, {'U',0xDB},
      {'Y',0x176}, {'C',0x108}, {'G',0x11C}, {'H',0x124}, {'J',0x134},
      {'S',0x15C}, {'W',0x174}, {'Z',0x1E90}, {'a',0xE2}, {'e',0xEA},
      {'i',0xEE}, {'o',0xF4}, {'u',0xFB}, {'y',0x177}, {'c',0x109},
      {'g',0x11D}, {'h',0x125}, {'j',0x135}, {'s',0x15D}, {'w',0x175},
      {'z',0x1E91} } },
  { '"', { {'A',0xC4}, {'E',0xCB}, {'I',0xCF}, {'O',0xD6}, {'U',0xDC},
      {'Y',0x178}, {'H',0x1E26}, {'W',0x1E84}, {'X',0x1E8C}, {'a',0xE4},
      {'e',0xEB}, {'i',0xEF}, {'o',0xF6}, {'u',0xFC}, {'y',0xFF},
      {'h',0x1E27}, {'t',0x1E97}, {'w',0x1E85}, {'x',0x1E8D} } },
  { '~', { {'A',0xC3}, {'E',0x1EBC}, {'I',0x128}, {'O',0xD5}, {'U',0x168},
      {'Y',0x1EF8}, {'N',0xD1}, {'V',0x1E7C}, {'a',0xE3}, {'e',0x1EBD},
      {'i',0x129}, {'o',0xF5}, {'u',0x169}, {'y',0x1EF9}, {'n',0xF1},
      {'v',0x1E7D} } },
  { '=', { {'A',0x100}, {'E',0x112}, {'I',0x12A}, {'O',0x14C}, {'U',0x16A},
      {'Y',0x232}, {'G',0x1E20}, {'a',0x101}, {'e',0x113}, {'i',0x12B},
      {'o',0x14D}, {'u',0x16B}, {'y',0x233}, {'g',0x1E21} } },
  { '.', { {'A',0x226}, {'E',0x116}, {'I',0x130}, {'O',0x22E}, {'Y',0x1E8E},
      {'B',0x1E02}, {'C',0x10A}, {'D',0x1E0A}, {'G',0x120}, {'H',0x1E22},
      {'M',0x1E40}, {'N',0x1E44}, {'P',0x1E56}, {'R',0x1E58}, {'S',0x1E60},
      {'T',0x1E6A}, {'W',0x1E86}, {'X',0x1E8A}, {'Z',0x17B}, {'a',0x227},
      {'e',0x117}, {'o',0x22F}, {'y',0x1E8F}, {'b',0x1E03}, {'c',0x10B},
      {'d',0x1E0B}, {'g',0x121}, {'h',0x1E23}, {'m',0x1E41}, {'n',0x1E45},
      {'p',0x1E57}, {'r',0x1E59}, {'s',0x1E61}, {'t',0x1E6B}, {'w',0x1E87},
      {'x',0x1E8B}, {'z',0x17C} } },
  { 'u', { {'A',0x102}, {'E',0x114}, {'I',0x12C}, {'O',0x14E}, {'U',0x16C},
      {'G',0x11E}, {'a',0x103}, {'e',0x115}, {'i',0x12D}, {'o',0x14F},
      {'u',0x16D}, {'g',0x11F} } },
  { 'v', { {'A',0x1CD}, {'E',0x11A}, {'I',0x1CF}, {'O',0x1D1}, {'U',0x1D3},
      {'C',0x10C}, {'D',0x10E}, {'G',0x1E6}, {'H',0x21E}, {'K',0x1E8},
      {'L',0x13D}, {'N',0x147}, {'R',0x158}, {'S',0x160}, {'T',0x164},
      {'Z',0x17D}, {'a',0x1CE}, {'e',0x11B}, {'i',0x1D0}, {'o',0x1D2},
      {'u',0x1D4}, {'c',0x10D}, {'d',0x10F}, {'g',0x1E7}, {'h',0x21F},
      {'j',0x1F0}, {'k',0x1E9}, {'l',0x13E}, {'n',0x148}, {'r',0x159},
      {'s',0x161}, {'t',0x165}, {'z',0x17E} } },
  { 'H', { {'O',0x150}, {'U',0x170}, {'o',0x151}, {'u',0x171} } },
  { 'r', { {'A',0xC5}, {'U',0x16E}, {'a',0xE5}, {'u',0x16F}, {'y',0x1E99},
      {'w',0x1E98} } },
  { 'c', { {'E',0x228}, {'C',0xC7}, {'D',0x1E10}, {'G',0x122}, {'H',0x1E28},
      {'K',0x136}, {'L',0x13B}, {'N',0x145}, {'R',0x156}, {'S',0x15E},
      {'T',0x162}, {'e',0x229}, {'c',0xE7}, {'d',0x1E11}, {'g',0x123},
      {'h',0x1E29}, {'k',0x137}, {'l',0x13C}, {'n',0x146}, {'r',0x157},
      {'s',0x15F}, {'t',0x163} } },
  { 'k', { {'A',0x104}, {'E',0x118}, {'I',0x12E}, {'O',0x1EA}, {'U',0x172},
      {'a',0x105}, {'e',0x119}, {'i',0x12F}, {'o',0x1EB}, {'u',0x173} } },
  { 'd', { {'A',0x1EA0}, {'E',0x1EB8}, {'I',0x1ECA}, {'O',0x1ECC},
      {'U',0x1EE4}, {'Y',0x1EF4}, {'B',0x1E04}, {'D',0x1E0C}, {'H',0x1E24},
      {'K',0x1E32}, {'L',0x1E36}, {'M',0x1E42}, {'N',0x1E46}, {'R',0x1E5A},
      {'S',0x1E62}, {'T',0x1E6C}, {'V',0x1E7E}, {'W',0x1E88}, {'Z',0x1E92},
      {'a',0x1EA1}, {'e',0x1EB9}, {'i',0x1ECB}, {'o',0x1ECD}, {'u',0x1EE5},
      {'y',0x1EF5}, {'b',0x1E05}, {'d',0x1E0D}, {'h',0x1E25}, {'k',0x1E33},
      {'l',0x1E37}, {'m',0x1E43}, {'n',0x1E47}, {'r',0x1E5B}, {'s',0x1E63},
      {'t',0x1E6D}, {'v',0x1E7F}, {'w',0x1E89}, {'z',0x1E93} } },
  { 'b', { {'B',0x1E06}, {'D',0x1E0E}, {'K',0x1E34}, {'L',0x1E3A},
      {'N',0x1E48}, {'R',0x1E5E}, {'T',0x1E6E}, {'Z',0x1E94}, {'b',0x1E07},
      {'d',0x1E0F}, {'h',0x1E96}, {'k',0x1E35}, {'l',0x1E3B}, {'n',0x1E49},
      {'r',0x1E5F}, {'t',0x1E6F}, {'z',0x1E95} } }
};

/// Commands for letters and signs.
static const std::map<std::string, std::string> Signs = {
  { "ss", "\xC3\x9F" }, { "SS", "SS" }, { "ae", "\xC3\xA6" },
  { "AE", "\xC3\x86" }, { "oe", "\xC5\x93" }, { "OE", "\xC5\x92" },
  { "o", "\xC3\xB8" }, { "O", "\xC3\x98" }, { "aa", "\xC3\xA5" },
  { "AA", "\xC3\x85" }, { "l", "\xC5\x82" }, { "L", "\xC5\x81" },
  { "i", "i" }, { "j", "j" }, { "dh", "\xC3\xB0" }, { "DH", "\xC3\x90" },
  { "th", "\xC3\xBE" }, { "TH", "\xC3\x9E" }, { "dj", "\xC4\x91" },
  { "DJ", "\xC4\x90" }, { "ng", "\xC5\x8B" }, { "NG", "\xC5\x8A" },
  { "dots", "..." }, { "ldots", "..." }, { "textendash", "-" },
  { "textemdash", "-" }, { "textquoteright", "'" }, { "textquoteleft", "'" },
  { "textquotedbl", "\"" }, { "textasciitilde", "~" },
  { "textunderscore", "_" }, { "textbackslash", "\\" }, { "quad", " " },
  { "qquad", " " }, { "par", " " }, { "newline", " " }
};

/// Commands that change how the text after them looks.
static const std::set<std::string> Looks = {
  "em", "it", "bf", "rm", "tt", "sc", "sl", "sf", "itshape", "bfseries",
  "rmfamily", "ttfamily", "scshape", "slshape", "sffamily", "normalfont",
  "tiny", "scriptsize", "footnotesize", "small", "normalsize", "large", "Large",
  "protect", "relax", "newblock", "displaystyle"
};


/// Goes past blanks.
static void
SkipBlanks(const std::string& Text, size_t* At) {
  while (*At < Text.size() && isspace((UCHR)Text[*At])) ++*At;
}


/// Reads the name of a command, after its "\". It is one sign, or letters and
/// the blanks after them.
static std::string
ReadCommand(const std::string& Text, size_t* At) {
  std::string Name;
  while (*At < Text.size() && isalpha((UCHR)Text[*At])) Name += Text[(*At)++];
  if (!Name.empty()) SkipBlanks(Text, At);
  else if (*At < Text.size()) Name = Text[(*At)++];
  return Name;
}


/// The text for a piece of TeX, as people read it: without braces, and with the
/// letters for commands such as \"o. Not all of TeX, but what names and titles
/// have in them.
static std::string
FromTex(const std::string& Text) {
  std::string Result;
  for (size_t At = 0; At < Text.size(); ) {
    const char c = Text[At++];
    const char Next = (At < Text.size()) ? Text[At] : '\0';
    if (c == '{' || c == '}' || c == '$') continue;
    if (c == '~') {
      Result += ' ';
    } else if (c == '-') {
      while (At < Text.size() && Text[At] == '-') At++;
      Result += '-';
    } else if ((c == '`' || c == '\'') && Next == c) {
      Result += '"';
      At++;
    } else if (c != '\\') {
      Result += c;
    } else {
      const std::string Name = ReadCommand(Text, &At);
      const auto Accent = Accents.find(Name.size() == 1 ? Name[0] : '\0');
      const auto Sign = Signs.find(Name);
      if (Accent != Accents.end()) {
	SkipBlanks(Text, &At);
	if (At < Text.size() && Text[At] == '{') At++;
	SkipBlanks(Text, &At);
	char Letter = (At < Text.size()) ? Text[At] : '}';
	if (Letter == '}') {	// the sign by itself
	  if (!isalpha((UCHR)Name[0])) Result += Name;
	  continue;
	}
	if (Letter == '\\') {	// an i or j without its dot
	  size_t After = At + 1;
	  const std::string Dotless = ReadCommand(Text, &After);
	  if (Dotless != "i" && Dotless != "j") continue;
	  Letter = Dotless[0];
	  At = After;
	} else if (isalpha((UCHR)Letter)) {
	  At++;
	} else {
	  continue;
	}
	const auto Both = Accent->second.find(Letter);
	if (Both != Accent->second.end()) AppendUtf8(Both->second, &Result);
	else Result += Letter;
      } else if (Sign != Signs.end()) {
	Result += Sign->second;
      } else if (Name == "noopsort" || Name == "SortNoop") {
	// Its text is only for sorting.
	INT Depth = 0;
	while (At < Text.size() && (Depth > 0 || Text[At] == '{')) {
	  Depth += (Text[At] == '{') ? 1 : (Text[At] == '}') ? -1 : 0;
	  At++;
	  if (Depth == 0) break;
	}
      } else if (Name.empty() || Looks.count(Name)) {
	// Nothing to read.
      } else if (!isalpha((UCHR)Name[0])) {
	if (strchr("&%$#_{}", Name[0])) Result += Name;
	else if (!strchr("-/@!", Name[0])) Result += ' ';
      } else if (At >= Text.size() || Text[At] != '{' ||
		 Text.compare(At, 2, "{}") == 0) {
	// Such as \alpha or \TeX{}. If there is something in the "{", that is
	// the text.
	Result += Name;
	if (At < Text.size() && isalnum((UCHR)Text[At])) Result += ' ';
      }
    }
  }
  return Result;
}


/// The text for the value of a field such as "url", which is not TeX.
static std::string
FromUrl(const std::string& Text) {
  std::string Result;
  for (size_t At = 0; At < Text.size(); At++) {
    if (Text[At] == '{' || Text[At] == '}') continue;
    if (Text[At] == '\\' && At + 1 < Text.size() && strchr("&%$#_~", Text[At+1]))
      At++;
    Result += Text[At];
  }
  return Result;
}


/// The text in UTF-8. Older files are in Windows-1252 or Latin-1.
static std::string
InUtf8(const std::string& Text) {
  for (size_t At = 0; At < Text.size(); ) {
    const INT Size = Utf8Length(Text.data() + At, Text.size() - At);
    if (Size == 0) {
      std::string Result;
      for (const char c : Text) AppendUtf8(Windows1252((UCHR)c), &Result);
      return Result;
    }
    At += (size_t)Size;
  }
  return Text;
}


// --------------------------------------------------------------- entries

/// The end of a value that begins at At: where the bracket or quote that ends
/// it is, or the end of the text.
static size_t
EndOfValue(const std::string& Text, size_t At) {
  const char Close = (Text[At] == '{') ? '}' : '"';
  INT Depth = 0;
  for (At++; At < Text.size(); At++) {
    if (Depth == 0 && Text[At] == Close) break;
    if (Text[At] == '{') Depth++;
    else if (Text[At] == '}' && Depth > 0) Depth--;
  }
  return At;
}


/// Text in small letters.
static std::string
Small(std::string Text) {
  for (char& c : Text) c = (char)tolower((UCHR)c);
  return Text;
}


// BUGFIX #7 (docs/BUG_CATALOG.md#doctypebibtexcxx): only a title in quotes was
// found, and "title" was also found in names such as "booktitle".
void
BIBTEX::ReadEntry(const std::string& Text, const ABBREVIATIONS& Known,
		  std::vector<std::pair<std::string, std::string> >* Values,
		  std::string* Error) {
  const size_t Open = Text.find_first_of("{(");
  if (Text.empty() || Text[0] != '@' || Open == std::string::npos) return;
  const char Last = (Text[Open] == '{') ? '}' : ')';
  size_t Start = 1, End = Open;
  SkipBlanks(Text, &Start);
  while (End > Start && isspace((UCHR)Text[End-1])) End--;
  Values->emplace_back("ENTRYTYPE", Text.substr(Start, End - Start));
  size_t At = Text.find_first_of(std::string(",=") + Last, Open + 1);
  if (At == std::string::npos) At = Text.size();
  if (At < Text.size() && Text[At] == '=') At = Open;	// it has no name
  else Values->emplace_back("CITEKEY", Text.substr(Open + 1, At - Open - 1));

  while (At < Text.size() && Text[At] != Last) {
    At++;			// the comma
    SkipBlanks(Text, &At);
    if (At >= Text.size() || Text[At] == Last) break;
    if (Text[At] == ',') continue;
    const size_t NameStart = At;
    while (At < Text.size() && !isspace((UCHR)Text[At]) &&
	   !strchr("=,{}()\"#", Text[At])) At++;
    const std::string Name = Text.substr(NameStart, At - NameStart);
    SkipBlanks(Text, &At);
    if (Name.empty() || At >= Text.size() || Text[At] != '=') {
      if (Error->empty()) *Error = "there is something other than name = value";
      // Go on after the next comma.
      while (At < Text.size() && Text[At] != ',' && Text[At] != Last) {
	if (Text[At] == '{' || Text[At] == '"') At = EndOfValue(Text, At);
	if (At < Text.size()) At++;
      }
      continue;
    }
    std::string Value;
    // The pieces of a value have a "#" between them.
    do {
      At++;
      SkipBlanks(Text, &At);
      if (At >= Text.size()) break;
      Start = At;
      if (Text[At] == '{' || Text[At] == '"') {
	At = EndOfValue(Text, At);
	Value += Text.substr(Start + 1, At - Start - 1);
	if (At < Text.size()) At++;
      } else {
	while (At < Text.size() && !isspace((UCHR)Text[At]) &&
	       Text[At] != ',' && Text[At] != '#' && Text[At] != Last) At++;
	const std::string Word = Text.substr(Start, At - Start);
	const auto Meaning = Known.find(Small(Word));
	Value += (Meaning == Known.end()) ? Word : Meaning->second;
      }
      SkipBlanks(Text, &At);
    } while (At < Text.size() && Text[At] == '#');
    Values->emplace_back(Name, Value);
    if (At < Text.size() && Text[At] != ',' && Text[At] != Last) {
      if (Error->empty())
	*Error = "there is no comma after the value of " + Name;
      At--;			// as if it were there
    }
  }
}


// BUGFIX #8 (docs/BUG_CATALOG.md#doctypebibtexcxx): the words were indexed as
// they are in the file, so "G{\"o}del" was "g" and "del". The text of the entry
// is now made first. After it comes the entry as it was, outside of the record:
// its length on a line, and then the entry itself. See Present().
void
BIBTEX::ParseRecords(const RECORD& FileRecord) {
  STRING FileName;
  FileRecord.GetFullFileName(&FileName);
  if (IsUtf16(FileName)) return;
  FILEREADER File(FileName);
  if (!File.IsOpen()) return;

  static const std::set<std::string> Urls = { "url", "doi", "file", "eprint",
    "pdf", "link", "bdsk-url-1", "bdsk-url-2" };
  // The names of months are known without @string.
  ABBREVIATIONS Known = {
    { "jan", "January" }, { "feb", "February" }, { "mar", "March" },
    { "apr", "April" }, { "may", "May" }, { "jun", "June" }, { "jul", "July" },
    { "aug", "August" }, { "sep", "September" }, { "oct", "October" },
    { "nov", "November" }, { "dec", "December" } };
  RECORD TextRecord;
  PFILE Fp = nullptr;
  std::vector<std::pair<GPTYPE, GPTYPE> > Places;
  std::string Type, Error;
  INT Bracket, Last = ' ';
  size_t Unfinished = 0;
  GPTYPE FirstUnfinished = 0, FirstError = 0, Position = 0;
  bool Comments = true;		// whether they have an end
  bool Good = true;
  for (INT c; (c = File.Get()) != EOF; Last = c) {
    // Not one such as that in "name@example.org".
    if (c != '@' || isalnum(Last)) continue;
    const GPTYPE Start = File.GetPosition() - 1;
    if (!ReadStart(&File, &Type, &Bracket)) continue;
    const GPTYPE Inside = File.GetPosition();
    GPTYPE End;
    if (Type == "comment") {
      if (Comments && !SkipEntry(&File, Bracket, true, &End)) {
	Comments = false;
	File.SetPosition(Inside);
      }
      continue;
    }
    if (!SkipEntry(&File, Bracket, false, &End)) {
      if (Unfinished++ == 0) FirstUnfinished = Start;
    }
    if (Type == "preamble") continue;
    const GPTYPE Next = File.GetPosition();
    std::string Entry;
    for (File.SetPosition(Start); File.GetPosition() < End; )
      Entry += (char)File.Get();
    File.SetPosition(Next);

    std::vector<std::pair<std::string, std::string> > Values;
    const bool HadError = !Error.empty();
    ReadEntry(Entry, Known, &Values, &Error);
    if (!HadError && !Error.empty()) FirstError = Start;
    if (Type == "string") {
      for (size_t x = 1; x < Values.size(); x++)
	Known[Small(Values[x].first)] = Values[x].second;
      continue;
    }
    PART Part;
    for (const auto& Value : Values) {
      std::string Text = InUtf8(Value.second);
      if (Urls.count(Small(Value.first))) Text = FromUrl(Text);
      else if (Value.first != "CITEKEY") Text = FromTex(Text);
      AddLine(&Part, FieldName(Value.first), Text);
    }
    if (!Fp) {
      Fp = CreateText(FileRecord, &TextRecord);
      if (!Fp) return;
    }
    const std::string Text = Written(Part);
    const std::string Whole = Text + std::to_string(Entry.size()) + "\n" +
      Entry + "\n";
    if (fwrite(Whole.data(), 1, Whole.size(), Fp) != Whole.size()) Good = false;
    Places.emplace_back(Position, Position + Text.size());
    Position += Whole.size();
  }
  if (Unfinished > 0)
    cout << "Warning: '" << FileName << "': " << Unfinished
	 << " entries have no end, the first one at byte " << FirstUnfinished
	 << ". They are indexed up to the next entry.\n";
  if (!Error.empty())
    cout << "Warning: '" << FileName << "': " << Error.c_str()
	 << " in the entry at byte " << FirstError
	 << ". The rest of the entry is indexed.\n";
  if (!Fp) {
    cout << "Not indexed: '" << FileName << "': there are no entries in it.\n";
    return;
  }
  if (fclose(Fp) != 0 || !Good) {
    TextRecord.GetFullFileName(&FileName);
    perror(FileName);
    return;
  }
  for (const auto& Place : Places)
    AddRecord(TextRecord, Place.first, Place.second);
}


std::string
BIBTEX::FindTitle(const std::vector<VALUE>& Values) const {
  return FIELDDOC::FindTitle(Values);
}


std::string
BIBTEX::GetFull(const RESULT& ResultRecord, const std::string& Text) const {
  STRING FileName;
  ResultRecord.GetFullFileName(&FileName);
  FILEREADER File(FileName);
  if (!File.IsOpen()) return Text;
  File.SetPosition(ResultRecord.GetRecordEnd() + 1);
  std::string Result;
  while (File.Peek() != EOF && isdigit(File.Peek()) && Result.size() < 18)
    Result += (char)File.Get();
  if (Result.empty() || File.Get() != '\n') return Text;
  const unsigned long long Length = strtoull(Result.c_str(), nullptr, 10);
  Result.clear();
  while (Result.size() < Length && File.Peek() != EOF)
    Result += (char)File.Get();
  return Result;
}
