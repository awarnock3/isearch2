// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// $Id: soif.cxx,v 1.2 2000/09/06 21:33:31 cnidr Exp $
/*
File:        soif.cxx
Version:     1
$Revision: 1.2 $
Description: Harvest SOIF records (derived from bibtex.cxx by Erik Scott)
Author:      Peter Valkenburg
*/

#include <iostream>
#include <string>
#include <utility>
#include <vector>
#include <ctype.h>
#include "isearch.hxx"
#include "soif.hxx"


SOIF::SOIF(PIDBOBJ DbParent) : DOCTYPE(DbParent) {
}


namespace {

/// An attribute of an object, and where its value is in the text. End is the
/// place after the last byte.
struct ATTRIBUTE {
  std::string Name;
  size_t Start, End;
};


/// Reads Length bytes from Start on. If Length is 0, it reads all that follows.
/// False if that failed, with a message.
bool
ReadText(const STRING& FileName, const GPTYPE Start, const GPTYPE Length,
	 std::string* Text) {
  FILE* Fp = fopen(FileName, "rb");
  if (!Fp) {
    perror(FileName);
    return false;
  }
  GPTYPE Size = Length;
  bool Good = Fseek64(Fp, 0, SEEK_END) == 0;
  const GPTYPE End = Good ? (GPTYPE)Ftell64(Fp) : 0;
  if (Length == 0) Size = End > Start ? End - Start : 0;
  Good = Good && Size <= End && Start <= End - Size &&
    Fseek64(Fp, (FOFF)Start, SEEK_SET) == 0;
  if (Good) {
    Text->resize(Size);
    Good = fread(&(*Text)[0], 1, Size, Fp) == Size;
  }
  fclose(Fp);
  if (!Good) cout << "SOIF: cannot read '" << FileName << "'.\n";
  return Good;
}


/// Moves At to the next character that is no space or line break.
void
SkipSpace(const std::string& Text, size_t* At) {
  while (*At < Text.size() && isspace((UCHR)Text[*At])) (*At)++;
}


/// Reads the first line of an object, such as "@FILE { http://x.org/". Url gets
/// the address. False if there is no such line at At.
bool
ReadFirstLine(const std::string& Text, size_t* At, ATTRIBUTE* Url) {
  size_t x = *At;
  if (x >= Text.size() || Text[x] != '@') return false;
  for (x++; x < Text.size() && (isalnum((UCHR)Text[x]) || Text[x] == '-'); ) x++;
  if (x == *At + 1 || Text.compare(x, 3, " { ") != 0) return false;
  const size_t End = Text.find('\n', x);
  if (End == std::string::npos) return false;
  *Url = {"url", x + 3, End};
  *At = End + 1;
  return true;
}


/// Reads an attribute, such as "title{5}:\tbirch", with the line break after it.
/// The number is the length of the value, which can have line breaks. False if
/// there is none at At, or if it is damaged.
bool
ReadAttribute(const std::string& Text, size_t* At, ATTRIBUTE* Attribute) {
  const size_t Brace = Text.find_first_of("{:\n \t", *At);
  if (Brace == std::string::npos || Text[Brace] != '{' || Brace == *At ||
      Brace - *At > 127) return false;
  // BUGFIX #4 (docs/BUG_CATALOG.md#doctypesoifcxx): a length of 2^31 or more
  // became negative, and passed the check.
  size_t x = Brace + 1, Length = 0;
  for (; x < Text.size() && isdigit((UCHR)Text[x]) && Length <= Text.size(); x++)
    Length = Length * 10 + (Text[x] - '0');
  if (x == Brace + 1 || Text.compare(x, 3, "}:\t") != 0) return false;
  x += 3;
  if (Length >= Text.size() - x || Text[x + Length] != '\n') return false;
  *Attribute = {Text.substr(*At, Brace - *At), x, x + Length};
  *At = x + Length + 1;
  return true;
}

}


// BUGFIX #1 to #3 (docs/BUG_CATALOG.md#doctypesoifcxx) were memory that was never
// freed. There is none to free now.
//
// BUGFIX #5 (docs/BUG_CATALOG.md#doctypesoifcxx): a file with several objects, as
// Harvest writes them, was one document without any fields.
void
SOIF::ParseRecords(const RECORD& FileRecord) {
  STRING FileName;
  std::string Text;
  FileRecord.GetFullFileName(&FileName);
  if (!ReadText(FileName, 0, 0, &Text)) return;
  if (Text.empty()) {
    cout << "SOIF::ParseRecords(): Skipping ";
    cout << " zero-length record -" << FileName << "...\n";
    return;
  }

  std::vector<std::pair<size_t, size_t>> Objects;	// begin, and end after it
  size_t At = 0;
  SkipSpace(Text, &At);
  while (At < Text.size()) {
    const size_t Start = At;
    ATTRIBUTE Attribute;
    if (ReadFirstLine(Text, &At, &Attribute)) {
      while (ReadAttribute(Text, &At, &Attribute)) {}
      SkipSpace(Text, &At);
      if (At < Text.size() && Text[At] == '}') At++;
      Objects.emplace_back(Start, At);
      SkipSpace(Text, &At);
      if (At == Text.size() || Text[At] == '@') continue;
    }
    // Something else is here. Go on with the next line that begins an object.
    size_t Next = At;
    do {
      Next = Text.find("\n@", Next);
      if (Next == std::string::npos) At = Text.size();
      else At = ++Next;
    } while (Next != std::string::npos && !ReadFirstLine(Text, &Next, &Attribute));
    // It belongs to the object before it, so that its words are found.
    if (!Objects.empty()) Objects.back().second = At;
  }

  RECORD Record;
  STRING s;
  FileRecord.GetPathName(&s);
  Record.SetPathName(s);
  FileRecord.GetFileName(&s);
  Record.SetFileName(s);
  FileRecord.GetDocumentType(&s);
  Record.SetDocumentType(s);
  if (Objects.size() < 2) Objects.assign(1, {0, Text.size()});
  for (const auto& Object : Objects) {
    Record.SetRecordStart(Object.first);
    // Record ends are inclusive: the offset of the last byte, not the length.
    Record.SetRecordEnd(Object.second - 1);
    Db->DocTypeAddRecord(Record);
  }
}


// Fields of a damaged object up to the damage are kept.
void
SOIF::ParseFields(PRECORD NewRecord) {
  STRING FileName;
  std::string Text;
  NewRecord->GetFullFileName(&FileName);
  const GPTYPE Start = NewRecord->GetRecordStart(), End = NewRecord->GetRecordEnd();
  if (!ReadText(FileName, End ? Start : 0, End ? End - Start + 1 : 0, &Text)) return;

  DFT Fields;
  const auto Add = [&](const ATTRIBUTE& Attribute) {
    DFD Definition;
    Definition.SetFieldName(Attribute.Name.c_str());
    Db->DfdtAddEntry(Definition);
    if (Attribute.End == Attribute.Start) return;	// no text to index
    FC Place;
    Place.SetFieldStart(Attribute.Start);
    Place.SetFieldEnd(Attribute.End - 1);		// inclusive
    FCT Places;
    Places.AddEntry(Place);
    DF Field;
    Field.SetFct(Places);
    Field.SetFieldName(Attribute.Name.c_str());
    Fields.AddEntry(Field);
  };
  size_t At = 0;
  ATTRIBUTE Attribute;
  SkipSpace(Text, &At);
  if (ReadFirstLine(Text, &At, &Attribute)) Add(Attribute);
  while (ReadAttribute(Text, &At, &Attribute)) Add(Attribute);
  SkipSpace(Text, &At);
  const bool Whole = At < Text.size() && Text[At] == '}';
  if (Whole) SkipSpace(Text, &++At);
  if (!Whole || At < Text.size())
    cout << "SOIF: '" << FileName << "' is damaged near byte " << (Start + At)
	 << ". The fields after it are not found by their names.\n";
  NewRecord->SetDft(Fields);
}


void 
SOIF::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		     STRING* StringBufferPtr) {
  *StringBufferPtr = "";

  // rationale:  If an F present, dump the whole buffer.
  // Otherwise, if there are fields, then on any othjer present
  // return the "title" field value.

  if (ElementSet.Equals("F")) {
    ResultRecord.GetRecordData(StringBufferPtr);
    return;
  }
  if (!ElementSet.Equals("B")) {
    DOCTYPE::Present(ResultRecord, ElementSet, StringBufferPtr);
    return;
  }
  if (Db->DfdtGetTotalEntries() == 0) {
    return;
  }
  STRING FieldName;
  FieldName = "title";

  Db->GetFieldData(ResultRecord, FieldName, StringBufferPtr);
}


SOIF::~SOIF() {
}
