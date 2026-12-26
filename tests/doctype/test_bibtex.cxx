// Tests for doctype/bibtex.hxx / doctype/bibtex.cxx (class BIBTEX).
// Linked against the real implementation via TEST_ENGINE_DOCTYPE_SRCS in
// the top-level Makefile, not reimplemented here.
//
// BIBTEX's constructor just forwards to DOCTYPE(DbParent), so the same
// minimal TESTIDBOBJ shape used by the other doctype/ tests works here
// too, extended with a DocTypeAddRecord() override (IDBOBJ's default is
// a no-op) so ParseRecords()'s record-splitting can actually be
// observed. ParseFields()/ParseRecords() both read bytes back off disk,
// so these tests use a temp file the same way test_colondoc.cxx/
// test_medline.cxx do -- including going through
// RECORD::SetPathName()/SetFileName() (not a single combined path)
// since SetFileName() strips any directory component via RemovePath().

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
#include "doctype.hxx"
#include "bibtex.hxx"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>

namespace {

class TESTIDBOBJ : public IDBOBJ {
public:
	std::vector<std::pair<GPTYPE, GPTYPE>> Records;

	void DfdtAddEntry(const DFD&) override {}
	INT IsStopWord(CHR*, INT) const override { return 0; }
	GPTYPE ParseWords(const STRING&, CHR*, INT, INT, GPTYPE*, INT) override { return 0; }
	void DocTypeAddRecord(const RECORD& NewRecord) override {
		Records.push_back({NewRecord.GetRecordStart(), NewRecord.GetRecordEnd()});
	}
};

struct TempFile {
	STRING Dir;
	STRING Base;

	explicit TempFile(const char* Contents) {
		char tmpl[] = "/tmp/isearch2_test_bibtex_XXXXXX";
		int fd = mkstemp(tmpl);
		write(fd, Contents, strlen(Contents));
		close(fd);
		Dir = "/tmp/";
		Base = tmpl + strlen("/tmp/");
	}

	~TempFile() {
		STRING Path(Dir);
		Path.Cat(Base);
		remove(Path);
	}
};

std::string ExtractField(const char* FileContents, FC& fc) {
	return std::string(FileContents + fc.GetFieldStart(),
			    fc.GetFieldEnd() - fc.GetFieldStart() + 1);
}

/// The entries of a file: their text, as the records have it.
std::vector<std::string> Entries(const std::string& Contents) {
	TempFile file(Contents.c_str());
	TESTIDBOBJ db;
	BIBTEX bt(&db);
	RECORD FileRecord;
	FileRecord.SetPathName(file.Dir);
	FileRecord.SetFileName(file.Base);
	bt.ParseRecords(FileRecord);
	std::vector<std::string> Result;
	for (const auto& Place : db.Records)
		Result.push_back(Contents.substr(Place.first, Place.second - Place.first + 1));
	return Result;
}

/// The fields of an entry, as "NAME=text in the file;".
std::string Fields(const std::string& Entry) {
	TempFile file(Entry.c_str());
	TESTIDBOBJ db;
	BIBTEX bt(&db);
	RECORD record;
	record.SetPathName(file.Dir);
	record.SetFileName(file.Base);
	record.SetRecordStart(0);
	record.SetRecordEnd(0);  // 0: up to the end of the file
	bt.ParseFields(&record);
	DFT dft;
	record.GetDft(&dft);
	std::string Result;
	for (INT x = 1; x <= dft.GetTotalEntries(); x++) {
		DF df;
		STRING name;
		FCT fct;
		FC fc;
		dft.GetEntry(x, &df);
		df.GetFieldName(&name);
		df.GetFct(&fct);
		for (INT y = 1; y <= fct.GetTotalEntries(); y++) {
			fct.GetEntry(y, &fc);
			Result += std::string((const char*)name) + "=" + ExtractField(Entry.c_str(), fc) + ";";
		}
	}
	return Result;
}

}  // namespace

typedef std::vector<std::string> LIST;

TEST_CASE("BIBTEX::ParseRecords makes a record of each entry", "[bibtex]") {
	REQUIRE(Entries("@article{k1,title=\"First\"}@article{k2,title=\"Second\"}") ==
		LIST{"@article{k1,title=\"First\"}", "@article{k2,title=\"Second\"}"});
	// BUGFIX #6: each "}" used to be the end of a record.
	REQUIRE(Entries("@a{k, title = {One {T}wo}, year = 1}\n\n@b{l, title = {Three}}\n") ==
		LIST{"@a{k, title = {One {T}wo}, year = 1}", "@b{l, title = {Three}}"});
	// Round brackets, and brackets inside of quotes.
	REQUIRE(Entries("@a(k, t = \"x) y\", u = {)})\n@b{l, t = \"{\"} }\"}") ==
		LIST{"@a(k, t = \"x) y\", u = {)})", "@b{l, t = \"{\"} }\"}"});
}

TEST_CASE("BIBTEX::ParseRecords leaves out what is not an entry", "[bibtex]") {
	REQUIRE(Entries("a@b.org, me@x (y, z) @ {k, }\n@string{s = \"@a{k, }\"}\n"
			"@Preamble{\"\\x{y}\"}\n@comment{\n@a{no, t = {no}}\n}\n@a{k, t = s}") ==
		LIST{"@a{k, t = s}"});
	// Such as BibTeX itself: only the word "@comment" is left out.
	REQUIRE(Entries("@comment{ no end\n@a{k, t = s}") == LIST{"@a{k, t = s}"});
	REQUIRE(Entries("").empty());
	REQUIRE(Entries("@").empty());
	REQUIRE(Entries("Only text {here}.").empty());
}

TEST_CASE("BIBTEX::ParseRecords: an entry without an end does not take the next ones", "[bibtex]") {
	REQUIRE(Entries("@a{k, t = {no end,\n  y = 1}\n\n@a{l, t = {x}}\n@a{m, t = \"no end}\n@string{s = {x}}") ==
		LIST{"@a{k, t = {no end,\n  y = 1}", "@a{l, t = {x}}", "@a{m, t = \"no end}"});
	// This is not the start of an entry.
	REQUIRE(Entries("@a{k, t = {x\n@home {or not}}}") == LIST{"@a{k, t = {x\n@home {or not}}}"});
	REQUIRE(Entries("@a{k") == LIST{"@a{k"});
}

TEST_CASE("BIBTEX::ParseFields makes a field of each value", "[bibtex]") {
	// BUGFIX #5: without the quotes. BUGFIX #7: not only the title in quotes.
	REQUIRE(Fields("@article{key, title = \"A Great Title\"}") ==
		"ENTRYTYPE=article;CITEKEY=key;TITLE=A Great Title;");
	REQUIRE(Fields("@Book(k:1, booktitle = { In {B}races }, TITLE={T}, year = 1986 ,)") ==
		"ENTRYTYPE=Book;CITEKEY=k:1;BOOKTITLE=In {B}races;TITLE=T;YEAR=1986;");
	REQUIRE(Fields("@a{k, month = \"1~\" # jan # {, x}, note = \"a {\"}b{\"} c\"}") ==
		"ENTRYTYPE=a;CITEKEY=k;MONTH=1~\" # jan # {, x;NOTE=a {\"}b{\"} c;");
}

TEST_CASE("BIBTEX::ParseFields adds no field without a value", "[bibtex]") {
	// BUGFIX #4: an entry without a title had an empty one.
	REQUIRE(Fields("@article{key, author = \"Someone\"}") ==
		"ENTRYTYPE=article;CITEKEY=key;AUTHOR=Someone;");
	REQUIRE(Fields("@a{k, title = {}, note = \"\"}") == "ENTRYTYPE=a;CITEKEY=k;");
}

TEST_CASE("BIBTEX::ParseFields goes on after a mistake", "[bibtex]") {
	REQUIRE(Fields("@a{k, title is not here, year = 1986}") ==
		"ENTRYTYPE=a;CITEKEY=k;YEAR=1986;");
	REQUIRE(Fields("@a{k, title = {No comma} year = 1986}") ==
		"ENTRYTYPE=a;CITEKEY=k;TITLE=No comma;YEAR=1986;");
	REQUIRE(Fields("@a{title = {No key}}") == "ENTRYTYPE=a;TITLE=No key;");
	// BUGFIX #3: these leaked. They must not read past the end either.
	for (const char* Entry : {"@a{k, title = \"Unterminated", "@a{k, title = {", "@a{k, title =",
				  "@a{k, title", "@a{k,", "@a{", "@a{k, = , \" , { , # }", "@a{k, t = #"})
		REQUIRE(Fields(Entry).compare(0, 12, "ENTRYTYPE=a;") == 0);
}
