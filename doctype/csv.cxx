/*@@@
File:		csv.cxx
Description:	Class CSV - tables with commas, semicolons or tabs
@@@*/

#include <algorithm>
#include <ctype.h>
#include <string.h>

#include "isearch.hxx"
#include "common.hxx"
#include "csv.hxx"

// A first row longer than this is not one.
static const size_t MaxHeader = 1000000;


CSV::CSV(PIDBOBJ DbParent) : FIELDDOC(DbParent), Delimiter(','), FirstRow(0) {
}


void
CSV::SkipLineEnds(FILEREADER* File) {
  while (File->Peek() == '\n' || File->Peek() == '\r') File->Get();
}


GDT_BOOLEAN
CSV::SkipRow(FILEREADER* File, const bool LongValues) const {
  bool First = true;		// in a value
  bool Quoted = false;
  INT c;
  while ((c = File->Peek()) != EOF) {
    if (Quoted) {
      if (c == '"') {
	File->Get();
	if (File->Peek() != '"') {
	  Quoted = false;
	  continue;
	}
      } else if (!LongValues && (c == '\n' || c == '\r')) {
	return GDT_FALSE;
      }
    } else if (c == '\n' || c == '\r') {
      return GDT_FALSE;
    } else if (c == (UCHR)Delimiter) {
      First = true;
    } else if (First && c == '"') {
      Quoted = true;
      First = false;
    } else if (c != ' ') {
      First = false;
    }
    File->Get();
  }
  return Quoted ? GDT_TRUE : GDT_FALSE;
}


void
CSV::SplitRow(const std::string& Text, std::vector<VALUE>* Values) const {
  size_t x = 0;
  for (;;) {
    VALUE Value = { "", x, 0, "", false };
    size_t Quote = x;
    while (Quote < Text.size() && Text[Quote] == ' ' && Delimiter != ' ') Quote++;
    if (Quote < Text.size() && Text[Quote] == '"') {
      Value.Start = Quote + 1;
      for (x = Quote + 1; x < Text.size(); x++) {
	if (Text[x] == '"') {
	  if (x + 1 >= Text.size() || Text[x+1] != '"') break;
	  x++;			// two quotes stand for one
	}
	Value.Text += Text[x];
      }
      Value.Length = std::min(x, Text.size()) - Value.Start;
      while (x < Text.size() && Text[x] != Delimiter) x++;
    } else {
      while (x < Text.size() && Text[x] != Delimiter) x++;
      size_t End = x;
      while (Value.Start < End && isspace((UCHR)Text[Value.Start])) Value.Start++;
      while (End > Value.Start && isspace((UCHR)Text[End-1])) End--;
      Value.Length = End - Value.Start;
      Value.Text = Text.substr(Value.Start, Value.Length);
    }
    Values->push_back(Value);
    if (x >= Text.size()) return;
    x++;
  }
}


void
CSV::ReadLayout(const STRING& FileName) {
  if (FileName.Equals(LayoutFile)) return;
  LayoutFile = FileName;
  Names.clear();
  Delimiter = '\0';

  FILEREADER File(FileName);
  if (!File.IsOpen()) return;
  SkipLineEnds(&File);
  FirstRow = File.GetPosition();

  std::string Option = GetOption("delimiter");
  static const struct { const char* Name; char Character; } Delimiters[] = {
    { "tab", '\t' }, { "\\t", '\t' }, { "semicolon", ';' }, { "pipe", '|' },
    { "comma", ',' }
  };
  if (Option.size() == 1) Delimiter = Option[0];
  for (const auto& Known : Delimiters)
    if (StrCaseCmp(Option.c_str(), Known.Name) == 0) Delimiter = Known.Character;
  if (Delimiter == '\0' && !Option.empty())
    cout << "Warning: unknown option delimiter=" << Option.c_str() << ".\n";

  // The characters outside of quotes in the first row.
  std::string Row, Outside;
  auto ReadRow = [&]() {
    Row.clear();
    Outside.clear();
    bool Quoted = false;
    INT c;
    while ((c = File.Peek()) != EOF && Row.size() < MaxHeader &&
	   (Quoted || (c != '\n' && c != '\r'))) {
      if (c == '"') Quoted = !Quoted;
      else if (!Quoted) Outside += (char)c;
      Row += (char)File.Get();
    }
  };
  ReadRow();
  // Excel understands a first line such as "sep=;".
  if (Outside.size() == 5 && Outside.compare(0, 4, "sep=") == 0) {
    if (Delimiter == '\0') Delimiter = Outside[4];
    SkipLineEnds(&File);
    FirstRow = File.GetPosition();
    ReadRow();
  }
  if (Delimiter == '\0') {
    Delimiter = ',';
    long Most = 0;
    for (const char c : { '\t', ';', '|', ',' }) {
      const long Count = std::count(Outside.begin(), Outside.end(), c);
      if (Count > Most) {
	Most = Count;
	Delimiter = c;
      }
    }
  }

  Option = GetOption("header");
  if (StrCaseCmp(Option.c_str(), "no") == 0) return;
  if (!Option.empty() && StrCaseCmp(Option.c_str(), "yes") != 0)
    cout << "Warning: unknown option header=" << Option.c_str() << ".\n";
  std::vector<VALUE> Header;
  SplitRow(Row, &Header);
  for (const VALUE& Column : Header)
    Names.push_back(Column.Text.empty() ? "" : FieldName(Column.Text));
  SkipLineEnds(&File);
  FirstRow = File.GetPosition();
}


void
CSV::ParseRecords(const RECORD& FileRecord) {
  STRING FileName;
  FileRecord.GetFullFileName(&FileName);
  if (IsUtf16(FileName)) return;
  FILEREADER File(FileName);
  if (!File.IsOpen()) return;
  LayoutFile = "";		// it may have changed
  ReadLayout(FileName);
  File.SetPosition(FirstRow);

  bool LongValues = true;
  for (;;) {
    SkipLineEnds(&File);
    if (File.Peek() == EOF) return;
    const GPTYPE Start = File.GetPosition();
    if (SkipRow(&File, LongValues) && LongValues) {
      // A quote without an end. Do not take the rest of the file for one value.
      cout << "Warning: '" << FileName << "': a quote without an end in the row "
	   << "at byte " << Start << ". From there on, each line is a row.\n";
      LongValues = false;
      File.SetPosition(Start);
      SkipRow(&File, LongValues);
    }
    AddRecord(FileRecord, Start, File.GetPosition());
  }
}


void
CSV::FindValues(const STRING& FileName, const std::string& Text,
		std::vector<VALUE>* Values, std::string*) {
  ReadLayout(FileName);
  SplitRow(Text, Values);
  for (size_t x = 0; x < Values->size(); x++) {
    VALUE& Value = (*Values)[x];
    if (x < Names.size() && !Names[x].empty()) Value.Name = Names[x];
    else Value.Name = "COLUMN" + std::to_string(x + 1);
  }
}


std::string
CSV::Untitled(const std::vector<VALUE>& Values) const {
  std::string Result;
  for (const VALUE& Value : Values) {
    if (Value.Text.empty()) continue;
    if (!Result.empty()) Result += ", ";
    Result += Value.Text;
  }
  return Result;
}
