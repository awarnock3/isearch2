/*@@@
File:		zipdoc.cxx
Description:	Class ZIPDOC - what document types in ZIP files have in common
@@@*/

#include <ctype.h>
#include <filesystem>
#include <string.h>

#include "isearch.hxx"
#include "common.hxx"
#include "zipdoc.hxx"


// ------------------------------------------------------------ TEXTWRITER

TEXTWRITER::TEXTWRITER()
  : Paragraph(0), Lines(0), Level(0), Cells(0), Indent(0), Blank(false),
    NewCell(false) {
}


void
TEXTWRITER::Put(const char* Letter, const size_t Length) {
  if (Text.empty()) {
    Lines = 1;
  } else if (NewCell && Cells > 1) {
    Text += " | ";
  } else if (Lines > 0) {
    Text.append((size_t)Lines, '\n');
  } else if (Blank) {
    Text += ' ';
  }
  if (Lines > 0 && !(NewCell && Cells > 1 && !Text.empty())) {
    Paragraph = Text.size();
    if (Level > 0) {
      Text.append((size_t)Level, '#');
      Text += ' ';
    }
    Text.append((size_t)Indent, ' ');
  }
  // Only a heading begins with this.
  if (*Letter == '#' && (Text.empty() || Text.back() == '\n')) Text += ' ';
  Text.append(Letter, Length);
  Lines = Indent = 0;
  Blank = NewCell = false;
}


void
TEXTWRITER::Add(const std::string& Piece, const bool AsItIs) {
  for (size_t x = 0; x < Piece.size(); ) {
    const UCHR c = (UCHR)Piece[x];
    const INT Found = Utf8Length(Piece.data() + x, Piece.size() - x);
    const size_t Size = Found ? (size_t)Found : 1;
    if (Piece.compare(x, 2, "\xC2\xAD") == 0 ||
	Piece.compare(x, 3, "\xEF\xBB\xBF") == 0) {
      // A place where a word may be divided is not the end of the word.
    } else if (AsItIs && c == '\n') {
      Indent = 0;
      if (Level > 0) Blank = true;
      else if (Lines < 2 && !Text.empty()) Lines++;
    } else if (c <= ' ' || c == 127 || Piece.compare(x, 2, "\xC2\xA0") == 0) {
      if (!AsItIs || Text.empty() || Level > 0 || NewCell || c == '\r')
	Blank = true;
      else if (Lines == 0) Text += ' ';
      else if (Indent < 80) Indent++;
    } else {
      Put(Piece.data() + x, Size);
    }
    x += Size;
  }
}


void
TEXTWRITER::Break(const INT NewLines) {
  // A heading has to stay on its line.
  if (Level > 0 || NewCell) Blank = true;
  else if (NewLines > Lines) Lines = NewLines;
}


void
TEXTWRITER::Heading(const INT NewLevel) {
  Break(2);
  Level = NewCell ? 0 : NewLevel;
}


void
TEXTWRITER::EndHeading() {
  Level = 0;
  Break(2);
}


void
TEXTWRITER::Row() {
  // The paragraph in its last cell does not end with an empty line.
  if (Cells > 0) Lines = 1;
  NewCell = false;
  Cells = 0;
  Break(1);
}


void
TEXTWRITER::Cell() {
  // The end of the paragraph in the cell before is not the end of the line.
  Cells++;
  NewCell = true;
}


size_t
TEXTWRITER::GetParagraph() const {
  return (Lines > 0) ? Text.size() : Paragraph;
}


// ---------------------------------------------------------------- ZIPDOC

/// Text on one line, without blanks at its ends.
static std::string
OneLine(const std::string& Text) {
  TEXTWRITER Writer;
  Writer.Add(Text);
  std::string Result = Writer.GetText();
  if (!Result.empty() && Result[0] == ' ') Result.erase(0, 1);
  return Result;
}


TEXTDOC::TEXTDOC(PIDBOBJ DbParent) : FIELDDOC(DbParent) {
}


PFILE
TEXTDOC::CreateText(const RECORD& FileRecord, RECORD* TextRecord) const {
  STRING FileName, PathName, Stem;
  *TextRecord = FileRecord;
  Db->ComposeDbFn(&Stem, "");
  FileRecord.GetPathName(&PathName);
  PathName = UnpackedPath(Stem, PathName);
  TextRecord->SetPathName(PathName);
  FileRecord.GetFileName(&FileName);
  FileName.Cat(UnpackedExtension);
  TextRecord->SetFileName(FileName);
  TextRecord->GetFullFileName(&FileName);
  std::error_code Problem;
  std::filesystem::create_directories((const CHR*)PathName, Problem);
  // The old file, if there is one, can also be in the database that is searched
  // meanwhile (see DBCOPY), so it is replaced and not written to.
  std::filesystem::remove((const CHR*)FileName, Problem);
  PFILE Fp = fopen(FileName, "wb");
  if (!Fp) perror(FileName);
  return Fp;
}


std::string
TEXTDOC::Written(const PART& Part) {
  std::string Result;
  for (const auto& Line : Part.Head)
    Result += Line.first + ": " + Line.second + "\n";
  return Result + "\n" + Part.Text + "\n";
}


ZIPDOC::ZIPDOC(PIDBOBJ DbParent) : TEXTDOC(DbParent) {
}


void
TEXTDOC::AddLine(PART* Part, const std::string& Name, const std::string& Value) {
  const std::string Line = OneLine(Value);
  if (!Line.empty()) Part->Head.emplace_back(Name, Line);
}


std::string
ZIPDOC::ReadElement(XMLTEXT* Xml) {
  std::string Result;
  for (INT Depth = 1; Depth > 0; ) {
    const XMLTEXT::KIND Kind = Xml->Next();
    if (Kind == XMLTEXT::DONE) break;
    if (Kind == XMLTEXT::OPEN) Depth++;
    if (Kind == XMLTEXT::CLOSE) Depth--;
    if (Kind == XMLTEXT::TEXT) Result += Xml->GetText();
  }
  return OneLine(Result);
}


std::string
ZIPDOC::OnlyDate(const std::string& Value) {
  return (Value.size() > 10 && Value[10] == 'T') ? Value.substr(0, 10) : Value;
}


std::string
ZIPDOC::Resolve(const std::string& From, const std::string& Link,
		std::string* Fragment) {
  std::string Plain;
  for (size_t x = 0; x < Link.size(); x++) {
    if (Link[x] == '%' && x + 2 < Link.size() && isxdigit((UCHR)Link[x+1]) &&
	isxdigit((UCHR)Link[x+2])) {
      Plain += (char)std::stoi(Link.substr(x + 1, 2), nullptr, 16);
      x += 2;
    } else if (Link[x] == '#') {
      if (Fragment) *Fragment = Link.substr(x + 1);
      break;
    } else {
      Plain += Link[x];
    }
  }
  if (Plain.empty()) return From;
  const size_t Slash = From.rfind('/');
  if (Plain[0] != '/' && Slash != std::string::npos)
    Plain.insert(0, From, 0, Slash + 1);

  std::string Result;
  for (size_t x = 0; x < Plain.size(); ) {
    size_t End = Plain.find('/', x);
    if (End == std::string::npos) End = Plain.size();
    const std::string Step = Plain.substr(x, End - x);
    if (Step == "..") {
      const size_t Last = Result.rfind('/');
      Result.resize(Last == std::string::npos ? 0 : Last);
    } else if (!Step.empty() && Step != ".") {
      if (!Result.empty()) Result += '/';
      Result += Step;
    }
    x = End + 1;
  }
  return Result;
}


void
ZIPDOC::ParseRecords(const RECORD& FileRecord) {
  STRING FileName;
  FileRecord.GetFullFileName(&FileName);
  ZIPFILE Zip(FileName);
  std::vector<PART> Parts;
  std::string Error = Zip.GetError();
  if (Error.empty()) Unpack(&Zip, &Parts, &Error);
  if (Parts.empty()) {
    if (Error.empty()) Error = "there is no text in it";
    cout << "Not indexed: '" << FileName << "': " << Error.c_str() << ".\n";
    return;
  }
  if (!Error.empty())
    cout << "Warning: '" << FileName << "': " << Error.c_str()
	 << ". The rest is indexed.\n";

  RECORD TextRecord;
  PFILE Fp = CreateText(FileRecord, &TextRecord);
  if (!Fp) return;
  std::vector<std::pair<GPTYPE, GPTYPE> > Places;
  GPTYPE Position = 0;
  bool Good = true;
  for (const PART& Part : Parts) {
    const std::string Text = Written(Part);
    if (fwrite(Text.data(), 1, Text.size(), Fp) != Text.size()) Good = false;
    Places.emplace_back(Position, Position + Text.size());
    Position += Text.size();
  }
  if (fclose(Fp) != 0 || !Good) {
    TextRecord.GetFullFileName(&FileName);
    perror(FileName);
    return;
  }
  for (const auto& Place : Places)
    AddRecord(TextRecord, Place.first, Place.second);
}


/// The length of the name at the start of a line such as "Title: Moby Dick", or
/// 0 if there is none. Next is where the line after it begins.
static size_t
NameOfLine(const CHR* Text, const size_t Length, const size_t At, size_t* Next) {
  const void* End = memchr(Text + At, '\n', Length - At);
  const size_t Stop = End ? (size_t)((const CHR*)End - Text) : Length;
  *Next = End ? Stop + 1 : Length;
  const void* Colon = memchr(Text + At, ':', Stop - At);
  return Colon ? (size_t)((const CHR*)Colon - Text) - At : 0;
}


void
TEXTDOC::FindValues(const STRING&, const std::string& Text,
		   std::vector<VALUE>* Values, std::string*) {
  size_t At = 0, Next = 0;
  for (; At < Text.size() && Text[At] != '\n'; At = Next) {
    const size_t Length = NameOfLine(Text.data(), Text.size(), At, &Next);
    if (Length == 0) continue;
    size_t End = (Text[Next-1] == '\n') ? Next - 1 : Next;
    const size_t Start = std::min(At + Length + 2, End);
    const VALUE Value = { FieldName(Text.substr(At, Length)), Start,
			  End - Start, Text.substr(Start, End - Start), false };
    Values->push_back(Value);
  }
  if (++At >= Text.size()) return;
  VALUE Body = { "TEXT", At, Text.size() - At, Text.substr(At), true };
  if (Body.Text.back() == '\n') {
    Body.Text.pop_back();
    Body.Length--;
  }
  if (Body.Length > 0) Values->push_back(Body);
  for (; At < Text.size(); At = Next) {
    const size_t Found = Text.find('\n', At);
    const size_t End = (Found == std::string::npos) ? Text.size() : Found;
    Next = End + 1;
    if (Text[At] != '#') continue;
    const size_t Start = Text.find_first_not_of("# ", At);
    if (Start == std::string::npos || Start >= End) continue;
    const VALUE Value = { "HEADING", Start, End - Start,
			  Text.substr(Start, End - Start), false };
    Values->push_back(Value);
  }
}


std::string
ZIPDOC::FindTitle(const std::vector<VALUE>& Values) const {
  std::string Title, Chapter, Heading, Line;
  for (const VALUE& Value : Values) {
    if (Value.Name == "TITLE" && Title.empty()) Title = Value.Text;
    if (Value.Name == "CHAPTER") Chapter = Value.Text;
    if (Value.Name == "HEADING" && Heading.empty()) Heading = Value.Text;
    if (Value.Name == "TEXT") Line = Value.Text.substr(0, Value.Text.find('\n'));
  }
  if (Title.empty()) Title = Heading.empty() ? Line : Heading;
  // There has to be room for the chapter.
  if (Chapter.empty() || Chapter == Title) return Title;
  return Shortened(Title, 60) + ": " + Chapter;
}


void
TEXTDOC::ReplaceWithSpace(PCHR data, INT length) {
  const size_t Length = (size_t)length;
  size_t Next = 0;
  for (size_t At = 0; At < Length && data[At] != '\n'; At = Next)
    memset(data + At, ' ', NameOfLine(data, Length, At, &Next));
  DOCTYPE::ReplaceWithSpace(data, length);
}
