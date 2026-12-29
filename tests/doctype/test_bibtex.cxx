// Tests for doctype/bibtex.hxx / doctype/bibtex.cxx (class BIBTEX).
// Linked against the real implementation via TEST_ENGINE_DOCTYPE_SRCS in
// the top-level Makefile, not reimplemented here.
//
// Each test writes a file, reads its entries, and looks at what Present() shows
// of them. A database that only collects the records takes the place of IDB.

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

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <stdlib.h>

namespace {

class TESTIDBOBJ : public IDBOBJ {
public:
	std::vector<RECORD> Records;
	std::string Stem;

	void DfdtAddEntry(const DFD&) override {}
	INT IsStopWord(CHR*, INT) const override { return 0; }
	GPTYPE ParseWords(const STRING&, CHR*, INT, INT, GPTYPE*, INT) override { return 0; }
	void ComposeDbFn(STRING* Buffer, const CHR* Suffix) const override {
		*Buffer = (Stem + Suffix).c_str();
	}
	void DocTypeAddRecord(const RECORD& Record) override { Records.push_back(Record); }
};

/// What an element set shows of each entry of a file.
std::vector<std::string> Show(const std::string& Contents, const char* Element) {
	char Folder[] = "/tmp/isearch2_test_bibtex_XXXXXX";
	REQUIRE(mkdtemp(Folder));
	const std::string Path = Folder;
	std::ofstream(Path + "/a.bib", std::ios::binary) << Contents;
	TESTIDBOBJ db;
	db.Stem = Path + "/db";
	BIBTEX bt(&db);
	RECORD File;
	File.SetPathName(STRING((Path + "/").c_str()));
	File.SetFileName(STRING("a.bib"));
	bt.ParseRecords(File);
	std::vector<std::string> Shown;
	for (RECORD& Record : db.Records) {
		RESULT Result;
		STRING Name, Text;
		Record.GetPathName(&Name);
		Result.SetPathName(Name);
		Record.GetFileName(&Name);
		Result.SetFileName(Name);
		Result.SetRecordStart(Record.GetRecordStart());
		Result.SetRecordEnd(Record.GetRecordEnd());
		bt.Present(Result, STRING(Element), &Text);
		Shown.push_back(std::string((const char*)Text));

		// Nothing is written: the record is in the BibTeX file itself.
		Record.GetFullFileName(&Name);
		CHECK(std::string((const char*)Name) == Path + "/a.bib");
		// The place of each field begins and ends inside of its brackets.
		bt.ParseFields(&Record);
		DFT dft;
		Record.GetDft(&dft);
		const GPTYPE Length = Record.GetRecordEnd() - Record.GetRecordStart() + 1;
		for (INT x = 1; x <= dft.GetTotalEntries(); x++) {
			DF df;
			FCT fct;
			FC fc;
			dft.GetEntry(x, &df);
			df.GetFct(&fct);
			fct.GetEntry(1, &fc);
			CHECK(fc.GetFieldStart() <= fc.GetFieldEnd());
			CHECK(fc.GetFieldEnd() < Length);
		}
	}
	std::filesystem::remove_all(Path);
	return Shown;
}

/// The entries of a file as they are in it.
std::vector<std::string> Entries(const std::string& Contents) {
	return Show(Contents, "F");
}

/// The values of the only entry of a file, as "NAME=value;".
std::string Fields(const std::string& Contents) {
	const std::vector<std::string> Shown = Show(Contents, "S");
	REQUIRE(Shown.size() == 1);
	std::string Result;
	for (size_t x = 0; x < Shown[0].size(); x++) {
		if (Shown[0].compare(x, 2, ": ") == 0) { Result += '='; x++; }
		else Result += Shown[0][x] == '\n' ? ';' : Shown[0][x];
	}
	return Result;
}

/// The words that the FTS5 engine gets for an entry: what ReplaceWithSpace()
/// leaves, with the text of FindEscapes() in its place.
std::string Indexed(std::string Entry) {
	TESTIDBOBJ db;
	BIBTEX bt(&db);
	std::vector<TEXTESCAPE> Escapes;
	bt.FindEscapes(Entry.data(), (INT)Entry.size(), &Escapes);
	std::vector<char> Buffer(Entry.begin(), Entry.end());
	Buffer.push_back('\0');
	bt.ReplaceWithSpace(Buffer.data(), (INT)Entry.size());
	std::string Text, Result;
	size_t Next = 0;
	for (const TEXTESCAPE& Escape : Escapes) {
		CHECK((size_t)Escape.Start >= Next);
		CHECK(Escape.Text.size() <= (size_t)Escape.Length);
		Text.append(Buffer.data() + Next, (size_t)Escape.Start - Next);
		Text += Escape.Text;
		Next = (size_t)(Escape.Start + Escape.Length);
	}
	CHECK(Next <= Entry.size());
	Text.append(Buffer.data() + Next, Entry.size() - Next);
	for (const char c : Text)
		if (c != ' ' || (!Result.empty() && Result.back() != ' ')) Result += c;
	while (!Result.empty() && Result.back() == ' ') Result.pop_back();
	return Result;
}

/// The text for a title in TeX.
std::string Title(const std::string& Tex) {
	const std::string Found = Fields("@a{k, title = {" + Tex + "}}");
	const std::string Start = "ENTRYTYPE=a;CITEKEY=k;TITLE=";
	if (Found.compare(0, Start.size(), Start) != 0) return "";
	return Found.substr(Start.size(), Found.size() - Start.size() - 1);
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

TEST_CASE("BIBTEX makes a field of each value", "[bibtex]") {
	// BUGFIX #5: without the quotes. BUGFIX #7: not only the title in quotes.
	REQUIRE(Fields("@article{key, title = \"A Great Title\"}") ==
		"ENTRYTYPE=article;CITEKEY=key;TITLE=A Great Title;");
	REQUIRE(Fields("@Book(k:1, booktitle = { In {B}races }, TITLE={T}, year = 1986 ,)") ==
		"ENTRYTYPE=Book;CITEKEY=k:1;BOOKTITLE=In Braces;TITLE=T;YEAR=1986;");
	REQUIRE(Fields("@a{k, month = \"1~\" # jan # {, x}, note = \"a {\"}b{\"} c\"}") ==
		"ENTRYTYPE=a;CITEKEY=k;MONTH=1 jan, x;NOTE=a \"b\" c;");
}

TEST_CASE("BIBTEX adds no field without a value", "[bibtex]") {
	// BUGFIX #4: an entry without a title had an empty one.
	REQUIRE(Fields("@article{key, author = \"Someone\"}") ==
		"ENTRYTYPE=article;CITEKEY=key;AUTHOR=Someone;");
	REQUIRE(Fields("@a{k, title = {}, note = \"\"}") == "ENTRYTYPE=a;CITEKEY=k;");
}

TEST_CASE("BIBTEX goes on after a mistake", "[bibtex]") {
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

TEST_CASE("BIBTEX turns TeX into text", "[bibtex]") {
	// BUGFIX #8: "G{\"o}del" was the words "g" and "del".
	const char* const Texts[][2] = {
		{ "{A}ssociation for {C}omputational {L}inguistics", "Association for Computational Linguistics" },
		{ "G{\\\"o}del, G\\\"odel, G\\\"{o}del, G{\\\"{o}}del", "G\u00f6del, G\u00f6del, G\u00f6del, G\u00f6del" },
		{ "Fran{\\c c}ois, Fran\\c{c}ois, Erd{\\H o}s, Ho\\v{r}ej\\v s", "Fran\u00e7ois, Fran\u00e7ois, Erd\u0151s, Ho\u0159ej\u0161" },
		{ "na{\\\"\\i}ve, na\\\"{\\i}ve, \\'{\\i}, \\^\\j", "na\u00efve, na\u00efve, \u00ed, \u0135" },
		{ "Stra{\\ss}e, c{\\oe}ur, \\AE sir, {\\L}\\'od\\'z, \\O re", "Stra\u00dfe, c\u0153ur, \u00c6sir, \u0141\u00f3d\u017a, \u00d8re" },
		{ "\\'E. Zola, \\`a, \\^{e}, \\~n, \\=o, \\.Z, \\r{u}, \\k a, \\d h", "\u00c9. Zola, \u00e0, \u00ea, \u00f1, \u014d, \u017b, \u016f, \u0105, \u1e25" },
		{ "\\'q \\'{q} \\~{} \\'", "q q ~ '" },
		{ "\\emph{One} {\\it two} \\textbf{th}ree \\& 4\\,\\% of~\\TeX{} -- ``five''", "One two three & 4 % of TeX - \"five\"" },
		{ "$\\alpha$-rays and $O(n^{2})$", "alpha-rays and O(n^2)" },
		{ "{\\noopsort{1973b}}1973 a\\-b x\\\\y", "1973 ab x y" },
		{ "d\u00e9j\u00e0 vu", "d\u00e9j\u00e0 vu" },
		{ "d\xE9j\xE0 {\\\"o}", "d\u00e9j\u00e0 \u00f6" } };	// Latin-1
	for (const auto& Text : Texts) {
		INFO(Text[0]);
		CHECK(Title(Text[0]) == Text[1]);
	}
	// An address is no TeX.
	REQUIRE(Fields("@a{k, url = {http://x.org/~me/a--b\\_c%20d}}") ==
		"ENTRYTYPE=a;CITEKEY=k;URL=http://x.org/~me/a--b_c%20d;");
}

TEST_CASE("BIBTEX leaves abbreviations as they are", "[bibtex]") {
	REQUIRE(Fields("@string{jl = {Journal}}\n@a{k, journal = jl, month = oct}") ==
		"ENTRYTYPE=a;CITEKEY=k;JOURNAL=jl;MONTH=oct;");
	REQUIRE(Show("@a{k, title = {T{\\'e}st}}", "B") == LIST{"T\u00e9st"});
	// CHAPTER is not that of a book in EPUB.
	REQUIRE(Show("@inbook{k, chapter = 3, title = {T}}", "B") == LIST{"T"});
}

TEST_CASE("BIBTEX gives the text for the TeX to the FTS5 engine", "[bibtex]") {
	// The names of the fields and of commands are no words.
	CHECK(Indexed("@book{k1, title = {The {\\it Big} \\emph{Lamp}}, year = 1986}") ==
	      "book k1 the big lamp 1986");
	CHECK(Indexed("@a{k, author = \"G{\\\"o}del\" # { G\\\"odel, {A}ss}, t = {x} # y}") ==
	      "a k g\u00f6del g\u00f6del ass x y");
	CHECK(Indexed("@a{k, t = {Stra{\\ss}e Fran{\\c c}ois {\\L}\\'od\\'z}}") ==
	      "a k stra\u00dfe fran\u00e7ois \u0141\u00f3d\u017a");
	CHECK(Indexed("@a{k, url = {http://x.org/a\\_b}}") == "a k http x org a_b");
	// What is no field can still be found.
	CHECK(Indexed("@a{k, title is lost, year = 1}") == "a k title is lost 1");
	for (const char* Entry : { "@a{k, t = {\\", "@a{k, t = {\\'", "@a{k, t = {\\c{", "@a{k, t = \"\\", "@a{", "@", "" })
		Indexed(Entry);
}
