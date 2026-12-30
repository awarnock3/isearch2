/*@@@
File:		fieldvalue.cxx
Description:	Class FIELDVALUE - numbers, dates and areas of a field
@@@*/

#include <limits>
#include <math.h>
#include <stdlib.h>

#include "date.hxx"
#include "fieldvalue.hxx"

static const DOUBLE Infinite = std::numeric_limits<DOUBLE>::infinity();


FIELDVALUE::KIND
FIELDVALUE::GetKind(const STRING& FieldType) {
  if (FieldType.CaseEquals("NUM") || FieldType.CaseEquals("COMPUTED") ||
      FieldType.CaseEquals("RANGE"))
    return NUMBER;
  if (FieldType.CaseEquals("DATE") || FieldType.CaseEquals("DATE-RANGE"))
    return TIME;
  return FieldType.CaseEquals("GPOLY") ? AREA : WORDS;
}


INT
FIELDVALUE::GetSize(const STRING& FieldType) {
  if (FieldType.CaseEquals("RANGE")) return 2;
  switch (GetKind(FieldType)) {
  case NUMBER: return 1;
  case TIME: return 2;
  case AREA: return 4;
  default: return 0;
  }
}


bool
FIELDVALUE::Write(FILE* Fp, const STRING& FieldType) const {
  const size_t Size = (size_t)GetSize(FieldType);
  return fwrite(&Gp, sizeof(Gp), 1, Fp) == 1 &&
    fwrite(Numbers, sizeof(DOUBLE), Size, Fp) == Size;
}


std::vector<FIELDVALUE>
FIELDVALUE::ReadAll(const STRING& FileName, const STRING& FieldType,
		    const GPTYPE First, const GPTYPE Last) {
  std::vector<FIELDVALUE> Values;
  PFILE Fp = fopen(FileName, "rb");
  if (!Fp) {
    perror(FileName);
    return Values;
  }
  const size_t Size = (size_t)GetSize(FieldType);
  const FOFF Bytes = (FOFF)(sizeof(GPTYPE) + Size * sizeof(DOUBLE));
  FIELDVALUE Value = FIELDVALUE();
  auto Read = [&]() {
    if (fread(&Value.Gp, sizeof(Value.Gp), 1, Fp) != 1 ||
	fread(Value.Numbers, sizeof(DOUBLE), Size, Fp) != Size)
      return false;
    if (Size == 1) Value.Numbers[1] = Value.Numbers[0];
    return true;
  };
  Fseek64(Fp, 0, SEEK_END);
  const FOFF Total = Ftell64(Fp);
  bool Good = Size > 0 && Total % Bytes == 0;
  // They are in the order of the documents.
  FOFF Low = 0, High = (First > 0) ? Total / Bytes : 0;
  while (Good && Low < High) {
    const FOFF Middle = Low + (High - Low) / 2;
    Fseek64(Fp, Middle * Bytes, SEEK_SET);
    Good = Read();
    if (Value.Gp < First) Low = Middle + 1;
    else High = Middle;
  }
  if (Good) {
    Fseek64(Fp, Low * Bytes, SEEK_SET);
    if (First == 0) Values.reserve((size_t)(Total / Bytes));
    while (Read() && Value.Gp <= Last) Values.push_back(Value);
    Good = !ferror(Fp);
  }
  fclose(Fp);
  if (!Good) {
    fprintf(stderr, "Cannot read the values in %s. "
	    "Index the documents again.\n", (const char*)FileName);
    Values.clear();
  }
  return Values;
}


DOUBLE
FIELDVALUE::Day(const DOUBLE Date, const bool Last) {
  SRCH_DATE Result(Date);
  if (Last) Result.PromoteToDayEnd();
  else Result.PromoteToDayStart();
  return Result.GetValue();
}


/// Reads a number or a date in a query, as its first and last value.
static bool
ReadValue(const std::string& Text, const FIELDVALUE::KIND Kind, DOUBLE* From,
	  DOUBLE* To) {
  if (Kind == FIELDVALUE::TIME) {
    SRCH_DATE Date;
    if (Text == "now" || Text == "today" || Text == "present")
      Date.GetTodaysDate();
    else
      Date = SRCH_DATE(Text.c_str());
    if (Date.IsBogusDate()) return false;
    *From = FIELDVALUE::Day(Date.GetValue(), false);
    *To = FIELDVALUE::Day(Date.GetValue(), true);
    return true;
  }
  char* End;
  *From = *To = strtod(Text.c_str(), &End);
  return End != Text.c_str() && *End == '\0' && isfinite(*From);
}


bool
FIELDVALUE::ReadQuery(const std::string& Text, const KIND Kind, INT* Relation,
		      DOUBLE* From, DOUBLE* To) {
  auto Trimmed = [](const std::string& Value) {
    const size_t First = Value.find_first_not_of(" \t");
    return (First == std::string::npos) ? std::string() :
      Value.substr(First, Value.find_last_not_of(" \t") - First + 1);
  };
  std::string Value = Trimmed(Text);
  static const struct { const char* Sign; INT Relation; } Signs[] = {
    { "<=", ZRelLE }, { ">=", ZRelGE }, { "<", ZRelLT }, { ">", ZRelGT },
    { "=", ZRelEQ }
  };
  for (const auto& Entry : Signs) {
    const std::string Sign = Entry.Sign;
    if (Value.compare(0, Sign.size(), Sign) == 0) {
      *Relation = Entry.Relation;
      return ReadValue(Trimmed(Value.substr(Sign.size())), Kind, From, To);
    }
  }
  size_t Dots = Value.find("..");
  size_t Behind = Dots + 2;
  // For dates, "1985/1990" and "1985 1990" are the same.
  if (Dots == std::string::npos && Kind == TIME) {
    Dots = Value.find_first_of("/ ,");
    Behind = Dots + 1;
  }
  if (Dots == std::string::npos) return ReadValue(Value, Kind, From, To);
  const std::string First = Trimmed(Value.substr(0, Dots));
  const std::string Last = Trimmed(Value.substr(Behind));
  DOUBLE Unused;
  *From = -Infinite;
  *To = Infinite;
  return !(First.empty() && Last.empty()) &&
    (First.empty() || ReadValue(First, Kind, From, &Unused)) &&
    (Last.empty() || ReadValue(Last, Kind, &Unused, To));
}


bool
FIELDVALUE::Fits(const KIND Kind, const INT Relation, const DOUBLE From,
		 const DOUBLE To) const {
  const bool Time = (Kind == TIME);
  const DOUBLE Low = Time ? Day(Numbers[0], false) : Numbers[0];
  const DOUBLE High = Time ? Day(Numbers[1], true) : Numbers[1];
  switch (Relation) {
  case ZRelLT:
  case ZRelBefore: return Low < From;
  case ZRelBefore_Strict: return High < From;
  case ZRelLE:
  case ZRelBeforeDuring: return Low <= To;
  case ZRelBeforeDuring_Strict: return High <= To;
  case ZRelGE:
  case ZRelDuringAfter: return High >= From;
  case ZRelDuringAfter_Strict: return Low >= From;
  case ZRelGT:
  case ZRelAfter: return High > To;
  case ZRelAfter_Strict: return Low > To;
  case ZRelDuring_Strict:
  case ZRelEnclosedWithin: return Low >= From && High <= To;
  case ZRelEncloses: return Low <= From && High >= To;
  case ZRelNE:
  case ZRelOutside: return Low > To || High < From;
  default: return Low <= To && High >= From;
  }
}


bool
FIELDVALUE::Meets(const DOUBLE North, const DOUBLE South, const DOUBLE West,
		  const DOUBLE East) const {
  if (Numbers[3] > North || Numbers[1] < South) return false;
  // An area across the line where the date changes ends beyond 180. 170 and
  // -190 are the same place, and distances would not be exact.
  const DOUBLE ThisEast = Numbers[2] + (Numbers[2] < Numbers[0] ? 360 : 0);
  const DOUBLE OtherEast = East + (East < West ? 360 : 0);
  for (INT Turn = -1080; Turn <= 1080; Turn += 360)
    if (Numbers[0] <= OtherEast + Turn && West + Turn <= ThisEast) return true;
  return false;
}


std::string
FIELDVALUE::GetText(const STRING& FieldType) const {
  std::string Result;
  const bool Time = (GetKind(FieldType) == TIME);
  const INT Size = GetSize(FieldType);
  for (INT x = 0; x < Size; x++) {
    static const INT Order[4] = { 1, 3, 0, 2 };
    CHR Text[32];
    snprintf(Text, sizeof(Text), "%.12g", Numbers[Size == 4 ? Order[x] : x]);
    std::string Value = Text;
    if (Time && Numbers[x] == DATE_PRESENT) Value = "present";
    else if (Time && Value.size() == 8) Value.insert(6, "-").insert(4, "-");
    else if (Time && Value.size() == 6) Value.insert(4, "-");
    // The first day is not known.
    if (Time && Numbers[x] <= 0) Value = "";
    // A date has two values, which are the same.
    if (x > 0 && Time && Numbers[1] == Numbers[0]) break;
    if (x > 0) Result += Time ? "/" : " ";
    Result += Value;
  }
  return Result;
}
