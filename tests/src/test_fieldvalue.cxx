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
  std::vector<FIELDVALUE> Values = FIELDVALUE::ReadAll(File.Name, "NUM");
  REQUIRE(Values.size() == 5);
  CHECK(Values[4].Gp == 50);
  CHECK(Values[4].Numbers[0] == 12.5);
  CHECK(Values[4].Numbers[1] == 12.5);
  Values = FIELDVALUE::ReadAll(File.Name, "NUM", 20, 40);
  REQUIRE(Values.size() == 3);
  CHECK(Values[0].Gp == 20);
  CHECK(FIELDVALUE::ReadAll(File.Name, "NUM", 41, 49).empty());
  CHECK(FIELDVALUE::ReadAll(File.Name, "NUM", 51, 99).empty());
  // As of another type, or as the old code wrote it, it does not fit.
  CHECK(FIELDVALUE::ReadAll(File.Name, "DATE").empty());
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
