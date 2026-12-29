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


BIBTEX::BIBTEX(PIDBOBJ DbParent) : FIELDDOC(DbParent) {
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


/// Reads the next piece of the value of a field, and goes past it. Returns the
/// text for it, as people read it: nothing for a brace, and the letter for a
/// command such as \"o. The text is never longer than the piece. This is not
/// all of TeX, but what names and titles have in them. The value of a field
/// such as "url" is no TeX and only has "\" before some signs.
static std::string
ReadPiece(const std::string& Text, const bool IsUrl, size_t* Position) {
  size_t& At = *Position;
  const char c = Text[At++];
  const char Next = (At < Text.size()) ? Text[At] : '\0';
  if (c == '{' || c == '}') return "";
  if (IsUrl) {
    if (c != '\\' || Next == '\0' || !strchr("&%$#_~", Next))
      return std::string(1, c);
    At++;
    return std::string(1, Next);
  }
  if (c == '$') return "";
  if (c == '~') return " ";
  if (c == '-') {
    while (At < Text.size() && Text[At] == '-') At++;
    return "-";
  }
  if ((c == '`' || c == '\'') && Next == c) {
    At++;
    return "\"";
  }
  if (c != '\\') return std::string(1, c);

  std::string Result;
  const std::string Name = ReadCommand(Text, &At);
  const auto Sign = Signs.find(Name);
  if (Name.size() == 1 && strchr("'`^\"~=.uvHrckdb", Name[0])) {
    SkipBlanks(Text, &At);
    if (At < Text.size() && Text[At] == '{') At++;
    SkipBlanks(Text, &At);
    char Letter = (At < Text.size()) ? Text[At] : '}';
    if (Letter == '}')		// the sign by itself
      return isalpha((UCHR)Name[0]) ? "" : Name;
    if (Letter == '\\') {	// an i or j without its dot
      size_t After = At + 1;
      const std::string Dotless = ReadCommand(Text, &After);
      if (Dotless != "i" && Dotless != "j") return "";
      Letter = Dotless[0];
      At = After;
    } else if (isalpha((UCHR)Letter)) {
      At++;
    } else {
      return "";
    }
    const UINT4 Both = AccentedLetter(Name[0], Letter);
    if (Both != 0) AppendUtf8(Both, &Result);
    else Result = Letter;
  } else if (Sign != Signs.end()) {
    Result = Sign->second;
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
    if (strchr("&%$#_{}", Name[0])) Result = Name;
    else if (!strchr("-/@!", Name[0])) Result = " ";
  } else if (At >= Text.size() || Text[At] != '{' ||
	     Text.compare(At, 2, "{}") == 0) {
    // Such as \alpha or \TeX{}. If there is something in the "{", that is
    // the text.
    Result = Name;
    if (At < Text.size() && isalnum((UCHR)Text[At])) Result += ' ';
  }
  return Result;
}


/// The text for the value of a field, on one line.
static std::string
AsText(const std::string& Value, const bool IsUrl) {
  std::string Result;
  for (size_t At = 0; At < Value.size(); )
    for (const char c : ReadPiece(Value, IsUrl, &At)) {
      if (!isspace((UCHR)c)) Result += c;
      else if (!Result.empty() && Result.back() != ' ') Result += ' ';
    }
  if (!Result.empty() && Result.back() == ' ') Result.pop_back();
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


/// Whether a field has an address in it, which is no TeX.
static bool
IsAddress(const std::string& Name) {
  static const char* const Names[] = { "url", "doi", "file", "eprint", "pdf",
    "link", "bdsk-url-1", "bdsk-url-2" };
  for (const char* Known : Names)
    if (StrCaseCmp(Name.c_str(), Known) == 0) return true;
  return false;
}


// BUGFIX #7 (docs/BUG_CATALOG.md#doctypebibtexcxx): only a title in quotes was
// found, and "title" was also found in names such as "booktitle".
void
BIBTEX::ReadEntry(const std::string& Text, std::vector<FIELD>* Fields,
		  std::string* Error) {
  const size_t Open = Text.find_first_of("{(");
  if (Text.empty() || Text[0] != '@' || Open == std::string::npos) return;
  const char Last = (Text[Open] == '{') ? '}' : ')';
  size_t Start = 1, End = Open;
  SkipBlanks(Text, &Start);
  while (End > Start && isspace((UCHR)Text[End-1])) End--;
  Fields->push_back({ "ENTRYTYPE", { { Start, End } }, false });
  size_t At = Text.find_first_of(std::string(",=") + Last, Open + 1);
  if (At == std::string::npos) At = Text.size();
  if (At < Text.size() && Text[At] == '=') At = Open;	// it has no name
  else Fields->push_back({ "CITEKEY", { { Open + 1, At } }, false });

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
      Fields->push_back({ "", { { NameStart, At } }, true });
      continue;
    }
    FIELD Field = { FieldName(Name), {}, !IsAddress(Name) };
    // The pieces of a value have a "#" between them.
    do {
      At++;
      SkipBlanks(Text, &At);
      if (At >= Text.size()) break;
      Start = At;
      if (Text[At] == '{' || Text[At] == '"') {
	At = EndOfValue(Text, At);
	Field.Pieces.emplace_back(Start + 1, At);
	if (At < Text.size()) At++;
      } else {
	while (At < Text.size() && !isspace((UCHR)Text[At]) &&
	       Text[At] != ',' && Text[At] != '#' && Text[At] != Last) At++;
	Field.Pieces.emplace_back(Start, At);
      }
      SkipBlanks(Text, &At);
    } while (At < Text.size() && Text[At] == '#');
    if (!Field.Pieces.empty()) Fields->push_back(Field);
    if (At < Text.size() && Text[At] != ',' && Text[At] != Last) {
      if (Error->empty())
	*Error = "there is no comma after the value of " + Name;
      At--;			// as if it were there
    }
  }
}


void
BIBTEX::ParseRecords(const RECORD& FileRecord) {
  STRING FileName;
  FileRecord.GetFullFileName(&FileName);
  if (IsUtf16(FileName)) return;
  FILEREADER File(FileName);
  if (!File.IsOpen()) return;

  std::string Type;
  INT Bracket, Last = ' ';
  size_t Entries = 0, Unfinished = 0;
  GPTYPE FirstUnfinished = 0;
  bool Comments = true;		// whether they have an end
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
    if (Type == "preamble" || Type == "string") continue;
    AddRecord(FileRecord, Start, End);
    Entries++;
  }
  if (Unfinished > 0)
    cout << "Warning: '" << FileName << "': " << Unfinished
	 << " entries have no end, the first one at byte " << FirstUnfinished
	 << ". They are indexed up to the next entry.\n";
  if (Entries == 0)
    cout << "Not indexed: '" << FileName << "': there are no entries in it.\n";
}


void
BIBTEX::FindValues(const STRING&, const std::string& Text,
		   std::vector<VALUE>* Values, std::string* Error) {
  std::vector<FIELD> Fields;
  ReadEntry(Text, &Fields, Error);
  for (const FIELD& Field : Fields) {
    if (Field.Name.empty()) continue;
    VALUE Value;
    Value.Name = Field.Name;
    Value.Start = Field.Pieces.front().first;
    Value.Length = Field.Pieces.back().second - Value.Start;
    Value.IsGroup = false;
    std::string Whole;
    for (const auto& Piece : Field.Pieces)
      Whole += Text.substr(Piece.first, Piece.second - Piece.first);
    Whole = InUtf8(Whole);
    Value.Text = AsText(Whole, !Field.IsTex);
    Values->push_back(Value);
  }
}


void
BIBTEX::ReplaceWithSpace(PCHR data, INT length) {
  const std::string Text((const char*)data, (size_t)length);
  std::vector<FIELD> Fields;
  std::string Error;
  ReadEntry(Text, &Fields, &Error);
  if (!Fields.empty()) memset(data, ' ', Text.size());
  for (const FIELD& Field : Fields)
    for (const auto& Piece : Field.Pieces)
      for (size_t x = Piece.first; x < Piece.second; x++) {
	if (Text[x] == '\\' && Field.IsTex) {
	  // The name of a command is no word.
	  while (x + 1 < Piece.second && isalpha((UCHR)Text[x+1])) x++;
	} else {
	  data[x] = Text[x];
	}
      }
  DOCTYPE::ReplaceWithSpace(data, length);
}


// BUGFIX #8 (docs/BUG_CATALOG.md#doctypebibtexcxx): the words were indexed as
// they are in the file, so "G{\"o}del" was "g" and "del".
void
BIBTEX::FindEscapes(const CHR* Text, const INT Length,
		    std::vector<TEXTESCAPE>* Escapes) {
  const std::string Entry((const char*)Text, (size_t)Length);
  std::vector<FIELD> Fields;
  std::string Error;
  ReadEntry(Entry, &Fields, &Error);
  for (const FIELD& Field : Fields)
    for (const auto& Piece : Field.Pieces) {
      const std::string Value = Entry.substr(Piece.first,
					     Piece.second - Piece.first);
      for (size_t At = 0; At < Value.size(); ) {
	const size_t Start = At;
	const std::string Meaning = ReadPiece(Value, !Field.IsTex, &At);
	if (Value.compare(Start, At - Start, Meaning) != 0)
	  Escapes->push_back({ (INT)(Piece.first + Start), (INT)(At - Start),
			       Meaning });
      }
    }
}
