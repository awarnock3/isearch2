// The same behaviour checks run against both document-table
// implementations (MdtFlat and MdtSqlite), so the two stay interchangeable.

#include "catch_amalgamated.hpp"

#include "mdt.hxx"
#include "mdtsqlite.hxx"
#include "../../vendor/sqlite/sqlite3.h"

#include <cstdio>
#include <memory>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

namespace {

enum Kind { Flat, Sqlite };

STRING NewStem() {
	char tmpl[] = "/tmp/isearch2_test_mdtb_XXXXXX";
	int fd = mkstemp(tmpl);
	close(fd);
	remove(tmpl);
	return STRING(tmpl);
}

MDT* OpenKind(Kind k, const STRING& Stem) {
	if (k == Sqlite) return new MdtSqlite(Stem);
	return new MdtFlat(Stem, GDT_FALSE);
}

void RemoveFiles(const STRING& Stem) {
	const char* exts[] = {".mdt", ".mdg", ".mdk", ".mdb", ".mdb-wal", ".mdb-shm", ".mdb-journal"};
	for (const char* e : exts) {
		STRING Fn;
		Fn = Stem;
		Fn.Cat(e);
		remove(Fn);
	}
}

MDTREC Rec(const char* Key, GPTYPE Gfs, GPTYPE Ls, GPTYPE Le, const char* Path = "/data/",
           const char* File = "a.txt") {
	MDTREC r;
	r.SetKey(STRING(Key));
	r.SetDocumentType(STRING("USPAT"));
	r.SetPathName(STRING(Path));
	r.SetFileName(STRING(File));
	r.SetGlobalFileStart(Gfs);
	r.SetGlobalFileEnd(Gfs + Le);
	r.SetLocalRecordStart(Ls);
	r.SetLocalRecordEnd(Le);
	return r;
}

}  // namespace

TEST_CASE("document table behaves the same in both implementations", "[mdtb]") {
	const Kind kind = GENERATE(Flat, Sqlite);
	CAPTURE(kind == Sqlite ? "sqlite" : "flat");
	STRING Stem = NewStem();
	{
		std::unique_ptr<MDT> m(OpenKind(kind, Stem));
		REQUIRE(m->GetTotalEntries() == 0);
		REQUIRE(m->LookupByKey(STRING("x")) == 0);
		REQUIRE(m->LookupByGp(5) == 0);
		REQUIRE(m->GetNextGlobal() == 0);

		// Offsets beyond 4 GiB must survive on 64-bit builds.
		const GPTYPE base = sizeof(GPTYPE) == 8 ? (GPTYPE)6000000000ull : (GPTYPE)1000000;
		m->AddEntry(Rec("alpha", 0, 0, 99));
		m->AddEntry(Rec("beta", 100, 0, 49, "/data/", "b.txt"));
		m->AddEntry(Rec("gamma", base, 10, 59, "/other/", "c.txt"));
		REQUIRE(m->GetTotalEntries() == 3);

		REQUIRE(m->LookupByKey(STRING("beta")) == 2);
		REQUIRE(m->LookupByKey(STRING("nope")) == 0);
		REQUIRE(m->LookupByGp(0) == 1);
		REQUIRE(m->LookupByGp(99) == 1);
		REQUIRE(m->LookupByGp(120) == 2);
		REQUIRE(m->LookupByGp(base + 10) == 3);
		REQUIRE(m->LookupByGp(base + 59) == 3);
		REQUIRE(m->LookupByGp(base + 60) == 0);
		REQUIRE(m->LookupByGp(base - 1) == 0);

		MDTREC out;
		m->GetEntry(3, &out);
		STRING s;
		out.GetKey(&s);        REQUIRE(s == "gamma");
		out.GetDocumentType(&s); REQUIRE(s == "USPAT");
		out.GetPathName(&s);   REQUIRE(s == "/other/");
		out.GetFileName(&s);   REQUIRE(s == "c.txt");
		REQUIRE(out.GetGlobalFileStart() == base);
		REQUIRE(out.GetLocalRecordStart() == 10);
		REQUIRE(out.GetLocalRecordEnd() == 59);
		REQUIRE(out.GetDeleted() == GDT_FALSE);

		REQUIRE(m->GetMdtRecord(STRING("beta"), &out) == 2);
		out.GetFileName(&s);   REQUIRE(s == "b.txt");
		REQUIRE(m->GetMdtRecord(base + 20, &out) == 3);
		REQUIRE(m->GetNextGlobal() == base + 60);

		MDTREC changed = Rec("beta2", 100, 0, 49, "/data/", "b.txt");
		changed.SetDeleted(GDT_TRUE);
		m->SetEntry(2, changed);
		REQUIRE(m->LookupByKey(STRING("beta2")) == 2);
		REQUIRE(m->LookupByKey(STRING("beta")) == 0);
		m->GetEntry(2, &out);
		REQUIRE(out.GetDeleted() == GDT_TRUE);
		m->FlushMDTIndexes();
	}
	{
		// Reopen through the factory: it must find the same kind of table
		// and see everything that was written.
		std::unique_ptr<MDT> m(MDT::Open(Stem, GDT_FALSE));
		REQUIRE(m->GetTotalEntries() == 3);
		REQUIRE(m->LookupByKey(STRING("gamma")) == 3);
		REQUIRE(m->LookupByKey(STRING("beta2")) == 2);
		REQUIRE(m->RemoveDeleted() == 1);
		REQUIRE(m->GetTotalEntries() == 2);
		REQUIRE(m->LookupByKey(STRING("gamma")) == 2);
		REQUIRE(m->LookupByKey(STRING("beta2")) == 0);
		MDTREC out;
		STRING s;
		m->GetEntry(2, &out);
		out.GetKey(&s); REQUIRE(s == "gamma");
		m->FlushMDTIndexes();
	}
	RemoveFiles(Stem);
}

TEST_CASE("MDT::Open creates SQLite tables by default and flat ones on request", "[mdtb]") {
	STRING Stem = NewStem();
	unsetenv("ISEARCH_MDT");
	{
		// A new database gets the SQLite table.
		std::unique_ptr<MDT> m(MDT::Open(Stem, GDT_FALSE));
		REQUIRE(dynamic_cast<MdtSqlite*>(m.get()) != nullptr);
		m->AddEntry(Rec("k", 0, 0, 9));
	}
	{
		// An existing .mdb is reopened as SQLite whatever the environment says.
		setenv("ISEARCH_MDT", "flat", 1);
		std::unique_ptr<MDT> m(MDT::Open(Stem, GDT_FALSE));
		REQUIRE(dynamic_cast<MdtSqlite*>(m.get()) != nullptr);
		REQUIRE(m->GetTotalEntries() == 1);
	}
	RemoveFiles(Stem);
	{
		// ISEARCH_MDT=flat keeps the original table for a new database, and
		// an existing flat table is reopened as flat without the variable.
		std::unique_ptr<MDT> m(MDT::Open(Stem, GDT_FALSE));
		REQUIRE(dynamic_cast<MdtFlat*>(m.get()) != nullptr);
		m->AddEntry(Rec("k", 0, 0, 9));
	}
	unsetenv("ISEARCH_MDT");
	{
		std::unique_ptr<MDT> m(MDT::Open(Stem, GDT_FALSE));
		REQUIRE(dynamic_cast<MdtFlat*>(m.get()) != nullptr);
		REQUIRE(m->GetTotalEntries() == 1);
	}
	RemoveFiles(Stem);
}

TEST_CASE("opening a table that does not exist leaves no file behind", "[mdtb]") {
	STRING Stem = NewStem();
	{
		std::unique_ptr<MDT> m(new MdtSqlite(Stem));
		REQUIRE(m->GetTotalEntries() == 0);
	}
	STRING Fn;
	Fn = Stem;
	Fn.Cat(".mdb");
	REQUIRE(access(Fn, F_OK) != 0);
}

// BUGFIX #4 (docs/BUG_CATALOG.md#srcidbhxx)
TEST_CASE("reading a SQLite table writes nothing", "[mdtb]") {
	const bool wal = GENERATE(false, true);
	CAPTURE(wal);
	STRING Stem = NewStem();
	{
		std::unique_ptr<MDT> m(new MdtSqlite(Stem));
		m->AddEntry(Rec("alpha", 0, 0, 99));
		m->AddEntry(Rec("beta", 100, 0, 99));
	}
	STRING Fn;
	Fn = Stem;
	Fn.Cat(".mdb");
	if (wal) {	// as tables were made before the fix
		sqlite3* db = nullptr;
		REQUIRE(sqlite3_open(Fn, &db) == SQLITE_OK);
		REQUIRE(sqlite3_exec(db, "PRAGMA journal_mode=WAL", 0, 0, 0) == SQLITE_OK);
		sqlite3_close(db);
	}
	REQUIRE(chmod(Fn, 0444) == 0);
	{
		std::unique_ptr<MDT> m(new MdtSqlite(Stem));
		REQUIRE(m->GetTotalEntries() == 2);
		REQUIRE(m->LookupByKey("beta") == 2);
		REQUIRE(m->LookupByGp(150) == 2);
		for (const char* e : {"-wal", "-shm", "-journal"}) {
			STRING Side;
			Side = Fn;
			Side.Cat(e);
			CAPTURE(e);
			REQUIRE(access(Side, F_OK) != 0);
		}
	}
	REQUIRE(chmod(Fn, 0644) == 0);
	{	// the first change opens it for writing
		std::unique_ptr<MDT> m(new MdtSqlite(Stem));
		m->AddEntry(Rec("gamma", 200, 0, 99));
		REQUIRE(m->GetTotalEntries() == 3);
		REQUIRE(m->LookupByKey("alpha") == 1);
		REQUIRE(m->LookupByKey("gamma") == 3);
	}
	std::unique_ptr<MDT> m(new MdtSqlite(Stem));
	REQUIRE(m->GetTotalEntries() == 3);
	RemoveFiles(Stem);
}

TEST_CASE("a SQLite table file with nothing in it is an empty table", "[mdtb]") {
	STRING Stem = NewStem();
	STRING Fn;
	Fn = Stem;
	Fn.Cat(".mdb");
	FILE* f = fopen(Fn, "w");
	REQUIRE(f != nullptr);
	fclose(f);
	{
		std::unique_ptr<MDT> m(new MdtSqlite(Stem));
		REQUIRE(m->GetTotalEntries() == 0);
		REQUIRE(m->LookupByKey("alpha") == 0);
		REQUIRE(m->LookupByGp(50) == 0);
	}
	struct stat st;
	REQUIRE(stat(Fn, &st) == 0);
	REQUIRE(st.st_size == 0);	// reading left it alone
	{
		std::unique_ptr<MDT> m(new MdtSqlite(Stem));
		m->AddEntry(Rec("alpha", 0, 0, 99));
	}
	{
		std::unique_ptr<MDT> m(new MdtSqlite(Stem));
		REQUIRE(m->GetTotalEntries() == 1);
		REQUIRE(m->LookupByKey("alpha") == 1);
	}
	RemoveFiles(Stem);
}

TEST_CASE("two readers and a writer can share a SQLite table", "[mdtb]") {
	STRING Stem = NewStem();
	{
		std::unique_ptr<MDT> m(new MdtSqlite(Stem));
		m->AddEntry(Rec("alpha", 0, 0, 99));
	}
	std::unique_ptr<MDT> a(new MdtSqlite(Stem));
	std::unique_ptr<MDT> b(new MdtSqlite(Stem));
	REQUIRE(a->LookupByKey("alpha") == 1);
	{
		std::unique_ptr<MDT> w(new MdtSqlite(Stem));
		w->AddEntry(Rec("beta", 100, 0, 99));
		REQUIRE(b->LookupByKey("alpha") == 1);	// the change is not saved yet
		REQUIRE(b->LookupByKey("beta") == 0);
	}
	REQUIRE(b->LookupByKey("beta") == 2);
	RemoveFiles(Stem);
}

TEST_CASE("GetSpan tells which documents are in the same file", "[mdtb]") {
	STRING Stem = NewStem();
	{
		MdtSqlite m(Stem);
		m.AddEntry(Rec("a1", 0, 0, 9));
		m.AddEntry(Rec("a2", 0, 10, 19));
		// As after Iutil -c: another file with the same global start.
		m.AddEntry(Rec("b1", 0, 20, 29, "/data/", "b.txt"));
		m.AddEntry(Rec("c1", 0, 30, 39, "/other/", "b.txt"));
		m.AddEntry(Rec("a3", 0, 40, 49));
		MDTSPAN Span;
		REQUIRE(m.GetSpan(5, &Span) == 1);
		REQUIRE(Span.File == 0);	// a single lookup does not tell
		m.ExpectLookups(1000000);
		SIZE_T File[5];
		for (int i = 0; i < 5; i++) {
			REQUIRE(m.GetSpan((GPTYPE)(i * 10 + 5), &Span) == (SIZE_T)(i + 1));
			REQUIRE(Span.LocalRecordStart == (GPTYPE)(i * 10));
			REQUIRE(Span.LocalRecordEnd == (GPTYPE)(i * 10 + 9));
			REQUIRE(Span.File != 0);
			File[i] = Span.File;
		}
		REQUIRE(File[0] == File[1]);
		REQUIRE(File[1] != File[2]);
		REQUIRE(File[2] != File[3]);
		REQUIRE(File[3] != File[4]);
		REQUIRE(File[4] != File[0]);	// a.txt again, but others in between
		REQUIRE(m.GetSpan(50, &Span) == 0);
		REQUIRE(Span.File == 0);
	}
	RemoveFiles(Stem);
}

TEST_CASE("MDT::Exists and MDT::DeleteFiles handle both kinds of table", "[mdtb]") {
	const Kind kind = GENERATE(Flat, Sqlite);
	CAPTURE(kind == Sqlite ? "sqlite" : "flat");
	STRING Stem = NewStem();
	REQUIRE(MDT::Exists(Stem) == GDT_FALSE);
	{
		std::unique_ptr<MDT> m(OpenKind(kind, Stem));
		m->AddEntry(Rec("alpha", 0, 0, 99));
	}
	REQUIRE(MDT::Exists(Stem) == GDT_TRUE);

	MDT::DeleteFiles(Stem);
	REQUIRE(MDT::Exists(Stem) == GDT_FALSE);
	{
		std::unique_ptr<MDT> m(OpenKind(kind, Stem));
		REQUIRE(m->GetTotalEntries() == 0);
	}
	RemoveFiles(Stem);
}

TEST_CASE("MDT::DeleteFiles leaves nothing behind", "[mdtb]") {
	STRING Stem = NewStem();
	const char* exts[] = {".mdt", ".mdg", ".mdk", ".mdb", ".mdb-wal", ".mdb-shm", ".mdb-journal"};
	for (const char* e : exts) {
		STRING Fn;
		Fn = Stem;
		Fn.Cat(e);
		FILE* f = fopen(Fn, "w");
		REQUIRE(f != nullptr);
		fclose(f);
	}
	MDT::DeleteFiles(Stem);
	for (const char* e : exts) {
		CAPTURE(e);
		STRING Fn;
		Fn = Stem;
		Fn.Cat(e);
		REQUIRE(access(Fn, F_OK) != 0);
	}
}

TEST_CASE("A SQLite table knows the files of its documents", "[mdtb]") {
	const STRING Stem = NewStem();
	const std::string Book = (const char*)UnpackedPath(Stem, "/books/");
	{
		std::unique_ptr<MDT> m(OpenKind(Sqlite, Stem));
		m->AddEntry(Rec("1", 0, 0, 9));
		m->AddEntry(Rec("2", 0, 10, 19));
		m->AddEntry(Rec("3", 20, 0, 9, "/data/", "b.txt"));
		m->AddEntry(Rec("4", 30, 0, 9, Book.c_str(), (std::string("c.epub") + UnpackedExtension).c_str()));
		MDTREC Old = Rec("5", 40, 0, 9, "/data/", "old.txt");
		Old.SetDeleted(GDT_TRUE);
		m->AddEntry(Old);
		INDEXEDFILES Seen;
		Seen["/data/a.txt"].Size = 20;
		Seen["/data/a.txt"].Time = 5000000000123456789LL;
		Seen["/data/bad.xml"].Size = 7;
		Seen["/data/bad.xml"].Time = 8;
		m->SetFiles(Seen);
	}
	{
		std::unique_ptr<MDT> m(OpenKind(Sqlite, Stem));
		INDEXEDFILES Files;
		REQUIRE(m->GetFiles(&Files));
		CHECK(Files.size() == 4);
		CHECK(Files["/data/a.txt"].Documents == 2);
		CHECK(Files["/data/a.txt"].Size == 20);
		CHECK(Files["/data/a.txt"].Time == 5000000000123456789LL);
		CHECK(Files["/data/a.txt"].DocType == "USPAT");
		CHECK(Files["/data/b.txt"].Time == -1);
		CHECK(Files["/data/b.txt"].Documents == 1);
		CHECK(Files["/books/c.epub"].Documents == 1);
		CHECK(Files["/data/bad.xml"].Documents == 0);
		std::set<std::string> Names;
		m->GetFilesOfType("uspat", &Names);
		CHECK(Names == std::set<std::string>{"/books/c.epub", "/data/a.txt",
						     "/data/b.txt"});

		m->ForgetFiles({"/data/a.txt", "/books/c.epub", "/data/not-there"});
		REQUIRE(m->GetFiles(&Files));
		CHECK(Files.size() == 2);
		CHECK(Files.count("/data/b.txt") == 1);
		CHECK(Files.count("/data/bad.xml") == 1);
		CHECK(m->RemoveDeleted() == 4);
		CHECK(m->GetTotalEntries() == 1);
	}
	{
		// A flat table does not.
		INDEXEDFILES Files;
		const STRING Other = NewStem();
		std::unique_ptr<MDT> m(OpenKind(Flat, Other));
		CHECK_FALSE(m->GetFiles(&Files));
		m->AddEntry(Rec("1", 0, 0, 9));
		MDTREC Old = Rec("2", 10, 0, 9, "/data/", "old.txt");
		Old.SetDeleted(GDT_TRUE);
		m->AddEntry(Old);
		std::set<std::string> Names;
		m->GetFilesOfType("SIMPLE", &Names);
		CHECK(Names.empty());
		m->GetFilesOfType("uspat", &Names);
		CHECK(Names.size() == 1);
		m.reset();
		RemoveFiles(Other);
	}
	RemoveFiles(Stem);
}
