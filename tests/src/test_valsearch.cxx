// Tests for src/valsearch.cxx. The searches in real files are in
// integration_tests.sh.

#include "catch_amalgamated.hpp"

#include "gdt.h"
#include "defs.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "strlist.hxx"
#include "soundex.hxx"
#include "nfield.hxx"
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
#include "index.hxx"

namespace {

class TESTIDBOBJ : public IDBOBJ {
public:
	void DfdtAddEntry(const DFD&) override {}
	INT IsStopWord(CHR*, INT) const override { return 0; }
	GPTYPE ParseWords(const STRING&, CHR*, INT, INT, GPTYPE*, INT) override { return 0; }
};

}  // namespace

TEST_CASE("INDEX finds nothing in fields without numbers, dates or areas",
	  "[valsearch]") {
	TESTIDBOBJ db;
	INDEX index(&db, STRING("/tmp/isearch2_test_valsearch_nonexistent"));
	auto Total = [](PIRSET Set) {
		REQUIRE(Set != nullptr);
		const INT Result = Set->GetTotalEntries();
		delete Set;
		return Result;
	};
	CHECK(Total(index.NumericSearch(42, 42, "ANYFIELD", ZRelEQ)) == 0);
	CHECK(Total(index.ValueSearch("42", "ANYFIELD", ZRelEQ)) == 0);
	CHECK(Total(index.BoundingRectangle(10, -10, 170, -170)) == 0);
	CHECK(Total(index.AreaSearch("RECT{10 -10 170 -170}", "")) == 0);
	CHECK(Total(index.AreaSearch("RECT{-10 10 0 0}", "")) == 0);
	CHECK(Total(index.AreaSearch("RECT{1 2 3}", "")) == 0);
	CHECK(Total(index.AreaSearch("", "ANYFIELD")) == 0);
}
