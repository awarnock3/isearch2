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
// The table begins in one of the first lines, as many as this.
static const size_t MaxPreamble = 20;


CSV::CSV(PIDBOBJ DbParent) : FIELDDOC(DbParent), Delimiter(','), FirstRow(0),
			     Preamble(0), Unnamed(false) {
}


void
CSV::SkipLineEnds(FILEREADER* File) {
  while (File->Peek() == '\n' || File->Peek() == '\r') File->Get();
}


/// Whether a value in quotes ends at the quote just before Next(), which gives
/// one character after the other. Some programs forget to double the quotes
/// in a value: "the "Hole" of government",2020. The quotes there are not at the
/// end of a value, and the next quote does not begin one.
template <class NEXT> static bool
EndsValue(NEXT Next, const CHR Delimiter) {
  INT c = Next();
  while (c == ' ' && Delimiter != ' ') c = Next();
  if (c == EOF || c == '\n' || c == '\r' || c == (UCHR)Delimiter) return true;
  INT Before = c;
  for (; c != '"'; c = Next()) {
    if (c == EOF || c == '\n' || c == '\r') return true;
    Before = c;
  }
  // As in: "one"x,"two". But not in: "the "Act," as amended",2020.
  return Before == (UCHR)Delimiter && Next() != ' ';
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
	const INT After = File->Peek();
	if (After != '"') {
	  Quoted = false;
	  if (After != (UCHR)Delimiter && After != '\n' && After != '\r') {
	    const GPTYPE Place = File->GetPosition();
	    Quoted = !EndsValue([&]() { return File->Get(); }, Delimiter);
	    File->SetPosition(Place);
	  }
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
	  if (x + 1 < Text.size() && Text[x+1] == '"') {
	    x++;		// two quotes stand for one
	  } else {
	    size_t Next = x + 1;
	    if (EndsValue([&]() { return Next < Text.size()
				      ? (INT)(UCHR)Text[Next++] : EOF; }, Delimiter))
	      break;
	  }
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
  Preamble = 0;
  Unnamed = false;

  FILEREADER File(FileName);
  if (!File.IsOpen()) return;
  std::string Option = GetOption("skip");
  const bool Skipped = !Option.empty();
  if (Skipped) {
    if (Option.find_first_not_of("0123456789") != std::string::npos ||
	Option.size() > 9)
      cout << "Warning: unknown option skip=" << Option.c_str() << ".\n";
    else
      for (long Lines = std::stol(Option); Lines > 0; Lines--) {
	INT c;
	while ((c = File.Get()) != EOF && c != '\n') ;
      }
  }
  SkipLineEnds(&File);
  FirstRow = File.GetPosition();

  Option = GetOption("delimiter");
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
  // Some files begin with a title or other lines that are no table: they have
  // one column, but most of the lines after them have the same delimiter.
  static const char Candidates[] = { '\t', ';', '|', ',' };
  auto Has = [&](const char c) { return Outside.find(c) != std::string::npos; };
  const bool OneColumn = std::none_of(std::begin(Candidates),
				      std::end(Candidates), Has);
  if (!Skipped && OneColumn && Outside.compare(0, 4, "sep=") != 0) {
    // For each line, where it begins, and which delimiters it has.
    std::vector<std::pair<GPTYPE, std::string> > Lines;
    GPTYPE Start = FirstRow;
    while (Lines.size() < MaxPreamble && (!Row.empty() || File.Peek() != EOF)) {
      std::string Found;
      for (const char c : Candidates) if (Has(c)) Found += c;
      Lines.emplace_back(Start, Found);
      SkipLineEnds(&File);
      Start = File.GetPosition();
      ReadRow();
    }
    char Best = Delimiter;
    size_t Most = 0;
    for (const char c : Candidates) {
      const size_t Count = std::count_if(Lines.begin(), Lines.end(),
	[&](const auto& Line) { return Line.second.find(c) != std::string::npos; });
      if (Count > Most && (Delimiter == '\0' || Delimiter == c)) {
	Most = Count;
	Best = c;
      }
    }
    if (Most * 2 > Lines.size()) {
      while (Lines[Preamble].second.find(Best) == std::string::npos) Preamble++;
      Delimiter = Best;
      FirstRow = Lines[Preamble].first;
    }
    File.SetPosition(FirstRow);
    ReadRow();
  }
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

  // The names, if the file does not have them.
  Option = GetOption("columns");
  const bool Named = !Option.empty();
  for (size_t Start = 0; Named && Start <= Option.size(); ) {
    const size_t End = std::min(Option.find_first_of(",;", Start), Option.size());
    const std::string Column = Option.substr(Start, End - Start);
    Names.push_back(Column.empty() ? "" : FieldName(Column));
    Start = End + 1;
  }

  Option = GetOption("header");
  if (StrCaseCmp(Option.c_str(), "no") == 0 || (Named && Option.empty())) return;
  if (!Option.empty() && StrCaseCmp(Option.c_str(), "yes") != 0)
    cout << "Warning: unknown option header=" << Option.c_str() << ".\n";
  std::vector<VALUE> Header;
  if (!Named) SplitRow(Row, &Header);
  // The name of a column is no address, so this is a row like the others.
  if (Option.empty())
    for (const VALUE& Column : Header)
      if (Column.Text.find("://") != std::string::npos) Unnamed = true;
  if (Unnamed) return;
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
  if (Preamble > 0)
    cout << "'" << FileName << "': the first " << Preamble
	 << (Preamble == 1 ? " line is" : " lines are")
	 << " no part of the table and not indexed.\n";
  if (Unnamed)
    cout << "'" << FileName << "': the first row has no names for the columns. "
	 << "They are COLUMN1, COLUMN2\nand so on. To name them: "
	 << "-o columns=NAME,NAME,...\n";

  bool LongValues = true;
  int ToCheck = (Names.size() == 1) ? 10 : 0;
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
    const GPTYPE End = File.GetPosition();
    AddRecord(FileRecord, Start, End);
    if (ToCheck > 0 && End - Start < MaxHeader) {
      ToCheck--;
      std::string Row;
      for (File.SetPosition(Start); File.GetPosition() < End; )
	Row += (char)File.Get();
      if (std::count(Row.begin(), Row.end(), Delimiter) > 1) {
	std::vector<VALUE> Values;
	SplitRow(Row, &Values);
	cout << "Warning: '" << FileName << "': the first line has the name of "
	     << "one column, but there is a row with " << Values.size()
	     << ".\nSee -o skip=, header= and columns= in the user's guide.\n";
	ToCheck = 0;
      }
    }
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
