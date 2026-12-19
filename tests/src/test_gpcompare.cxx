// Tests for GpOffsetCompare() in src/defs.hxx, the qsort comparator for GPTYPE
// offsets used by prefix and multi-term searches.

#include "catch_amalgamated.hpp"

#include "defs.hxx"

#include <cstdlib>

static int Cmp(GPTYPE a, GPTYPE b) { return GpOffsetCompare(&a, &b); }

TEST_CASE("GpOffsetCompare orders small offsets", "[gpcompare]") {
	REQUIRE(Cmp(1, 2) < 0);
	REQUIRE(Cmp(2, 1) > 0);
	REQUIRE(Cmp(7, 7) == 0);
}

TEST_CASE("GpOffsetCompare orders offsets more than 2^31 apart", "[gpcompare]") {
	// The old comparator returned a-b narrowed to int, which has the wrong
	// sign for this pair (0 - 3000000000 narrowed to int is positive).
	const GPTYPE big = (GPTYPE)3000000000ull;
	REQUIRE(Cmp(0, big) < 0);
	REQUIRE(Cmp(big, 0) > 0);
	REQUIRE(Cmp(big, big) == 0);
}

TEST_CASE("qsort with GpOffsetCompare sorts offsets that span 2^31", "[gpcompare]") {
	GPTYPE v[5] = {(GPTYPE)3000000000ull, 5, (GPTYPE)2200000000ull, 0, (GPTYPE)100};
	qsort(v, 5, sizeof(GPTYPE), GpOffsetCompare);
	for (int i = 1; i < 5; i++) REQUIRE(v[i - 1] <= v[i]);
}
