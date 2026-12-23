// Tests for src/mergeunit.hxx / src/mergeunit.cxx (class MERGEUNIT).
// Linked against the real implementation via TEST_ENGINE_SRCS in the
// top-level Makefile, not reimplemented here.
//
// MERGEUNIT::Initialize() requires a real PIDBOBJ, FILEMAP, and backing
// file -- a disproportionate fixture for this file's turn (matching the
// judgment call already made for src/Iindex.cxx's AddFile(), see
// docs/BUG_CATALOG.md#srciindexcxx). The bugs fixed here are both
// exercised by plain construction/destruction instead, which needs no
// such fixture: BUGFIX #2's delete/delete[] mismatch fires on the
// constructor's own initial array allocations, and BUGFIX #3's
// uninitialized Parent/fp/Map/ID/Gp are precisely the members left
// untouched by *not* calling Initialize().

#include "catch_amalgamated.hpp"

#include "gdt.h"
#include "defs.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "strlist.hxx"
#include "soundex.hxx"
#include "nfield.hxx"
#include "nlist.hxx"
#include "intfield.hxx"
#include "intlist.hxx"
#include "attr.hxx"
#include "attrlist.hxx"
#include "dfd.hxx"
#include "dfdt.hxx"
#include "fc.hxx"
#include "fct.hxx"
#include "df.hxx"
#include "dft.hxx"
#include "record.hxx"
#include "mdtrec.hxx"
#include "mdt.hxx"
#include "result.hxx"
#include "idbobj.hxx"
#include "iresult.hxx"
#include "opobj.hxx"
#include "operand.hxx"
#include "rset.hxx"
#include "irset.hxx"
#include "opstack.hxx"
#include "squery.hxx"
#include "dtreg.hxx"
#include "rcache.hxx"
#include "index.hxx"
#include "fprec.hxx"
#include "fpt.hxx"
#include "registry.hxx"
#include "idb.hxx"
#include "filemap.hxx"
#include "mergeunit.hxx"

#include <type_traits>

TEST_CASE("MERGEUNIT is non-copyable", "[mergeunit]") {
	// BUGFIX #1 (docs/BUG_CATALOG.md#srcmergeunithxx): MERGEUNIT owns
	// four heap-allocated arrays with no correct copy semantics; rather
	// than implement deep-copy semantics nothing in the tree needs, the
	// copy constructor and operator= are both deleted.
	STATIC_REQUIRE_FALSE(std::is_copy_constructible<MERGEUNIT>::value);
	STATIC_REQUIRE_FALSE(std::is_copy_assignable<MERGEUNIT>::value);
}

TEST_CASE("MERGEUNIT can be destroyed without Initialize()", "[mergeunit]") {
	// BUGFIX #2 and #3: the arrays were freed with the wrong delete, and
	// the pointers were left without a value. integration_tests.sh covers
	// real merges.
	MERGEUNIT Unit;
	REQUIRE(Unit.Empty());
	MERGEUNIT* Units = new MERGEUNIT[2];
	delete [] Units;
}
