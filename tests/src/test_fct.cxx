// Tests for src/fct.hxx / src/fct.cxx (class FCT - Field Coordinate Table).
// Linked against the real implementation via TEST_ENGINE_OBJS in the
// top-level Makefile, not reimplemented here.

#include "catch_amalgamated.hpp"

#include "fct.hxx"

#include <cstdio>
#include <sstream>

static FC MakeFc(GPTYPE Start, GPTYPE End) {
	FC fc;
	fc.SetFieldStart(Start);
	fc.SetFieldEnd(End);
	return fc;
}

TEST_CASE("FCT starts empty", "[fct]") {
	FCT fct;
	REQUIRE(fct.GetTotalEntries() == 0);
}

TEST_CASE("FCT AddEntry grows the count and preserves insertion order", "[fct]") {
	FCT fct;
	fct.AddEntry(MakeFc(10u, 20u));
	fct.AddEntry(MakeFc(30u, 40u));
	REQUIRE(fct.GetTotalEntries() == 2);

	FC out;
	fct.GetEntry(1, &out);
	REQUIRE(out.GetFieldStart() == 10u);
	REQUIRE(out.GetFieldEnd() == 20u);

	fct.GetEntry(2, &out);
	REQUIRE(out.GetFieldStart() == 30u);
	REQUIRE(out.GetFieldEnd() == 40u);
}

TEST_CASE("FCT GetEntry leaves its output untouched for an out-of-range index", "[fct]") {
	FCT fct;
	fct.AddEntry(MakeFc(1u, 2u));

	FC out = MakeFc(111u, 222u);
	fct.GetEntry(99, &out);
	REQUIRE(out.GetFieldStart() == 111u);
	REQUIRE(out.GetFieldEnd() == 222u);
}

TEST_CASE("FCT SortByFc orders entries by FieldStart ascending", "[fct]") {
	FCT fct;
	fct.AddEntry(MakeFc(30u, 31u));
	fct.AddEntry(MakeFc(10u, 11u));
	fct.AddEntry(MakeFc(20u, 21u));

	fct.SortByFc();

	FC out;
	fct.GetEntry(1, &out);
	REQUIRE(out.GetFieldStart() == 10u);
	fct.GetEntry(2, &out);
	REQUIRE(out.GetFieldStart() == 20u);
	fct.GetEntry(3, &out);
	REQUIRE(out.GetFieldStart() == 30u);
}

TEST_CASE("FCT Write/Read round-trips every entry through a file", "[fct]") {
	FCT original;
	original.AddEntry(MakeFc(5u, 9u));
	original.AddEntry(MakeFc(100u, 200u));

	FILE* fp = tmpfile();
	REQUIRE(fp != nullptr);
	original.Write(fp);
	rewind(fp);

	FCT restored;
	restored.Read(fp);
	fclose(fp);

	REQUIRE(restored.GetTotalEntries() == 2);
	FC out;
	restored.GetEntry(1, &out);
	REQUIRE(out.GetFieldStart() == 5u);
	REQUIRE(out.GetFieldEnd() == 9u);
	restored.GetEntry(2, &out);
	REQUIRE(out.GetFieldStart() == 100u);
	REQUIRE(out.GetFieldEnd() == 200u);
}

TEST_CASE("FCT operator<< prints every entry via FC::operator<<", "[fct]") {
	FCT fct;
	fct.AddEntry(MakeFc(5u, 9u));
	fct.AddEntry(MakeFc(1u, 2u));
	std::ostringstream os;
	os << fct;
	REQUIRE(os.str() == "5 9\n1 2\n");
}

TEST_CASE("FCT SubtractOffset shifts every entry", "[fct]") {
	FCT fct;
	fct.AddEntry(MakeFc(100u, 150u));
	fct.AddEntry(MakeFc(200u, 250u));

	fct.SubtractOffset(50u);

	FC out;
	fct.GetEntry(1, &out);
	REQUIRE(out.GetFieldStart() == 50u);
	REQUIRE(out.GetFieldEnd() == 100u);
	fct.GetEntry(2, &out);
	REQUIRE(out.GetFieldStart() == 150u);
	REQUIRE(out.GetFieldEnd() == 200u);
}

TEST_CASE("FCT operator= deep-copies entries independently of the source", "[fct]") {
	FCT original;
	original.AddEntry(MakeFc(7u, 8u));
	original.AddEntry(MakeFc(9u, 10u));

	FCT copy;
	copy = original;
	REQUIRE(copy.GetTotalEntries() == 2);

	copy.SubtractOffset(1u);

	FC out;
	copy.GetEntry(1, &out);
	REQUIRE(out.GetFieldStart() == 6u);
	original.GetEntry(1, &out);
	REQUIRE(out.GetFieldStart() == 7u);
}

TEST_CASE("FCT operator= survives self-assignment", "[fct]") {
	// BUGFIX #1 regression: Clear() used to run before
	// OtherFct.GetTotalEntries() was read, so `fct = fct;` (this ==
	// &OtherFct) cleared itself and then copied nothing back, silently
	// losing every entry.
	FCT fct;
	fct.AddEntry(MakeFc(1u, 2u));
	fct.AddEntry(MakeFc(3u, 4u));

	fct = fct;

	REQUIRE(fct.GetTotalEntries() == 2);
	FC out;
	fct.GetEntry(1, &out);
	REQUIRE(out.GetFieldStart() == 1u);
	fct.GetEntry(2, &out);
	REQUIRE(out.GetFieldStart() == 3u);
}

TEST_CASE("FCT SortByFc orders entries whose FieldStart differs by more than INT_MAX", "[fct]") {
	// BUGFIX #2 regression: FctFcCompare used to subtract two GPTYPE
	// (unsigned) values and narrow the result to the int qsort expects,
	// which silently misorders once two field offsets in the same
	// table differ by more than ~2GB. 0u - 3000000000u narrowed to int
	// used to come out positive (the wrong sign for 0 < 3000000000).
	FCT fct;
	fct.AddEntry(MakeFc(3000000000u, 3000000001u));
	fct.AddEntry(MakeFc(0u, 1u));

	fct.SortByFc();

	FC out;
	fct.GetEntry(1, &out);
	REQUIRE(out.GetFieldStart() == 0u);
	fct.GetEntry(2, &out);
	REQUIRE(out.GetFieldStart() == 3000000000u);
}

TEST_CASE("FCT GetAll returns every entry in order", "[fct]") {
	FCT Table;
	std::vector<FC> All(3);		// is emptied first
	Table.GetAll(&All);
	REQUIRE(All.empty());
	for (int i = 0; i < 5; i++) {
		FC Entry;
		Entry.SetFieldStart(10 * i);
		Entry.SetFieldEnd(10 * i + 5);
		Table.AddEntry(Entry);
	}
	Table.GetAll(&All);
	REQUIRE(All.size() == 5);
	for (int i = 0; i < 5; i++) {
		REQUIRE(All[i].GetFieldStart() == (GPTYPE)(10 * i));
		REQUIRE(All[i].GetFieldEnd() == (GPTYPE)(10 * i + 5));
	}
}

TEST_CASE("FCT with very many entries is copied and deleted", "[fct]") {
	// Copying took a time that grew with the square of their number, and
	// deleting crashed: BUGFIX #3, and src/vlist.cxx BUGFIX #2.
	const int Total = 500000;
	FCT Table, Copy;
	for (int i = 0; i < Total; i++) Table.AddEntry(MakeFc(2 * i, 2 * i + 1));
	Copy = Table;
	std::vector<FC> All;
	Copy.GetAll(&All);
	REQUIRE(All.size() == (size_t)Total);
	REQUIRE(All.front().GetFieldStart() == 0);
	REQUIRE(All.back().GetFieldEnd() == (GPTYPE)(2 * Total - 1));
	REQUIRE(Table.GetTotalEntries() == Total);
}
