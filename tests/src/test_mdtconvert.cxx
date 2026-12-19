#include "catch_amalgamated.hpp"

#include "mdt.hxx"
#include "mdtsqlite.hxx"
#include "mdtconvert.hxx"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <unistd.h>

namespace {

std::string NewStem() {
	char tmpl[] = "/tmp/isearch2_test_mdtc_XXXXXX";
	int fd = mkstemp(tmpl);
	close(fd);
	remove(tmpl);
	return tmpl;
}

void Cleanup(const std::string& s) {
	const char* e[] = {".mdt", ".mdk", ".mdg", ".mdb", ".mdb-wal", ".mdb-shm"};
	for (const char* x : e) {
		remove((s + x).c_str());
		remove((s + x + ".pre-convert").c_str());
		remove((s + ".cnv" + x).c_str());
	}
}

MDTREC Rec(const char* Key, GPTYPE Gfs, GPTYPE Ls, GPTYPE Le, const char* File, bool Del = false) {
	MDTREC r;
	r.SetKey(STRING(Key));
	r.SetDocumentType(STRING("USPAT"));
	r.SetPathName(STRING("/data/"));
	r.SetFileName(STRING(File));
	r.SetGlobalFileStart(Gfs);
	r.SetGlobalFileEnd(Gfs + Le);
	r.SetLocalRecordStart(Ls);
	r.SetLocalRecordEnd(Le);
	r.SetDeleted(Del ? GDT_TRUE : GDT_FALSE);
	return r;
}

void Fill(MDT* m) {
	const GPTYPE big = sizeof(GPTYPE) == 8 ? (GPTYPE)6000000000ull : (GPTYPE)1000000;
	m->AddEntry(Rec("alpha", 0, 0, 99, "a.txt"));
	m->AddEntry(Rec("beta", 100, 0, 49, "b.txt", true));
	m->AddEntry(Rec("gamma", big, 10, 59, "c.txt"));
	m->IndexSortByIndex();
	m->FlushMDTIndexes();
}

}  // namespace

TEST_CASE("document table converts both ways and keeps every record", "[mdtconvert]") {
	const std::string stem = NewStem();
	Cleanup(stem);
	{
		std::unique_ptr<MDT> m(new MdtFlat(STRING(stem.c_str()), GDT_FALSE));
		Fill(m.get());
	}
	REQUIRE(MdtDetectKind(STRING(stem.c_str())) == MdtKindFlat);

	STRING msg;
	REQUIRE(MdtConvert(STRING(stem.c_str()), MdtKindSqlite, &msg));
	REQUIRE(MdtDetectKind(STRING(stem.c_str())) == MdtKindSqlite);
	// Old files are kept, not deleted.
	REQUIRE(access((stem + ".mdt.pre-convert").c_str(), F_OK) == 0);

	{
		std::unique_ptr<MDT> m(MDT::Open(STRING(stem.c_str()), GDT_FALSE));
		REQUIRE(m->GetTotalEntries() == 3);
		REQUIRE(m->LookupByKey(STRING("gamma")) == 3);
		MDTREC r;
		m->GetEntry(2, &r);
		REQUIRE(r.GetDeleted() == GDT_TRUE);
		m->GetEntry(3, &r);
		if (sizeof(GPTYPE) == 8) REQUIRE(r.GetGlobalFileStart() == (GPTYPE)6000000000ull);
	}

	// Already that kind: success, nothing changes.
	REQUIRE(MdtConvert(STRING(stem.c_str()), MdtKindSqlite, &msg));

	// And back.
	REQUIRE(MdtConvert(STRING(stem.c_str()), MdtKindFlat, &msg));
	REQUIRE(MdtDetectKind(STRING(stem.c_str())) == MdtKindFlat);
	{
		std::unique_ptr<MDT> m(MDT::Open(STRING(stem.c_str()), GDT_FALSE));
		REQUIRE(m->GetTotalEntries() == 3);
		REQUIRE(m->LookupByKey(STRING("alpha")) == 1);
		REQUIRE(m->LookupByGp(120) == 2);
	}
	Cleanup(stem);
}

TEST_CASE("converting a database with no document table fails cleanly", "[mdtconvert]") {
	const std::string stem = NewStem();
	STRING msg;
	REQUIRE_FALSE(MdtConvert(STRING(stem.c_str()), MdtKindSqlite, &msg));
}
