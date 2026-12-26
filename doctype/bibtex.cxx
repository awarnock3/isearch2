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
#include <string.h>

#include "isearch.hxx"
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


void
BIBTEX::ParseRecords(const RECORD& FileRecord) {
  STRING FileName;
  FileRecord.GetFullFileName(&FileName);
  if (IsUtf16(FileName)) return;
  FILEREADER File(FileName);
  if (!File.IsOpen()) return;

  std::string Type;
  INT Bracket, Last = ' ';
  size_t Count = 0, Unfinished = 0;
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
    if (Type == "string" || Type == "preamble") continue;
    AddRecord(FileRecord, Start, End);
    Count++;
  }
  if (Unfinished > 0)
    cout << "Warning: '" << FileName << "': " << Unfinished
	 << " entries have no end, the first one at byte " << FirstUnfinished
	 << ". They are indexed up to the next entry.\n";
  if (Count == 0)
    cout << "Not indexed: '" << FileName << "': there are no entries in it.\n";
}


/// Goes past blanks.
static void
SkipBlanks(const std::string& Text, size_t* At) {
  while (*At < Text.size() && isspace((UCHR)Text[*At])) ++*At;
}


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


/// Adds a piece of a value as people want to see it: without the braces, and
/// with one blank for several.
static void
AddPiece(const std::string& Piece, std::string* Value) {
  for (const char c : Piece) {
    if (c == '{' || c == '}') continue;
    if (!isspace((UCHR)c)) *Value += c;
    else if (!Value->empty() && Value->back() != ' ') *Value += ' ';
  }
}


// BUGFIX #7 (docs/BUG_CATALOG.md#doctypebibtexcxx): only a title in quotes was
// found, and "title" was also found in names such as "booktitle".
void
BIBTEX::FindValues(const STRING&, const std::string& Text,
		   std::vector<VALUE>* Values, std::string* Error) {
  const size_t Open = Text.find_first_of("{(");
  if (Text.empty() || Text[0] != '@' || Open == std::string::npos) return;
  const char Last = (Text[Open] == '{') ? '}' : ')';
  auto AddValue = [&](const char* Name, size_t Start, size_t End) {
    while (Start < End && isspace((UCHR)Text[Start])) Start++;
    while (End > Start && isspace((UCHR)Text[End-1])) End--;
    const VALUE Value = { Name, Start, End - Start,
			  Text.substr(Start, End - Start), false };
    Values->push_back(Value);
  };
  AddValue("ENTRYTYPE", 1, Open);
  size_t At = Text.find_first_of(std::string(",=") + Last, Open + 1);
  if (At == std::string::npos) At = Text.size();
  if (At < Text.size() && Text[At] == '=') At = Open;	// it has no name
  else AddValue("CITEKEY", Open + 1, At);

  while (At < Text.size() && Text[At] != Last) {
    At++;			// the comma
    SkipBlanks(Text, &At);
    if (At >= Text.size() || Text[At] == Last) break;
    if (Text[At] == ',') continue;
    const size_t Name = At;
    while (At < Text.size() && !isspace((UCHR)Text[At]) &&
	   !strchr("=,{}()\"#", Text[At])) At++;
    const size_t NameEnd = At;
    SkipBlanks(Text, &At);
    if (NameEnd == Name || At >= Text.size() || Text[At] != '=') {
      if (Error->empty()) *Error = "there is something other than name = value";
      // Go on after the next comma.
      while (At < Text.size() && Text[At] != ',' && Text[At] != Last) {
	if (Text[At] == '{' || Text[At] == '"') At = EndOfValue(Text, At);
	if (At < Text.size()) At++;
      }
      continue;
    }
    VALUE Value = { FieldName(Text.substr(Name, NameEnd - Name)), 0, 0, "",
		    false };
    bool First = true;
    size_t End = At;
    // The pieces of a value have a "#" between them.
    do {
      At++;
      SkipBlanks(Text, &At);
      if (At >= Text.size()) break;
      size_t Start = At;
      if (Text[At] == '{' || Text[At] == '"') {
	Start++;
	End = At = EndOfValue(Text, At);
	if (At < Text.size()) At++;
      } else {
	while (At < Text.size() && !isspace((UCHR)Text[At]) &&
	       Text[At] != ',' && Text[At] != '#' && Text[At] != Last) At++;
	End = At;
      }
      if (First) Value.Start = Start;
      First = false;
      AddPiece(Text.substr(Start, End - Start), &Value.Text);
      SkipBlanks(Text, &At);
    } while (At < Text.size() && Text[At] == '#');
    if (First) break;
    while (End > Value.Start && isspace((UCHR)Text[End-1])) End--;
    while (Value.Start < End && isspace((UCHR)Text[Value.Start])) Value.Start++;
    Value.Length = End - Value.Start;
    if (!Value.Text.empty() && Value.Text.back() == ' ') Value.Text.pop_back();
    if (Value.Length > 0) Values->push_back(Value);
    if (At < Text.size() && Text[At] != ',' && Text[At] != Last) {
      if (Error->empty())
	*Error = "there is no comma after the value of " + Value.Name;
      At--;			// as if it were there
    }
  }
}
