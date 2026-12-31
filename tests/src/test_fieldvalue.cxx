// Tests for src/fieldvalue.hxx / src/fieldvalue.cxx (class FIELDVALUE).

#include "catch_amalgamated.hpp"

#include <math.h>
#include <string>
#include <unistd.h>
#include <vector>

#include "defs.hxx"
#include "string.hxx"
#include "date.hxx"
#include "fieldvalue.hxx"

namespace {

/// Reads a query, and writes it as "relation from to", or "" if it is none.
std::string Query(const char* Text, const FIELDVALUE::KIND Kind) {
  INT Relation = ZRelEQ;
  DOUBLE From, To;
  if (!FIELDVALUE::ReadQuery(Text, Kind, &Relation, &From, &To)) return "";
  CHR Result[80];
  snprintf(Result, sizeof(Result), "%d %.10g %.10g", Relation, From, To);
  return Result;
}

/// Whether a time from First to Last fits a query.
bool Fits(const DOUBLE First, const DOUBLE Last, const char* Text) {
  INT Relation = ZRelEQ;
  DOUBLE From, To;
  REQUIRE(FIELDVALUE::ReadQuery(Text, FIELDVALUE::TIME, &Relation, &From, &To));
  const FIELDVALUE Value = { 0, { First, Last } };
  return Value.Fits(FIELDVALUE::TIME, Relation, From, To);
}

/// A file that is deleted at the end.
struct VALUEFILE {
  char Name[40];
  VALUEFILE() {
    strcpy(Name, "/tmp/isearch2_test_values_XXXXXX");
    const int File = mkstemp(Name);
    REQUIRE(File >= 0);
    close(File);
  }
  ~VALUEFILE() { unlink(Name); }
  void Add(const FIELDVALUE& Value, const char* Type) {
    FILE* Fp = fopen(Name, "ab");
    REQUIRE(Fp);
    CHECK(Value.Write(Fp, Type));
    fclose(Fp);
  }
};

} // namespace

TEST_CASE("FIELDVALUE reads numbers in a query", "[fieldvalue]") {
  const FIELDVALUE::KIND Number = FIELDVALUE::NUMBER;
  CHECK(Query("7.5", Number) == "3 7.5 7.5");
  CHECK(Query("<7", Number) == "1 7 7");
  CHECK(Query("<= -7", Number) == "2 -7 -7");
  CHECK(Query(">=1e3", Number) == "4 1000 1000");
  CHECK(Query(">7", Number) == "5 7 7");
  CHECK(Query("=7", Number) == "3 7 7");
  CHECK(Query("7..9.5", Number) == "3 7 9.5");
  CHECK(Query("..9", Number) == "3 -inf 9");
  CHECK(Query("7..", Number) == "3 7 inf");
  for (const char* Wrong : { "", "seven", "7a", "..", "<", "7..b", "nan", "inf" })
    CHECK(Query(Wrong, Number) == "");
}

TEST_CASE("FIELDVALUE reads dates in a query as days", "[fieldvalue]") {
  const FIELDVALUE::KIND Time = FIELDVALUE::TIME;
  CHECK(Query("1985", Time) == "3 19850101 19851231");
  // Every month has 31 days here. No date is on those that there are not.
  CHECK(Query("1985-02", Time) == "3 19850201 19850231");
  CHECK(Query("1985-02-03", Time) == "3 19850203 19850203");
  CHECK(Query("19850203", Time) == "3 19850203 19850203");
  CHECK(Query(">=1985-02-03T10:00:00Z", Time) == "4 19850203 19850203");
  CHECK(Query("1985..1990-06", Time) == "3 19850101 19900631");
  CHECK(Query("1985/1990", Time) == "3 19850101 19901231");
  CHECK(Query("1985 1990", Time) == "3 19850101 19901231");
  for (const char* Wrong : { "", "85", "1985-13", "1985-02-32", "19850", "soon",
			     "1985x", "1985..soon" })
    CHECK(Query(Wrong, Time) == "");
}

TEST_CASE("FIELDVALUE compares dates of different precision", "[fieldvalue]") {
  // The old search found every year before any month.
  CHECK_FALSE(Fits(1990, 1990, "<1985-06"));
  CHECK(Fits(1985, 1985, "1985-06"));
  CHECK(Fits(19850615, 19850615, "1985"));
  CHECK_FALSE(Fits(19850615, 19850615, ">1985"));
  CHECK(Fits(19850615, 19850615, ">1985-05"));
  CHECK_FALSE(Fits(19850615, 19850615, "<1985-06-15"));
  CHECK(Fits(19850615, 19850615, "<=1985-06-15"));
  // A time without an end.
  CHECK(Fits(1985, DATE_PRESENT, "2020"));
  CHECK_FALSE(Fits(1985, DATE_PRESENT, "<1985"));
  CHECK(Fits(1985, 1995, "1990..1991"));
  CHECK_FALSE(Fits(1985, 1995, "1996.."));
}

TEST_CASE("FIELDVALUE finds areas with a place in common", "[fieldvalue]") {
  // West, north, east and south; but Meets() has north, south, west and east.
  const FIELDVALUE Europe = { 0, { -10, 60, 30, 35 } };
  CHECK(Europe.Meets(50, 40, 0, 10));
  CHECK(Europe.Meets(90, -90, -180, 180));
  CHECK(Europe.Meets(35, 0, 0, 10));		// they touch
  CHECK_FALSE(Europe.Meets(34, 0, 0, 10));
  CHECK_FALSE(Europe.Meets(50, 40, 31, 40));
  CHECK(Europe.Meets(50, 40, 170, 0));		// from Asia across the Pacific
  CHECK_FALSE(Europe.Meets(50, 40, 170, -170));
  const FIELDVALUE Pacific = { 0, { 160, 20, -150, -20 } };
  CHECK(Pacific.Meets(0, 0, 180, 180));
  CHECK(Pacific.Meets(0, 0, -180, -170));
  CHECK_FALSE(Pacific.Meets(0, 0, -140, 150));
  const FIELDVALUE World = { 0, { -180, 90, 180, -90 } };
  CHECK(World.Meets(1, 1, 100, 100));
  // Some have 0 to 360.
  const FIELDVALUE Round = { 0, { 180, 10, 350, -10 } };
  CHECK(Round.Meets(0, 0, -100, -90));
  CHECK_FALSE(Round.Meets(0, 0, 20, 30));
  // A place without a size.
  const FIELDVALUE Point = { 0, { 164.40784, 5, 180, 5 } };
  CHECK(Point.Meets(5, 5, -180, -180));
}

TEST_CASE("FIELDVALUE writes and reads values", "[fieldvalue]") {
  VALUEFILE File;
  for (GPTYPE Gp = 10; Gp <= 50; Gp += 10)
    File.Add({ Gp, { (DOUBLE)Gp / 4 } }, "NUM");
  // The old code did not find anything in a file with one value, or after more
  // were added.
  std::vector<FIELDVALUE> Values;
  REQUIRE(FIELDVALUE::ReadAll(File.Name, "NUM", &Values));
  REQUIRE(Values.size() == 5);
  CHECK(Values[4].Gp == 50);
  CHECK(Values[4].Numbers[0] == 12.5);
  CHECK(Values[4].Numbers[1] == 12.5);
  REQUIRE(FIELDVALUE::ReadAll(File.Name, "NUM", &Values, 20, 40));
  REQUIRE(Values.size() == 3);
  CHECK(Values[0].Gp == 20);
  CHECK(FIELDVALUE::ReadAll(File.Name, "NUM", &Values, 41, 49));
  CHECK(Values.empty());
  CHECK(FIELDVALUE::ReadAll(File.Name, "NUM", &Values, 51, 99));
  CHECK(Values.empty());
}

TEST_CASE("FIELDVALUE tells a damaged file from one without values",
	  "[fieldvalue]") {
  VALUEFILE File;
  std::vector<FIELDVALUE> Values(1);
  File.Add({ 10, { 1 } }, "NUM");
  File.Add({ 20, { 2 } }, "NUM");
  // As of another type, or as the old code wrote it, it does not fit.
  CHECK_FALSE(FIELDVALUE::ReadAll(File.Name, "DATE", &Values));
  CHECK(Values.empty());
  REQUIRE(truncate(File.Name, 27) == 0);
  CHECK_FALSE(FIELDVALUE::ReadAll(File.Name, "NUM", &Values));
  CHECK(Values.empty());
  REQUIRE(truncate(File.Name, 0) == 0);
  CHECK(FIELDVALUE::ReadAll(File.Name, "NUM", &Values));
  CHECK(Values.empty());
  CHECK_FALSE(FIELDVALUE::ReadAll("/nonexistent/values", "NUM", &Values));
}

TEST_CASE("FIELDVALUE shows values as text", "[fieldvalue]") {
  const FIELDVALUE Day = { 0, { 19850203, 19850203 } };
  CHECK(Day.GetText("DATE") == "1985-02-03");
  const FIELDVALUE Since = { 0, { 198502, DATE_PRESENT } };
  CHECK(Since.GetText("DATE-RANGE") == "1985-02/present");
  const FIELDVALUE Until = { 0, { 0, 1990 } };
  CHECK(Until.GetText("DATE-RANGE") == "/1990");
  const FIELDVALUE Number = { 0, { -7.25 } };
  CHECK(Number.GetText("NUM") == "-7.25");
  // As in RECT{north south west east}.
  const FIELDVALUE Area = { 0, { -10, 60, 30, 35.5 } };
  CHECK(Area.GetText("GPOLY") == "60 35.5 -10 30");
  CHECK(FIELDVALUE::GetKind("text") == FIELDVALUE::WORDS);
  CHECK(FIELDVALUE::GetKind("date-range") == FIELDVALUE::TIME);
}

namespace {

/// Reads a number as people write it, and writes it, or "" if it is none.
std::string Number(const char* Text, const char Decimal = '.') {
  DOUBLE Value;
  if (!FIELDVALUE::ReadNumber(Text, Decimal, &Value)) return "";
  CHR Result[40];
  snprintf(Result, sizeof(Result), "%.10g", Value);
  return Result;
}

/// The same for a date.
std::string Day(const char* Text,
		const FIELDVALUE::DATEORDER Order = FIELDVALUE::UNKNOWN) {
  DOUBLE Value;
  if (!FIELDVALUE::ReadDate(Text, Order, &Value)) return "";
  CHR Result[40];
  snprintf(Result, sizeof(Result), "%.10g", Value);
  return Result;
}

} // namespace

TEST_CASE("FIELDVALUE reads numbers as people write them", "[fieldvalue]") {
  CHECK(Number("12") == "12");
  CHECK(Number(" -12.50 ") == "-12.5");
  CHECK(Number(".5") == "0.5");
  CHECK(Number("5.") == "5");
  CHECK(Number("1.5e-3") == "0.0015");
  CHECK(Number("00123") == "123");
  CHECK(Number("1,234,567.89") == "1234567.89");
  CHECK(Number("1'234'567") == "1234567");
  CHECK(Number("1\xE2\x80\x99" "234") == "1234");
  CHECK(Number("12 345") == "12345");
  CHECK(Number("12\xC2\xA0" "345") == "12345");
  CHECK(Number("12\xE2\x80\xAF" "345") == "12345");
  CHECK(Number("12\xA0" "345") == "12345");	// Windows-1252
  CHECK(Number("$1,200") == "1200");
  CHECK(Number("-$5") == "-5");
  CHECK(Number("$-5") == "-5");
  CHECK(Number("CHF 12.50") == "12.5");
  CHECK(Number("12 \xE2\x82\xAC") == "12");
  CHECK(Number("12 %") == "12");
  CHECK(Number("\xE2\x88\x92" "3") == "-3");
}

TEST_CASE("FIELDVALUE takes nothing else for a number", "[fieldvalue]") {
  for (const char* Text : { "", " ", "-", "$", "%", ".", "n/a", "12 km", "1,5",
	 "1,23,4", "1,2345", "1234,567", "0702 050", "555 1234", "1.2.3", "1e",
	 "0x10", "inf", "nan", "--5", "-$-5", "$5$", "1e999", "1,234'567", "5 6",
	 "1-08", "12\n5", "true", "2025-12-22" })
    CHECK((std::string(Text) + "=" + Number(Text)) == std::string(Text) + "=");
}

TEST_CASE("FIELDVALUE reads numbers with a comma", "[fieldvalue]") {
  CHECK(Number("1,5", ',') == "1.5");
  CHECK(Number("1.234,50", ',') == "1234.5");
  CHECK(Number("1 234,50 \xE2\x82\xAC", ',') == "1234.5");
  CHECK(Number("1.234", ',') == "1234");
  CHECK(Number("1.5", ',') == "");
  CHECK(Number("1,234,567", ',') == "");
}

TEST_CASE("FIELDVALUE reads dates as people write them", "[fieldvalue]") {
  CHECK(Day("2025") == "2025");
  CHECK(Day("2025.0") == "2025");
  CHECK(Day("202512") == "202512");
  CHECK(Day("2025-05:00") == "2025");
  CHECK(Day("20251222 7:15") == "20251222");
  CHECK(Day("20251222") == "20251222");
  CHECK(Day("2025-12") == "202512");
  CHECK(Day(" 2025-12-22 ") == "20251222");
  CHECK(Day("2025-12-22T07:00:12Z") == "20251222");
  CHECK(Day("2025/12/22 00:00:00+00") == "20251222");
  CHECK(Day("2025/1/5") == "20250105");
  CHECK(Day("22.12.2025") == "20251222");
  CHECK(Day("1.2.2025 10:15") == "20250201");
  CHECK(Day("Dec 22 2025 12") == "20251222");
  CHECK(Day("December 22nd, 2025") == "20251222");
  CHECK(Day("22 Dec 2025") == "20251222");
  CHECK(Day("22-Dec-2025") == "20251222");
  CHECK(Day("Mon, 22 Dec 2025 07:00:12 GMT") == "20251222");
  CHECK(Day("Mon Dec 22 2025") == "20251222");
  CHECK(Day("2025 Dec 22") == "20251222");
  CHECK(Day("2025 Dec") == "202512");
  CHECK(Day("December 2025") == "202512");
  CHECK(Day("mar. 1er f\xC3\xA9vrier 2025") == "20250201");
  CHECK(Day("22 d\xE9" "cembre 2025") == "20251222");	// Windows-1252
  CHECK(Day("3. M\xC3\xA4rz 2025") == "20250303");
  CHECK(Day("3 AO\xC3\x9BT 2025") == "20250803");
  CHECK(Day("8 agosto 2025") == "20250808");
}

TEST_CASE("FIELDVALUE does not guess which number is the day", "[fieldvalue]") {
  CHECK(Day("03/04/2025") == "");
  CHECK(Day("25/12/2025") == "");
  CHECK(Day("03/04/2025", FIELDVALUE::DAY_FIRST) == "20250403");
  CHECK(Day("03/04/2025", FIELDVALUE::MONTH_FIRST) == "20250304");
  CHECK(Day("3-4-2025", FIELDVALUE::MONTH_FIRST) == "20250304");
  CHECK(Day("25/12/2025", FIELDVALUE::MONTH_FIRST) == "");
  // This one is the same everywhere.
  CHECK(Day("03.04.2025", FIELDVALUE::MONTH_FIRST) == "20250403");
}

TEST_CASE("FIELDVALUE takes nothing else for a date", "[fieldvalue]") {
  for (const char* Text : { "", " ", "n/a", "0", "12", "999", "10000", "2025-13",
	 "2025-02-30", "2025-00-10", "2025/12/0", "31.4.2025", "00/00/2025",
	 "2025-1985", "1985/1990", "22 Dec", "Dec 22", "Dec", "Dec 25",
	 "31 Feb 2025", "in the year 2025", "1 Jan to 3 Feb 2025", "1766361600",
	 "99999999999/9/9", "12/22/25", "12:30", "1234 Main Street", "2025 12 22", "1700.5" })
    CHECK((std::string(Text) + "=" + Day(Text, FIELDVALUE::DAY_FIRST)) ==
	  std::string(Text) + "=");
}
