/*@@@
File:		fielddoc.cxx
Description:	Class FIELDDOC - what document types for data have in common
@@@*/

#include <algorithm>
#include <ctype.h>
#include <string.h>

#include "isearch.hxx"
#include "common.hxx"
#include "fielddoc.hxx"

// The file numbers of fields have three digits.
static const INT MaxFields = 999;
// More than this of a text without a title is not a title.
static const size_t MaxTitle = 100;


// ------------------------------------------------------------ FILEREADER

FILEREADER::FILEREADER(const STRING& FileName)
  : Fp(fopen(FileName, "rb")), Start(0), Next(0), Length(0), Buffer(65536) {
  if (!Fp) {
    cout << "Could not access '" << FileName << "'\n";
    return;
  }
  if (Get() != 0xEF || Get() != 0xBB || Get() != 0xBF)
    SetPosition(0);
}


FILEREADER::~FILEREADER() {
  if (Fp) fclose(Fp);
}


INT
FILEREADER::Peek() {
  if (Next == Length) {
    if (!Fp) return EOF;
    Start += Length;
    Next = 0;
    Length = fread(&Buffer[0], 1, Buffer.size(), Fp);
    if (Length == 0) return EOF;
  }
  return (UCHR)Buffer[Next];
}


INT
FILEREADER::Get() {
  const INT c = Peek();
  if (c != EOF) Next++;
  return c;
}


void
FILEREADER::SetPosition(const GPTYPE Position) {
  if (Position >= Start && Position <= Start + Length) {
    Next = (size_t)(Position - Start);
    return;
  }
  Fseek64(Fp, (FOFF)Position, SEEK_SET);
  Start = Position;
  Next = Length = 0;
}


// -------------------------------------------------------------- FIELDDOC

/// The text with its bytes as a std::string.
static std::string Bytes(const STRING& Value) {
  CHR* Copy = Value.NewCString();
  const std::string Result(Copy, (size_t)Value.GetLength());
  delete [] Copy;
  return Result;
}


FIELDDOC::FIELDDOC(PIDBOBJ DbParent) : DOCTYPE(DbParent), TooMany(GDT_FALSE) {
}


std::string
FIELDDOC::FieldName(const std::string& Text) {
  std::string Utf8;
  for (size_t x = 0; x < Text.size(); ) {
    const INT Size = Utf8Length(Text.data() + x, Text.size() - x);
    if (Size == 0) {
      // Not UTF-8, as in the files of older programs.
      Utf8.clear();
      for (const char c : Text) AppendUtf8(Windows1252((UCHR)c), &Utf8);
      break;
    }
    Utf8.append(Text, x, Size);
    x += Size;
  }

  std::string Result;
  for (size_t x = 0; x < Utf8.size(); ) {
    const UCHR c = (UCHR)Utf8[x];
    const INT Size = std::max((INT)1, Utf8Length(Utf8.data() + x, Utf8.size() - x));
    // Letters begin at U+00C0. U+2000 to U+2BFF are signs.
    const bool Sign = (c == 0xC2 || (c == 0xE2 && (UCHR)Utf8[x+1] < 0xB0));
    if (c < 128 && (isalnum(c) || c == '-' || c == '.')) {
      Result += (char)toupper(c);
    } else if (c >= 128 && !Sign) {
      Result.append(Utf8, x, Size);
    } else if (!Result.empty() && Result.back() != '_') {
      Result += '_';
    }
    x += Size;
  }
  while (!Result.empty() && Result.back() == '_') Result.pop_back();
  return Result.empty() ? "_" : Result;
}


void
FIELDDOC::AddRecord(const RECORD& FileRecord, const GPTYPE Start,
		    const GPTYPE End) {
  RECORD Record;
  STRING S;
  FileRecord.GetPathName(&S);
  Record.SetPathName(S);
  FileRecord.GetFileName(&S);
  Record.SetFileName(S);
  FileRecord.GetDocumentType(&S);
  Record.SetDocumentType(S);
  Record.SetRecordStart(Start);
  Record.SetRecordEnd(End - 1);
  Db->DocTypeAddRecord(Record);
}


std::string
FIELDDOC::GetOption(const CHR* Name) const {
  STRLIST Options;
  STRING  Value;
  Db->GetDocTypeOptions(&Options);
  Options.GetValue(Name, &Value);
  return Bytes(Value);
}


GDT_BOOLEAN
FIELDDOC::IsUtf16(const STRING& FileName) {
  PFILE Fp = fopen(FileName, "rb");
  if (!Fp) return GDT_FALSE;
  const INT First = fgetc(Fp), Second = fgetc(Fp);
  fclose(Fp);
  if (!(First == 0xFF && Second == 0xFE) && !(First == 0xFE && Second == 0xFF))
    return GDT_FALSE;
  cout << "Not indexed: '" << FileName
       << "' is in UTF-16. Convert it to UTF-8 first.\n";
  return GDT_TRUE;
}


bool
FIELDDOC::DefineField(const std::string& FieldName, const std::string& Type) {
  if (Known.count(FieldName) > 0) return true;
  const STRING Name = FieldName.c_str();
  DFD Dfd;
  if (Db->DfdtGetTotalEntries() >= MaxFields) {
    // It may be there from an earlier run.
    bool Found = false;
    for (INT x = 1; x <= Db->DfdtGetTotalEntries() && !Found; x++) {
      STRING Old;
      Db->DfdtGetEntry(x, &Dfd);
      Dfd.GetFieldName(&Old);
      Found = Old.Equals(Name);
    }
    if (!Found) {
      if (!TooMany)
	cout << "Warning: there are more than " << MaxFields
	     << " different fields. The text of the others, such as "
	     << Name << ", is only found without the name of the field.\n";
      TooMany = GDT_TRUE;
      return false;
    }
  } else {
    Dfd.SetFieldName(Name);
    if (!Type.empty()) {
      // If the field is there from an earlier run, it stays what it was.
      STRING Old;
      Db->FieldTypes.AddEntry((FieldName + "=" + Type).c_str());
      Db->FieldTypes.GetValue(Name, &Old);
      if (Old.GetLength() > 0) Dfd.SetFieldType(Old);
    }
    Db->DfdtAddEntry(Dfd);
  }
  Known.insert(FieldName);
  return true;
}


void
FIELDDOC::ParseFields(PRECORD NewRecord) {
  STRING FileName;
  NewRecord->GetFullFileName(&FileName);
  PFILE Fp = fopen(FileName, "rb");
  if (!Fp) return;
  const GPTYPE Start = NewRecord->GetRecordStart();
  GPTYPE End = NewRecord->GetRecordEnd();
  if (End == 0) {
    Fseek64(Fp, 0L, SEEK_END);
    End = (GPTYPE)Ftell64(Fp);
  } else {
    End++;
  }
  std::string Text((size_t)(End - Start), '\0');
  Fseek64(Fp, (FOFF)Start, SEEK_SET);
  Text.resize(fread(&Text[0], 1, Text.size(), Fp));
  fclose(Fp);

  std::vector<VALUE> Values;
  std::string Error;
  FindValues(FileName, Text, &Values, &Error);
  if (!Error.empty() && !ErrorFile.Equals(FileName)) {
    ErrorFile = FileName;
    cout << "Warning: '" << FileName << "': " << Error.c_str()
	 << " in the record at byte " << Start
	 << ". Its text is indexed, but not all of its fields.\n";
  }

  DFT Fields;
  for (const VALUE& Value : Values) {
    if (Value.Length == 0) continue;
    if (!DefineField(Value.Name)) continue;
    FC Place;
    Place.SetFieldStart((GPTYPE)Value.Start);
    Place.SetFieldEnd((GPTYPE)(Value.Start + Value.Length - 1));
    FCT Places;
    Places.AddEntry(Place);
    DF Field;
    Field.SetFct(Places);
    Field.SetFieldName(Value.Name.c_str());
    Fields.AddEntry(Field);
  }
  NewRecord->SetDft(Fields);
}


std::string
FIELDDOC::Untitled(const std::vector<VALUE>& Values) const {
  for (INT Words = 2; Words > 0; Words--) {
    for (const VALUE& Value : Values) {
      bool Letters = false;
      for (const char c : Value.Text)
	if ((c & 0x80) || isalpha((UCHR)c)) Letters = true;
      if (!Value.IsGroup && Letters &&
	  (Words == 1 || Value.Text.find(' ') != std::string::npos))
	return Value.Text;
    }
  }
  return "";
}


std::string
FIELDDOC::FindTitle(const std::vector<VALUE>& Values) const {
  std::string Result;
  static const char* const Names[] = { "TITLE", "NAME", "SUBJECT", "HEADLINE" };
  for (const std::string Name : Names)
    for (const VALUE& Value : Values)
      if (Result.empty() && !Value.IsGroup && Value.Name == Name)
	Result = Value.Text;
  // One such as BOOK.TITLE.
  for (const VALUE& Value : Values)
    if (Result.empty() && !Value.IsGroup && Value.Name.size() > 6 &&
	Value.Name.compare(Value.Name.size() - 6, 6, ".TITLE") == 0)
      Result = Value.Text;
  return Result.empty() ? Untitled(Values) : Result;
}


std::string
FIELDDOC::Shortened(std::string Text, const size_t Length) {
  for (char& c : Text)
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
  if (Text.size() > Length) {
    size_t Cut = Length;
    while (Cut > 0 && ((UCHR)Text[Cut] & 0xC0) == 0x80) Cut--;
    const size_t Space = Text.rfind(' ', Cut);
    if (Space != std::string::npos && Space > Length / 2) Cut = Space;
    Text.resize(Cut);
    Text += "...";
  }
  return Text;
}


std::string
FIELDDOC::GetFull(const RESULT&, const std::string& Text) const {
  return Text;
}


std::string
FIELDDOC::Shown(const std::string& Text, const bool Html) {
  if (!Html) return Text;
  std::string Result;
  for (const char c : Text) {
    if (c == '<') Result += "&lt;";
    else if (c == '>') Result += "&gt;";
    else if (c == '&') Result += "&amp;";
    else Result += c;
  }
  return Result;
}


void
FIELDDOC::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		  PSTRING StringBuffer) {
  Present(ResultRecord, ElementSet, SutrsRecordSyntax, StringBuffer);
}


void
FIELDDOC::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		  const STRING& RecordSyntax, PSTRING StringBuffer) {
  const bool Html = RecordSyntax.Equals(HtmlRecordSyntax);
  STRING Record, FileName;
  ResultRecord.GetRecordData(&Record);
  const std::string Text = Bytes(Record);
  std::string Result;
  if (ElementSet.Equals("F")) {
    Result = Shown(GetFull(ResultRecord, Text), Html);
  } else {
    std::vector<VALUE> Values;
    std::string Error;
    ResultRecord.GetFullFileName(&FileName);
    FindValues(FileName, Text, &Values, &Error);
    if (ElementSet.Equals("B")) {
      Result = Shown(Shortened(FindTitle(Values), MaxTitle), Html);
    } else if (ElementSet.Equals("S")) {
      for (const VALUE& Value : Values) {
	if (Value.IsGroup || Value.Text.empty()) continue;
	if (Html) Result += "<b>" + Value.Name + "</b>: ";
	else Result += Value.Name + ": ";
	Result += Shown(Value.Text, Html) + (Html ? "<br>\n" : "\n");
      }
    } else {
      STRING Name = ElementSet;
      Name.UpperCase();
      for (const VALUE& Value : Values) {
	if (!Name.Equals(Value.Name.c_str()) || Value.Text.empty()) continue;
	// The same mark between several values as IDB::GetFieldData().
	if (!Result.empty()) Result += "|";
	Result += Shown(Value.Text, Html);
      }
    }
  }
  *StringBuffer = STRING(Result.data(), (STRINGINDEX)Result.size());
}
