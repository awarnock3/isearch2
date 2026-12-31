/*@@@
File:		fieldvalue.cxx
Description:	Class FIELDVALUE - numbers, dates and areas of a field
@@@*/

#include <ctype.h>
#include <limits>
#include <map>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "common.hxx"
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


/// Text with the signs that people write around and in numbers as simple ones: a
/// blank for every kind of blank, ' for an apostrophe, and - for a minus sign.
static std::string
SimpleSigns(const std::string& Text) {
  static const struct { const char *Sign, *Simple; } Signs[] = {
    { "\xC2\xA0", " " }, { "\xE2\x80\x87", " " }, { "\xE2\x80\x89", " " },
    { "\xE2\x80\xAF", " " }, { "\xE2\x80\x99", "'" }, { "\xE2\x88\x92", "-" },
    { "\t", " " }, { "\r", " " }, { "\n", " " }
  };
  std::string Result = ToUtf8(Text);
  for (const auto& Entry : Signs) {
    const size_t Size = strlen(Entry.Sign), By = strlen(Entry.Simple);
    for (size_t At = 0; (At = Result.find(Entry.Sign, At)) != std::string::npos;
	 At += By)
      Result.replace(At, Size, Entry.Simple);
  }
  return Result;
}


/// How many digits there are from At on.
static size_t
CountDigits(const std::string& Text, const size_t At) {
  size_t End = At;
  while (End < Text.size() && isdigit((UCHR)Text[End])) End++;
  return End - At;
}


bool
FIELDVALUE::ReadNumber(const std::string& Text, const char Decimal,
		       DOUBLE* Number) {
  static const char* const Money[] = {
    "US$", "$", "\xE2\x82\xAC", "\xC2\xA3", "\xC2\xA5", "CHF", "EUR", "USD",
    "GBP", "Fr."
  };
  std::string Left = SimpleSigns(Text), Result;
  auto Trim = [&]() {
    Left.erase(0, Left.find_first_not_of(' '));
    Left.erase(Left.find_last_not_of(' ') + 1);
  };
  auto TakeSign = [&]() {
    if (Result.empty() && !Left.empty() && (Left[0] == '-' || Left[0] == '+')) {
      Result = Left[0];
      Left.erase(0, 1);
    }
  };
  // One currency, or a percent sign, before or after the number.
  Trim();
  TakeSign();
  bool Found = false;
  for (const std::string Sign : Money) {
    if (Found || Left.size() < Sign.size()) continue;
    if (Left.compare(0, Sign.size(), Sign) == 0) {
      Left.erase(0, Sign.size());
      Found = true;
    } else if (Left.compare(Left.size() - Sign.size(), Sign.size(), Sign) == 0) {
      Left.erase(Left.size() - Sign.size());
      Found = true;
    }
  }
  if (!Found && !Left.empty() && Left.back() == '%') Left.pop_back();
  Trim();
  TakeSign();

  // The digits before the decimal sign, perhaps in groups of three.
  size_t At = CountDigits(Left, 0);
  Result.append(Left, 0, At);
  const char Group = (At < Left.size()) ? Left[At] : '\0';
  if (At > 0 && (Group == ' ' || Group == '\'' ||
		 Group == (Decimal == ',' ? '.' : ','))) {
    if (At > 3 || Left[0] == '0') return false;
    while (At < Left.size() && Left[At] == Group) {
      if (CountDigits(Left, At + 1) != 3) return false;
      Result.append(Left, At + 1, 3);
      At += 4;
    }
  }
  size_t Digits = At;
  if (At < Left.size() && Left[At] == Decimal) {
    const size_t Count = CountDigits(Left, At + 1);
    Result += '.';
    Result.append(Left, At + 1, Count);
    Digits += Count;
    At += 1 + Count;
  }
  if (Digits == 0) return false;
  if (At < Left.size() && (Left[At] == 'e' || Left[At] == 'E')) {
    const size_t Sign = (At + 1 < Left.size() &&
			 strchr("+-", Left[At+1])) ? 1 : 0;
    const size_t Count = CountDigits(Left, At + 1 + Sign);
    if (Count == 0) return false;
    Result.append(Left, At, 1 + Sign + Count);
    At += 1 + Sign + Count;
  }
  if (At != Left.size()) return false;
  *Number = strtod(Result.c_str(), nullptr);
  return isfinite(*Number);
}


/// The number of the month with this name, or 0. The name has small letters and
/// no accents.
static INT
MonthNumber(const std::string& Name) {
  static const std::map<std::string, INT> Months = []() {
    // English, French, German and Italian, and the short names. The French and
    // Italian "mar" is a Tuesday too, but that comes before a day.
    static const char* const Names[12] = {
      "january janvier januar gennaio janner jan janv gen",
      "february fevrier februar febbraio feb fev fevr febr",
      "march mars marz marzo maerz mar mrz",
      "april avril aprile apr avr",
      "may mai maggio mag",
      "june juin juni giugno jun giu",
      "july juillet juli luglio jul juil lug",
      "august aout agosto aug ago",
      "september septembre settembre sep sept set sett",
      "october octobre oktober ottobre oct okt ott",
      "november novembre nov",
      "december decembre dezember dicembre dec dez dic"
    };
    std::map<std::string, INT> Result;
    for (INT Month = 1; Month <= 12; Month++) {
      const std::string All = std::string(Names[Month-1]) + ' ';
      for (size_t At = 0, End; (End = All.find(' ', At)) != std::string::npos;
	   At = End + 1)
	Result[All.substr(At, End - At)] = Month;
    }
    return Result;
  }();
  const auto Found = Months.find(Name);
  return Found == Months.end() ? 0 : Found->second;
}


/// Puts a date together. Month and Day are 0 if there is none. False if there is
/// no such day.
static bool
MakeDate(const INT Year, const INT Month, const INT Day, DOUBLE* Date) {
  static const INT Days[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  if (Year < 1000 || Year > 9999 || Month < 0 || Month > 12 || Day < 0 ||
      (Month == 0 && Day > 0) || (Month > 0 && Day > Days[Month-1]))
    return false;
  *Date = (Month == 0) ? Year : (Day == 0) ? Year * 100.0 + Month :
    Year * 10000.0 + Month * 100 + Day;
  return true;
}


bool
FIELDVALUE::ReadDate(const std::string& Text, const DATEORDER Order,
		     DOUBLE* Date) {
  std::string Simple = SimpleSigns(Text);
  Simple.erase(0, Simple.find_first_not_of(' '));
  Simple.erase(Simple.find_last_not_of(' ') + 1);

  // Three numbers with the same sign between them.
  const size_t First = CountDigits(Simple, 0);
  if (First > 0 && First < Simple.size() && strchr("/.-", Simple[First])) {
    const char Sign = Simple[First];
    const size_t Second = CountDigits(Simple, First + 1);
    const size_t Next = First + 1 + Second;
    const bool Three = Next < Simple.size() && Simple[Next] == Sign;
    const size_t Third = Three ? CountDigits(Simple, Next + 1) : 0;
    const size_t End = Three ? Next + 1 + Third : Next;
    // After it is the time, if anything.
    const bool Ends = End == Simple.size() || strchr(" T,Z+", Simple[End]);
    auto Value = [&](const size_t At, const size_t Count) {
      return (Count > 0 && Count <= 4) ? atoi(Simple.c_str() + At) : 0;
    };
    const INT a = Value(0, First), b = Value(First + 1, Second);
    const INT c = Value(Next + 1, Third);
    if (First == 4 && Sign != '.' && Ends && Second >= 1 && Second <= 2 &&
	(!Three || (Third >= 1 && Third <= 2)))
      return b > 0 && (!Three || c > 0) && MakeDate(a, b, c, Date);
    if (First <= 2 && Ends && Second >= 1 && Second <= 2 && Third == 4) {
      if (a < 1 || b < 1) return false;
      if (Sign == '.' || Order == DAY_FIRST) return MakeDate(c, b, a, Date);
      return Order == MONTH_FIRST && MakeDate(c, a, b, Date);
    }
  }
  // Only digits, and then the time, the zone or the ".0" of a number. "1234 Main
  // Street" is no year.
  const std::string Rest = Simple.substr(First);
  const size_t Hour = CountDigits(Rest, 1);
  const bool Time = Hour > 0 && (Rest[0] == 'T' || (Rest[0] == ' ' &&
    Hour <= 2 && 1 + Hour < Rest.size() && Rest[1+Hour] == ':'));
  const bool Zeros = !Rest.empty() && Rest[0] == '.' &&
    Rest.find_first_not_of('0', 1) == std::string::npos;
  if (First > 0 && (Rest.empty() || Time || Zeros || strchr("+-Z", Rest[0]))) {
    const SRCH_DATE Read(Simple.c_str());
    if (Read.GetPrecision() != BAD_DATE) {
      const INT Whole = (INT)Read.GetValue();
      switch (Read.GetPrecision()) {
      case YEAR_PREC: return MakeDate(Whole, 0, 0, Date);
      case MONTH_PREC: return MakeDate(Whole / 100, Whole % 100, 0, Date);
      default: return MakeDate(Whole / 10000, Whole / 100 % 100, Whole % 100,
			       Date);
      }
    }
  }

  // The name of a month. The words before it are at most a day of the week and a
  // number.
  std::string Folded;
  FoldLetters(Simple.data(), Simple.size(), FOLD_ACCENTS, &Folded);
  std::vector<std::string> Words;
  for (size_t At = 0; At < Folded.size() && Words.size() < 6; ) {
    const bool Digit = isdigit((UCHR)Folded[At]);
    size_t End = At;
    while (End < Folded.size() && (Digit ? isdigit((UCHR)Folded[End]) :
	     (isalpha((UCHR)Folded[End]) || (Folded[End] & 0x80)))) {
      Folded[End] = (char)tolower((UCHR)Folded[End]);
      End++;
    }
    if (End == At) {
      if (!strchr(" .,-/", Folded[At])) break;	// such as the : of a time
      At++;
      continue;
    }
    const std::string Word = Folded.substr(At, End - At);
    // As in 1st, 22nd, 1er and 1o.
    const bool Ending = !Digit && At > 0 && isdigit((UCHR)Folded[At-1]) &&
      (Word == "st" || Word == "nd" || Word == "rd" || Word == "th" ||
       Word == "er");
    if (!Ending) Words.push_back(Word);
    At = End;
  }
  auto Number = [&](const size_t At, const bool Year) {
    if (At >= Words.size() || !isdigit((UCHR)Words[At][0])) return 0;
    const size_t Size = Words[At].size();
    return (Year ? Size == 4 : Size <= 2) ? atoi(Words[At].c_str()) : 0;
  };
  for (size_t At = 0; At < Words.size() && At < 3; At++) {
    const INT Month = MonthNumber(Words[At]);
    if (Month == 0) continue;
    const size_t Before = (At > 0) ? At - 1 : Words.size();
    if (Number(Before, false) > 0 && Number(At + 1, true) > 0)
      return MakeDate(Number(At + 1, true), Month, Number(Before, false), Date);
    if (Number(At + 1, false) > 0 && Number(At + 2, true) > 0 &&
	(At == 0 || !isdigit((UCHR)Words[Before][0])))
      return MakeDate(Number(At + 2, true), Month, Number(At + 1, false), Date);
    if (At == 0 && Number(At + 1, true) > 0)
      return MakeDate(Number(At + 1, true), Month, 0, Date);
    if (At == 1 && Number(0, true) > 0 &&
	(Words.size() == 2 || Number(2, false) > 0))
      return MakeDate(Number(0, true), Month, Number(2, false), Date);
  }
  return false;
}


bool
FIELDVALUE::Write(FILE* Fp, const STRING& FieldType) const {
  const size_t Size = (size_t)GetSize(FieldType);
  return fwrite(&Gp, sizeof(Gp), 1, Fp) == 1 &&
    fwrite(Numbers, sizeof(DOUBLE), Size, Fp) == Size;
}


bool
FIELDVALUE::ReadAll(const STRING& FileName, const STRING& FieldType,
		    std::vector<FIELDVALUE>* Values, const GPTYPE First,
		    const GPTYPE Last) {
  Values->clear();
  PFILE Fp = fopen(FileName, "rb");
  if (!Fp) {
    perror(FileName);
    return false;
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
    if (First == 0) Values->reserve((size_t)(Total / Bytes));
    while (Read() && Value.Gp <= Last) Values->push_back(Value);
    Good = !ferror(Fp);
  }
  fclose(Fp);
  if (!Good) {
    fprintf(stderr, "Cannot read the values in %s. "
	    "Index the documents again.\n", (const char*)FileName);
    Values->clear();
  }
  return Good;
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
