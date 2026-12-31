/*@@@
File:		json.cxx
Description:	Class JSON - JSON data, one record or a list of records
@@@*/

#include <ctype.h>
#include <string.h>

#include "isearch.hxx"
#include "common.hxx"
#include "json.hxx"

/// Whether c is a space or a line end in JSON.
static inline bool IsBlank(const INT c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

/// Whether c can be part of a number, or of true, false and null.
static inline bool IsPlain(const INT c) {
  return c != EOF && !IsBlank(c) && !strchr("{}[],:\"", c);
}


// Reads the text of a record from left to right, piece by piece. The open
// brackets are in a string, not on the stack.
class JSONTEXT {
public:
  enum KIND { NAME, TEXT, PLAIN, OPEN, CLOSE, DONE, WRONG };
  /// A piece of the text. Start and Length leave out the quotes.
  struct PIECE { KIND Kind; size_t Start, Length; };

  /// Reads NewText, which has to stay where it is. Bytes before the piece that
  /// Next() gave last may change.
  JSONTEXT(const CHR* NewText, const size_t NewLength)
    : Text(NewText), Length(NewLength), At(0), Groups(0), Wants(VALUE) { }
  /// The next piece. After DONE or WRONG there is no other.
  PIECE Next();

private:
  enum WANTS { VALUE, NAMEOREND, COLON, COMMAOREND };
  static const size_t MaxGroups = 1000;

  const CHR*  Text;
  size_t      Length, At;
  std::string Open;		// the brackets that are open
  size_t      Groups;		// how many of them are '{'
  WANTS       Wants;
};


JSONTEXT::PIECE
JSONTEXT::Next() {
  for (;;) {
    while (At < Length && IsBlank(Text[At])) At++;
    PIECE Piece = { WRONG, At, 0 };
    if (At == Length) {
      if (Open.empty() && Wants != COLON) Piece.Kind = DONE;
      return Piece;
    }
    const CHR c = Text[At];
    if (Wants == COLON) {
      if (c != ':') return Piece;
      At++;
      Wants = VALUE;
      continue;
    }
    if (c == ',' && Wants == COMMAOREND && !Open.empty()) {
      At++;
      Wants = (Open.back() == '{') ? NAMEOREND : VALUE;
      continue;
    }
    // A comma before the bracket is not correct, but it does no harm.
    if (!Open.empty() && c == (Open.back() == '{' ? '}' : ']') &&
	(Wants == NAMEOREND || Wants == COMMAOREND || c == ']')) {
      Piece.Kind = CLOSE;
      Piece.Length = 1;
      At++;
      if (Open.back() == '{') Groups--;
      Open.pop_back();
      Wants = COMMAOREND;
      return Piece;
    }
    // More than one value side by side, which some programs write.
    if (Wants == COMMAOREND && !Open.empty()) return Piece;

    if (c == '"') {
      size_t End = At + 1;
      while (End < Length && Text[End] != '"') End += (Text[End] == '\\') ? 2 : 1;
      if (End >= Length) return Piece;
      Piece.Start = At + 1;
      Piece.Length = End - Piece.Start;
      Piece.Kind = (Wants == NAMEOREND) ? NAME : TEXT;
      At = End + 1;
      Wants = (Wants == NAMEOREND) ? COLON : COMMAOREND;
      return Piece;
    }
    if (Wants == NAMEOREND) return Piece;
    if (c == '{' || c == '[') {
      // BUGFIX #1 (docs/BUG_CATALOG.md#doctypejsoncxx): each group has a
      // name made of those around it, so a file of 100 KB could need 1 GB.
      if (c == '{' && ++Groups > MaxGroups) return Piece;
      Piece.Kind = OPEN;
      Piece.Length = 1;
      At++;
      Open += c;
      Wants = (c == '{') ? NAMEOREND : VALUE;
      return Piece;
    }
    size_t End = At;
    while (End < Length && IsPlain(Text[End])) End++;
    if (End == At) return Piece;
    Piece.Kind = PLAIN;
    Piece.Length = End - At;
    At = End;
    Wants = COMMAOREND;
    return Piece;
  }
}


/// The text of a string in JSON, with its codes replaced by what they mean.
static std::string Decoded(const CHR* Text, const size_t Length) {
  std::string Result;
  Result.reserve(Length);
  for (size_t x = 0; x < Length; x++) {
    if (Text[x] != '\\' || x + 1 == Length) {
      Result += Text[x];
      continue;
    }
    x++;
    switch (Text[x]) {
    case 'n': Result += '\n'; break;
    case 't': Result += '\t'; break;
    case 'r': Result += '\r'; break;
    case 'b': case 'f': Result += ' '; break;
    case 'u':
      x += ReadJsonEscape(Text + x + 1, Length - x - 1, &Result);
      break;
    default: Result += Text[x];	// a quote, a slash or a backslash
    }
  }
  return Result;
}


JSON::JSON(PIDBOBJ DbParent) : FIELDDOC(DbParent), Suggested(false) {
}


GDT_BOOLEAN
JSON::SkipValue(FILEREADER* File) {
  INT8 Depth = 0;
  do {
    while (IsBlank(File->Peek())) File->Get();
    const INT c = File->Get();
    if (c == EOF) return GDT_FALSE;
    if (c == '"') {
      INT d;
      while ((d = File->Get()) != '"') {
	if (d == '\\') d = File->Get();
	if (d == EOF) return GDT_FALSE;
      }
    } else if (c == '{' || c == '[') {
      Depth++;
    } else if (c == '}' || c == ']') {
      Depth--;
    } else if (IsPlain(c)) {
      while (IsPlain(File->Peek())) File->Get();
    }
  } while (Depth > 0);
  return GDT_TRUE;
}


GDT_BOOLEAN
JSON::NextName(FILEREADER* File, std::string* Name) {
  INT c;
  while (IsBlank(c = File->Peek()) || c == ',') File->Get();
  if (c != '"') return GDT_FALSE;
  File->Get();
  std::string Found;
  while ((c = File->Get()) != '"') {
    if (c == EOF) return GDT_FALSE;
    Found += (char)c;
    if (c == '\\') Found += (char)File->Get();
  }
  *Name = Decoded(Found.data(), Found.size());
  while (IsBlank(File->Peek())) File->Get();
  if (File->Get() != ':') return GDT_FALSE;
  while (IsBlank(File->Peek())) File->Get();
  return GDT_TRUE;
}


void
JSON::SuggestList(FILEREADER* File, const STRING& FileName) {
  const INT8 Enough = 10;	// fewer may well belong together
  while (IsBlank(File->Peek())) File->Get();
  if (Suggested || File->Get() != '{') return;
  INT8 Most = 0;
  std::string Name, Best;
  while (NextName(File, &Name)) {
    if (File->Peek() != '[') {
      if (!SkipValue(File)) return;
      continue;
    }
    File->Get();
    INT8 Count = 0;
    INT c;
    for (;;) {
      while (IsBlank(c = File->Peek()) || c == ',') File->Get();
      if (c == EOF) return;
      if (c == ']') break;
      if (!SkipValue(File)) return;
      Count++;
    }
    File->Get();
    if (Count > Most) {
      Most = Count;
      Best = Name;
    }
  }
  if (Most < Enough) return;
  Suggested = true;
  cout << "Note: '" << FileName << "' is one document. With -o \"records="
       << Best.c_str() << "\", each of the " << Most
       << " parts of that list is one.\n";
}


GDT_BOOLEAN
JSON::FindList(FILEREADER* File, const std::string& Path) {
  const size_t Dot = Path.find('.');
  const std::string Name = FieldName(Path.substr(0, Dot));
  while (IsBlank(File->Peek())) File->Get();
  if (File->Peek() != '{') return GDT_FALSE;
  File->Get();
  std::string Found;
  while (NextName(File, &Found)) {
    if (FieldName(Found) == Name) {
      if (Dot != std::string::npos)
	return FindList(File, Path.substr(Dot + 1));
      return File->Peek() == '[' ? GDT_TRUE : GDT_FALSE;
    }
    if (!SkipValue(File)) return GDT_FALSE;
  }
  return GDT_FALSE;
}


void
JSON::ParseRecords(const RECORD& FileRecord) {
  STRING FileName;
  FileRecord.GetFullFileName(&FileName);
  if (IsUtf16(FileName)) return;
  FILEREADER File(FileName);
  if (!File.IsOpen()) return;

  const GPTYPE Begin = File.GetPosition();
  const std::string Path = GetOption("records");
  bool InList = false;
  if (!Path.empty()) {
    InList = FindList(&File, Path);
    if (!InList) {
      cout << "Warning: there is no list '" << Path.c_str() << "' in '"
	   << FileName << "'. The file is indexed without the option.\n";
      File.SetPosition(Begin);
    }
  }
  const bool OnlyList = InList;
  INT8 Records = 0;
  if (InList) File.Get();
  INT c;
  for (;;) {
    while (IsBlank(c = File.Peek()) || c == ',') File.Get();
    if (c == EOF) break;
    if (!InList && c == '[') {
      File.Get();
      InList = true;
      continue;
    }
    if (InList && c == ']') {
      File.Get();
      InList = false;
      if (OnlyList) break;
      continue;
    }
    const GPTYPE Start = File.GetPosition();
    // If a bracket is missing, what is left of the file is one record.
    SkipValue(&File);
    if (File.GetPosition() > Start) {
      AddRecord(FileRecord, Start, File.GetPosition());
      Records++;
    }
  }
  if (Records == 1 && Path.empty()) {
    File.SetPosition(Begin);
    SuggestList(&File, FileName);
  }
}


void
JSON::FindValues(const STRING&, const std::string& Text,
		 std::vector<VALUE>* Values, std::string* Error) {
  // For each open bracket: the length of the name before it, and its place in
  // Values, or -1 if it is not there.
  struct LEVEL { size_t Name; INT8 Group; };
  std::vector<LEVEL> Levels;
  std::string Name;		// of the next value, with those around it
  JSONTEXT Json(Text.data(), Text.size());
  for (;;) {
    const JSONTEXT::PIECE Piece = Json.Next();
    switch (Piece.Kind) {
    case JSONTEXT::DONE:
    case JSONTEXT::WRONG:
      if (Piece.Kind == JSONTEXT::WRONG)
	*Error = "wrong JSON at byte " + std::to_string(Piece.Start);
      // Groups without an end.
      for (const LEVEL& Level : Levels)
	if (Level.Group >= 0) {
	  VALUE& Group = (*Values)[(size_t)Level.Group];
	  Group.Length = Piece.Start - Group.Start;
	  Group.Text = Text.substr(Group.Start, Group.Length);
	}
      return;
    case JSONTEXT::NAME:
      Name.resize(Levels.back().Name);
      if (!Name.empty()) Name += '.';
      Name += FieldName(Decoded(&Text[Piece.Start], Piece.Length));
      break;
    case JSONTEXT::OPEN: {
      LEVEL Level = { Name.size(), -1 };
      // The values in a list have the name of the list.
      if (Text[Piece.Start] == '{' && !Name.empty()) {
	Level.Group = (INT8)Values->size();
	const VALUE Group = { Name, Piece.Start, 0, "", true };
	Values->push_back(Group);
      }
      Levels.push_back(Level);
      break;
    }
    case JSONTEXT::CLOSE: {
      const LEVEL Level = Levels.back();
      Levels.pop_back();
      Name.resize(Level.Name);
      if (Level.Group >= 0) {
	VALUE& Group = (*Values)[(size_t)Level.Group];
	Group.Length = Piece.Start + 1 - Group.Start;
	Group.Text = Text.substr(Group.Start, Group.Length);
      }
      break;
    }
    case JSONTEXT::TEXT:
    case JSONTEXT::PLAIN: {
      const CHR* Found = Text.data() + Piece.Start;
      const bool IsNull = Piece.Kind == JSONTEXT::PLAIN && Piece.Length == 4 &&
	memcmp(Found, "null", 4) == 0;
      if (!IsNull) {
	// A record that is a text or a number has no name.
	const VALUE Value = { Name.empty() ? "VALUE" : Name, Piece.Start,
			      Piece.Length, Decoded(Found, Piece.Length), false };
	Values->push_back(Value);
      }
      if (!Levels.empty()) Name.resize(Levels.back().Name);
      break;
    }
    }
  }
}


bool
JSON::ReadValue(const std::string& Type, const std::string& Text,
		DOUBLE* Numbers) const {
  return FIELDDOC::ReadValue(Type, Decoded(Text.data(), Text.size()), Numbers);
}


void
JSON::ReplaceWithSpace(PCHR data, INT length) {
  JSONTEXT Json(data, (size_t)length);
  for (;;) {
    const JSONTEXT::PIECE Piece = Json.Next();
    if (Piece.Kind == JSONTEXT::DONE || Piece.Kind == JSONTEXT::WRONG) break;
    const PCHR Text = data + Piece.Start;
    if (Piece.Kind == JSONTEXT::NAME ||
	(Piece.Kind == JSONTEXT::PLAIN && Piece.Length == 4 &&
	 memcmp(Text, "null", 4) == 0)) {
      memset(Text, ' ', Piece.Length);
    } else if (Piece.Kind == JSONTEXT::TEXT) {
      for (size_t x = 0; x + 1 < Piece.Length; x++) {
	if (Text[x] != '\\') continue;
	std::string Letter;
	const INT Digits = (Text[x+1] == 'u')
	  ? ReadJsonEscape(Text + x + 2, Piece.Length - x - 2, &Letter) : 0;
	memset(Text + x, ' ', 2 + Digits);
	x += 1 + Digits;
      }
    }
  }
  DOCTYPE::ReplaceWithSpace(data, length);
}


void
JSON::FindEscapes(const CHR* Text, const INT Length,
		  std::vector<TEXTESCAPE>* Escapes) {
  JSONTEXT Json(Text, (size_t)Length);
  for (;;) {
    const JSONTEXT::PIECE Piece = Json.Next();
    if (Piece.Kind == JSONTEXT::DONE || Piece.Kind == JSONTEXT::WRONG) return;
    if (Piece.Kind != JSONTEXT::TEXT) continue;
    const size_t End = Piece.Start + Piece.Length;
    for (size_t x = Piece.Start; x + 1 < End; x++) {
      if (Text[x] != '\\') continue;
      if (Text[x+1] == 'u') {
	TEXTESCAPE Escape;
	const INT Digits = ReadJsonEscape(Text + x + 2, End - x - 2, &Escape.Text);
	if (Digits > 0) {
	  Escape.Start = (INT)x;
	  Escape.Length = 2 + Digits;
	  Escapes->push_back(Escape);
	  x += Digits;
	}
      }
      x++;
    }
  }
}
