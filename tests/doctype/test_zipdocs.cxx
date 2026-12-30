// Tests for the document types in ZIP files, EPUB, DOCX and ODT, and for what
// they are made of: ZIPFILE, XMLTEXT, TEXTWRITER and the paths of unpacked text.
// Linked against the real implementation via TEST_ENGINE_DOCTYPE_SRCS in the
// top-level Makefile.

#include "catch_amalgamated.hpp"

#include "isearch.hxx"
#include "common.hxx"
#include "result.hxx"
#include "idbobj.hxx"
#include "mdt.hxx"
#include "docx.hxx"
#include "epub.hxx"
#include "odt.hxx"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

typedef std::vector<std::pair<std::string, std::string>> FILES;

// A folder that is gone after the test.
struct FOLDER {
	std::string Path;
	FOLDER() {
		char Name[] = "/tmp/isearch2_test_zip_XXXXXX";
		REQUIRE(mkdtemp(Name) != nullptr);
		Path = Name;
	}
	~FOLDER() { std::filesystem::remove_all(Path); }
};

void Write(const std::string& Name, const std::string& Data) {
	std::ofstream(Name, std::ios::binary) << Data;
}

std::string Number(const UINT4 Value, const int Bytes) {
	std::string Result;
	for (int x = 0; x < Bytes; x++) Result += (char)((unsigned long long)Value >> (8 * x));
	return Result;
}

UINT4 Crc(const std::string& Data) {
	UINT4 Result = 0xFFFFFFFFU;
	for (const char c : Data) {
		Result ^= (UCHR)c;
		for (int Bit = 0; Bit < 8; Bit++)
			Result = (Result & 1) ? 0xEDB88320U ^ (Result >> 1) : Result >> 1;
	}
	return Result ^ 0xFFFFFFFFU;
}

// A ZIP file with these files in it, not packed.
std::string Zip(const FILES& Files, const UINT4 Flags = 0) {
	std::string Data, Table;
	for (const auto& File : Files) {
		const std::string Same = Number(20, 2) + Number(Flags, 2) + Number(0, 6) +
			Number(Crc(File.second), 4) + Number(File.second.size(), 4) +
			Number(File.second.size(), 4) + Number(File.first.size(), 2) + Number(0, 2);
		Table += "PK\1\2" + Number(20, 2) + Same + Number(0, 4) + Number(0, 4) +
			Number(0, 2) + Number(Data.size(), 4) + File.first;
		Data += "PK\3\4" + Same + File.first + File.second;
	}
	return Data + Table + "PK\5\6" + Number(0, 4) + Number(Files.size(), 2) +
		Number(Files.size(), 2) + Number(Table.size(), 4) + Number(Data.size(), 4) + Number(0, 2);
}

class TESTIDBOBJ : public IDBOBJ {
public:
	std::vector<RECORD> Records;
	STRLIST Options;
	std::string Stem;
	void DfdtAddEntry(const DFD&) override {}
	void GetDocTypeOptions(STRLIST* Buffer) const override { *Buffer = Options; }
	INT IsStopWord(CHR*, INT) const override { return 0; }
	GPTYPE ParseWords(const STRING&, CHR*, INT, INT, GPTYPE*, INT) override { return 0; }
	void ComposeDbFn(STRING* Buffer, const CHR* Suffix) const override {
		*Buffer = (Stem + Suffix).c_str();
	}
	void DocTypeAddRecord(const RECORD& Record) override { Records.push_back(Record); }
};

// A file, and the records that a document type finds in it.
template <class TYPE> struct SAMPLE {
	FOLDER Folder;
	TESTIDBOBJ Db;
	TYPE Type;
	std::string Text;	// what was unpacked

	explicit SAMPLE(const std::string& Data, const char* Option = nullptr) : Type(&Db) {
		Db.Stem = Folder.Path + "/db";
		if (Option) Db.Options.AddEntry(STRING(Option));
		Write(Folder.Path + "/a", Data);
		RECORD File;
		File.SetPathName(STRING((Folder.Path + "/").c_str()));
		File.SetFileName(STRING("a"));
		Type.ParseRecords(File);
		std::ifstream In(Db.Stem + ".unpacked/" + Folder.Path + "/a.txt", std::ios::binary);
		Text.assign(std::istreambuf_iterator<char>(In), std::istreambuf_iterator<char>());
	}
	std::string Show(const size_t i, const char* Element) {
		RESULT Result;
		const RECORD& R = Db.Records.at(i);
		STRING S, Out;
		R.GetPathName(&S); Result.SetPathName(S);
		R.GetFileName(&S); Result.SetFileName(S);
		Result.SetRecordStart(R.GetRecordStart());
		Result.SetRecordEnd(R.GetRecordEnd());
		Type.Present(Result, STRING(Element), &Out);
		return (const CHR*)Out;
	}
};

FILES Word(const std::string& Body, const std::string& Styles = "", const std::string& Core = "") {
	return {
		{ "word/document.xml", "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:body>" + Body + "</w:body></w:document>" },
		{ "word/styles.xml", "<w:styles>" + Styles + "</w:styles>" },
		{ "docProps/core.xml", "<cp:coreProperties>" + Core + "</cp:coreProperties>" } };
}

FILES Open(const std::string& Body, const std::string& Styles = "", const std::string& Meta = "") {
	return {
		{ "META-INF/manifest.xml", "<manifest:manifest/>" },
		{ "content.xml", "<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\">"
		  "<office:automatic-styles>" + Styles + "</office:automatic-styles><office:body>" + Body + "</office:body></office:document-content>" },
		{ "meta.xml", "<office:document-meta><office:meta>" + Meta + "</office:meta></office:document-meta>" } };
}

std::string Par(const std::string& Text, const std::string& Style = "") {
	return "<w:p><w:pPr><w:pStyle w:val=\"" + Style + "\"/></w:pPr><w:r><w:t>" + Text + "</w:t></w:r></w:p>";
}

// A book with these pages, "p0.html" and so on, and this table of contents.
FILES Book(const std::vector<std::string>& Pages, const std::string& Points,
	   const std::string& Metadata = "<dc:title>Moby Dick</dc:title><dc:creator>H. Melville</dc:creator>") {
	FILES Files = {
		{ "META-INF/container.xml", "<container><rootfile full-path=\"o/b.opf\"/></container>" },
		{ "o/toc.ncx", "<ncx><navMap>" + Points + "</navMap></ncx>" } };
	std::string Items = "<item id=\"n\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>", Spine;
	for (size_t x = 0; x < Pages.size(); x++) {
		const std::string Name = "p" + std::to_string(x);
		Files.emplace_back("o/" + Name + ".html", "<html><head><title>no</title></head><body>" + Pages[x] + "</body></html>");
		Items += "<item id=\"" + Name + "\" href=\"" + Name + ".html\" media-type=\"application/xhtml+xml\"/>";
		Spine += "<itemref idref=\"" + Name + "\"/>";
	}
	Files.emplace_back("o/b.opf", "<package><metadata>" + Metadata + "</metadata><manifest>" + Items +
		"</manifest><spine toc=\"n\">" + Spine + "</spine></package>");
	return Files;
}

std::string Point(const std::string& Label, const std::string& Link) {
	return "<navPoint><navLabel><text>" + Label + "</text></navLabel><content src=\"" + Link + "\"/></navPoint>";
}

std::string Written(const std::vector<std::string>& Pieces) {
	TEXTWRITER Writer;
	for (const std::string& Piece : Pieces) {
		if (Piece == "<p>") Writer.Break(2);
		else if (Piece == "<br>") Writer.Break(1);
		else if (Piece == "<h2>") Writer.Heading(2);
		else if (Piece == "</h>") Writer.EndHeading();
		else if (Piece == "<tr>") Writer.Row();
		else if (Piece == "<td>") Writer.Cell();
		else if (Piece[0] == '=') Writer.Add(Piece.substr(1), true);
		else Writer.Add(Piece);
	}
	return Writer.GetText();
}

}  // namespace


TEST_CASE("Inflate unpacks all three kinds of blocks", "[zipfile]") {
	const std::string Own(
		"\053\311\110\125\310\116\115\055\110\055\052\126\310\117\123\050"
		"\001\162\163\062\323\063\112\024\022\363\122\220\170\120\051\250"
		"\112\053\144\016\035\264\045\046\045\247\244\246\245\147\144\146"
		"\145\347\344\346\345\027\024\026\025\227\224\226\225\127\124\126"
		"\001\000",66), Fixed(
		"\113\114\204\001\205\234\304\334\002\000",10), Stored(
		"\001\005\000\372\377\160\154\141\151\156",10);
	std::string Out;
	const std::string Line = "the keepers of the light and the light of the keepers: ";
	const std::string Wanted = Line + Line + Line + "abcdefghijklmnopqrstuvwxyz";
	CHECK(ZIPFILE::Inflate(Own, 1000, &Out));
	CHECK(Out == Wanted);
	CHECK(ZIPFILE::Inflate(Fixed, 1000, &Out));
	CHECK(Out == "aaaaaaaaaa lamp");
	CHECK(ZIPFILE::Inflate(Stored, 1000, &Out));
	CHECK(Out == "plain");
	// Too long, cut off, and nothing at all.
	CHECK_FALSE(ZIPFILE::Inflate(Own, Wanted.size() - 1, &Out));
	CHECK(ZIPFILE::Inflate(Own, Wanted.size(), &Out));
	for (size_t x = 0; x < Own.size(); x++)
		CHECK_FALSE(ZIPFILE::Inflate(Own.substr(0, x), 1000, &Out));
	// A distance to before the start of the text.
	CHECK_FALSE(ZIPFILE::Inflate(std::string("\x03\x02\x00", 3), 1000, &Out));
}

TEST_CASE("ZIPFILE reads files and says what is wrong", "[zipfile]") {
	FOLDER Folder;
	const std::string Name = Folder.Path + "/z";
	std::string Out;
	Write(Name, Zip({ { "a/B.xml", "one" }, { "c", "" } }) );
	{
		ZIPFILE File(STRING(Name.c_str()));
		CHECK(File.GetError() == "");
		CHECK(File.Has("a/B.xml"));
		CHECK(File.Has("A/b.XML"));
		CHECK_FALSE(File.Has("B.xml"));
		CHECK(File.Read("a/B.xml", &Out));
		CHECK(Out == "one");
		CHECK(File.Read("c", &Out));
		CHECK(Out == "");
		CHECK_FALSE(File.Read("d", &Out));
		CHECK(File.GetError() == "there is no 'd' in it");
	}
	std::string Data = Zip({ { "a", "one" } });
	Data[Data.find("one")] = 'O';
	const std::vector<std::pair<std::string, std::string>> Wrong = {
		{ Data, "'a' in it is damaged" },
		{ Zip({ { "a", "one" } }, 1), "it has a password" } };
	for (const auto& Case : Wrong) {
		Write(Name, Case.first);
		ZIPFILE File(STRING(Name.c_str()));
		CHECK(File.GetError() == "");
		CHECK_FALSE(File.Read("a", &Out));
		CHECK(File.GetError() == Case.second);
	}
	const std::vector<std::pair<std::string, std::string>> NoZip = {
		{ "", "it is empty" },
		{ "<html>no</html>", "it is not a ZIP file, but a text that begins with \"<html>no</html>\"" },
		{ "PG\x01\x02 rest", "it is not a ZIP file" },
		{ "Too many\ndownloads. " + std::string(300, 'x'),
		  "it is not a ZIP file, but a text that begins with \"Too many downloads. " +
		  std::string(40, 'x') + "\"" },
		{ "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1 rest", "it is a file of an old version of Word, or it has a password" },
		{ Data.substr(0, 40), "it is damaged: its end is missing" },
		{ Data.substr(40), "it is not a ZIP file" } };
	for (const auto& Case : NoZip) {
		Write(Name, Case.first);
		CHECK(ZIPFILE(STRING(Name.c_str())).GetError() == Case.second);
	}
	CHECK(ZIPFILE(STRING("/nowhere/z")).GetError() == "it cannot be opened");
}

TEST_CASE("XMLTEXT reads tags, text and what is wrong", "[xmltext]") {
	const auto Pieces = [](const std::string& Data) {
		XMLTEXT Xml(Data);
		std::string Result;
		for (XMLTEXT::KIND Kind; (Kind = Xml.Next()) != XMLTEXT::DONE; ) {
			if (Kind == XMLTEXT::TEXT) Result += "[" + Xml.GetText() + "]";
			else if (Kind == XMLTEXT::CLOSE) Result += "-" + Xml.GetName() + " ";
			else Result += "+" + Xml.GetName() + "(" + Xml.GetAttribute("a") + ") ";
		}
		return Result;
	};
	CHECK(Pieces("<?xml version='1.0'?><!DOCTYPE x><w:P x:A=\"1 &amp; 2\">t<!-- no <b> --><br/>u</w:P>") ==
	      "+p(1 & 2) [t]+br() -br [u]-p ");
	CHECK(Pieces("<p a='>'>x</p><![CDATA[<b>&amp;]]>") == "+p(>) [x]-p [<b>&amp;]");
	CHECK(Pieces("<a a=b/c/><i a>") == "+a(b/c/) +i() ");
	CHECK(Pieces("1 < 2 && <> <p") == "[1 ][< 2 && ][<> ][<p]");
	CHECK(Pieces("x<!-- never closed <p>") == "[x]");
	CHECK(Pieces("<p a=\"never closed>x") == "[<p a=\"never closed>x]");
}

TEST_CASE("XMLTEXT knows entities and codes", "[xmltext]") {
	CHECK(XMLTEXT::Decoded("&eacute;&#233;&#xE9;&oelig;&mdash;&apos;&lt;") == "ééé\u0153\u2014'<");
	CHECK(XMLTEXT::Decoded("&nosuch; & &; &#; &#xZZ; &#xD800; &#1114112; &#99999999999; &amp") ==
	      "&nosuch; & &; &#; &#xZZ; &#xD800; &#1114112; &#99999999999; &amp");
	CHECK(XMLTEXT::Decoded("&#146;") == "\u2019");	// as in Windows
	CHECK(XMLTEXT::ToUtf8("\xEF\xBB\xBF" "caf\xC3\xA9") == "café");
	CHECK(XMLTEXT::ToUtf8("<?xml encoding='ISO-8859-1'?>\xC3\xA9") == "<?xml encoding='ISO-8859-1'?>Ã©");
	CHECK(XMLTEXT::ToUtf8("caf\xE9") == "café");
	CHECK(XMLTEXT::ToUtf8(std::string("\xFF\xFE\xE9\0\x3D\xD8\0\xDE", 8)) == "é\U0001F600");
	CHECK(XMLTEXT::ToUtf8(std::string("\0<\0p", 4)) == "<p");
}

TEST_CASE("TEXTWRITER makes plain text", "[zipdoc]") {
	CHECK(Written({ " a\n b ", "c", "<p>", "<p>", "d", "<br>", "e" }) == "a b c\n\nd\ne");
	CHECK(Written({ "<h2>", "One", "<br>", "two", "</h>", "text" }) == "## One two\n\ntext");
	CHECK(Written({ "# no heading", "<p>", "#" }) == " # no heading\n\n #");
	CHECK(Written({ "light\xC2\xADhouse", "\xC2\xA0", "x" }) == "lighthouse x");
	CHECK(Written({ "a", "<p>", "<tr>", "<td>", "<p>", "b", "<p>", "<td>", "<p>", "c", "<p>", "<tr>", "<td>", "d", "<tr>", "<p>", "e" }) ==
	      "a\n\nb | c\nd\n\ne");
	CHECK(Written({ "a", "<p>", "=one\n  two\n\n\nthree" }) == "a\n\none\n  two\n\nthree");
	CHECK(Written({ "  ", "<p>" }) == "");
}

TEST_CASE("DOCX reads text, headings and properties", "[docx]") {
	const std::string Styles =
		"<w:style w:styleId=\"Titel\"><w:name w:val=\"Title\"/></w:style>"
		"<w:style w:styleId=\"b1\"><w:name w:val=\"heading 1\"/></w:style>"
		"<w:style w:styleId=\"mine\"><w:basedOn w:val=\"b1\"/></w:style>"
		"<w:style w:styleId=\"x\"><w:basedOn w:val=\"y\"/></w:style>"
		"<w:style w:styleId=\"y\"><w:basedOn w:val=\"x\"/></w:style>";
	SAMPLE<DOCX> File(Zip(Word(
		Par("The Report", "Titel") + Par("Cranes", "b1") +
		"<w:p><w:r><w:t>two cr</w:t></w:r><w:r><w:t>anes</w:t><w:tab/><w:t>here</w:t></w:r></w:p>" +
		"<w:p><w:del><w:r><w:t>gone</w:t></w:r></w:del><w:moveFrom><w:r><w:t>gone</w:t></w:r></w:moveFrom>"
		"<w:r><w:instrText>gone</w:instrText><w:t>kept</w:t></w:r></w:p>" +
		Par("Money", "mine") + Par("Round", "x"), Styles,
		"<dc:creator>J. Doe</dc:creator><dcterms:created>2026-12-24T05:00:00Z</dcterms:created>")));
	REQUIRE(File.Db.Records.size() == 1);
	CHECK(File.Text == "Title: The Report\nAuthor: J. Doe\nDate: 2026-12-24\n\n"
	      "# The Report\n\n# Cranes\n\ntwo cranes here\n\nkept\n\n# Money\n\nRound\n");
	CHECK(File.Show(0, "B") == "The Report");
	CHECK(File.Show(0, "heading") == "The Report|Cranes|Money");
	CHECK(File.Show(0, "S") == "TITLE: The Report\nAUTHOR: J. Doe\nDATE: 2026-12-24\n"
	      "HEADING: The Report\nHEADING: Cranes\nHEADING: Money\n");
	CHECK(File.Show(0, "F") == File.Text);
}

TEST_CASE("DOCX leaves out what is there twice, and has the notes", "[docx]") {
	FILES Files = Word("<w:p><w:r><mc:AlternateContent><mc:Choice><w:txbxContent>" + Par("box") +
		"</w:txbxContent></mc:Choice><mc:Fallback>" + Par("box") + "</mc:Fallback></mc:AlternateContent></w:r></w:p>");
	Files.emplace_back("word/footnotes.xml", "<w:footnotes><w:footnote w:type=\"separator\">" + Par("line") +
		"</w:footnote><w:footnote w:id=\"2\">" + Par("a note") + "</w:footnote></w:footnotes>");
	CHECK(SAMPLE<DOCX>(Zip(Files)).Text == "\nbox\n\na note\n");
}

TEST_CASE("DOCX says no to other files", "[docx]") {
	CHECK(SAMPLE<DOCX>("text").Db.Records.empty());
	CHECK(SAMPLE<DOCX>(Zip({ { "content.xml", "x" } })).Db.Records.empty());
	CHECK(SAMPLE<DOCX>(Zip({ { "word/document.xml", "<html/>" } })).Db.Records.empty());
	CHECK(SAMPLE<DOCX>(Zip(Word(""))).Db.Records.empty());
}

TEST_CASE("ODT reads text, headings and properties", "[odt]") {
	const std::string Styles =
		"<style:style style:name=\"P1\" style:parent-style-name=\"Title\"/>"
		"<style:style style:name=\"x\" style:parent-style-name=\"y\"/>"
		"<style:style style:name=\"y\" style:parent-style-name=\"x\"/>";
	SAMPLE<ODT> File(Zip(Open(
		"<text:p text:style-name=\"P1\">The<text:line-break/>Report</text:p><text:h text:outline-level=\"2\"><text:number>1.</text:number>Cranes</text:h>"
		"<text:p text:style-name=\"x\">two cr<text:span>anes</text:span><text:tab/>here<text:s text:c=\"3\"/>on <text:title>Report</text:title></text:p>"
		"<text:h>Money</text:h><text:h text:outline-level=\"9\">Deep</text:h>", Styles,
		"<dc:creator>Last</dc:creator><meta:initial-creator>J. Doe</meta:initial-creator><meta:keyword>a</meta:keyword><meta:keyword>b</meta:keyword>"
		"<dc:date>2027-01-01T00:00:00</dc:date><meta:creation-date>2026-12-24T05:00:00</meta:creation-date>")));
	REQUIRE(File.Db.Records.size() == 1);
	CHECK(File.Text == "Title: The Report\nAuthor: J. Doe\nKeywords: a\nKeywords: b\nDate: 2026-12-24\n\n"
	      "# The Report\n\n## Cranes\n\ntwo cranes here on Report\n\n# Money\n\n###### Deep\n");
	CHECK(File.Show(0, "B") == "The Report");
	CHECK(File.Show(0, "heading") == "The Report|Cranes|Money|Deep");
}

TEST_CASE("ODT puts notes at the end, and leaves out what is no text", "[odt]") {
	FILES Files = Open("<text:tracked-changes><text:p>gone</text:p></text:tracked-changes>"
		"<text:p>one<text:note><text:note-citation>1</text:note-citation><text:note-body><text:p>a note</text:p></text:note-body></text:note> sentence"
		"<office:annotation><dc:creator>gone</dc:creator><text:p>gone</text:p></office:annotation></text:p>"
		"<text:table-of-content><text:table-of-content-source><text:index-title-template>gone</text:index-title-template>"
		"</text:table-of-content-source><text:index-body><text:p>Contents</text:p></text:index-body></text:table-of-content>"
		"<table:table><table:table-row><table:table-cell><text:p>a</text:p></table:table-cell><table:table-cell><text:p>b</text:p></table:table-cell></table:table-row></table:table>"
		"<text:p><draw:frame><draw:text-box><text:p>box</text:p></draw:text-box><svg:title>gone</svg:title><svg:desc>gone</svg:desc></draw:frame></text:p>"
		"<text:p>so <draw:frame><draw:object xlink:href=\"./O 1\"/></draw:frame><draw:frame><draw:object xlink:href=\"./O 2\"/></draw:frame></text:p>");
	Files.emplace_back("O 1/content.xml", "<?xml version=\"1.0\"?><math><mi>E</mi><mo>=</mo><mi>m</mi><annotation>gone</annotation></math>");
	Files.emplace_back("O 2/content.xml", "<office:document-content><text:p>chart</text:p></office:document-content>");
	CHECK(SAMPLE<ODT>(Zip(Files)).Text == "\none sentence\n\nContents\n\na | b\n\nbox\n\nso E = m\n\na note\n");
}

TEST_CASE("ODT says no to other files and to those with a password", "[odt]") {
	CHECK(SAMPLE<ODT>("text").Db.Records.empty());
	CHECK(SAMPLE<ODT>(Zip(Word(Par("text")))).Db.Records.empty());
	CHECK(SAMPLE<ODT>(Zip({ { "content.xml", "<html/>" } })).Db.Records.empty());
	CHECK(SAMPLE<ODT>(Zip(Open(""))).Db.Records.empty());
	FILES Files = Open("<text:p>noise</text:p>");
	CHECK(SAMPLE<ODT>(Zip(Files)).Db.Records.size() == 1);
	Files[0].second = "<manifest:manifest><manifest:encryption-data/></manifest:manifest>";
	CHECK(SAMPLE<ODT>(Zip(Files)).Db.Records.empty());
}

TEST_CASE("EPUB makes a record of each chapter", "[epub]") {
	const FILES Files = Book({
		"<p>Cover</p>",
		"<h1 id=\"c1\">Loomings</h1><p>Call me Ishmael.</p><h1><a id=\"c2\"/>The Bag</h1><p>I stuffed a shirt.</p>",
		"<p>It went on.</p><p id=\"c3\">The Inn</p>" },
		Point("1. Loomings", "p1.html#c1") + Point("2. The Bag", "p1.html#c2") + Point("3. The Inn", "p2.html#c3"));
	SAMPLE<EPUB> File(Zip(Files));
	REQUIRE(File.Db.Records.size() == 5);
	CHECK(File.Show(0, "F") == "Title: Moby Dick\nAuthor: H. Melville\n\nCover\n");
	CHECK(File.Show(1, "F") == "Title: Moby Dick\nChapter: 1. Loomings\nAuthor: H. Melville\n\n# Loomings\n\nCall me Ishmael.\n");
	CHECK(File.Show(2, "B") == "Moby Dick: 2. The Bag");
	CHECK(File.Show(2, "text") == "# The Bag\n\nI stuffed a shirt.");
	// The next page goes on with the same chapter.
	CHECK(File.Show(3, "chapter") == "2. The Bag");
	CHECK(File.Show(3, "text") == "It went on.");
	CHECK(File.Show(4, "chapter") == "3. The Inn");

	SAMPLE<EPUB> Whole(Zip(Files), "records=book");
	REQUIRE(Whole.Db.Records.size() == 1);
	CHECK(Whole.Show(0, "B") == "Moby Dick");
	CHECK(Whole.Show(0, "heading") == "Loomings|The Bag");
}

TEST_CASE("EPUB: a part and its chapter at the same place", "[epub]") {
	SAMPLE<EPUB> File(Zip(Book({ "<div id=\"a\"><h1 id=\"b\">One</h1></div>" },
		Point("Part I", "p0.html#a") + Point("Chapter 1", "p0.html#b"))));
	REQUIRE(File.Db.Records.size() == 1);
	CHECK(File.Show(0, "chapter") == "Part I / Chapter 1");
}

TEST_CASE("EPUB: metadata, and pages without a table of contents", "[epub]") {
	SAMPLE<EPUB> File(Zip(Book({ "<script>no</script><p>one</p><img/>", "<svg/>", "<p>two</p>" }, "",
		"<dc:title>T</dc:title><dc:subject>A</dc:subject><dc:subject>B</dc:subject><dc:date>2026-12-24T00:00:00Z</dc:date>"
		"<dc:description>&lt;p&gt;Good &lt;b&gt;book&lt;/b&gt;&lt;/p&gt;</dc:description>")));
	REQUIRE(File.Db.Records.size() == 2);
	CHECK(File.Show(0, "F") == "Title: T\nSubject: A\nSubject: B\nDate: 2026-12-24\nDescription: Good book\n\none\n");
	CHECK(File.Show(1, "F") == "Title: T\nSubject: A\nSubject: B\nDate: 2026-12-24\n\ntwo\n");
}

TEST_CASE("EPUB: a locked book is not read, one with locked fonts is", "[epub]") {
	const auto Locked = [](const std::string& Name) {
		FILES Files = Book({ "<p>\x01\x02\x03 noise</p>" }, "");
		Files.emplace_back("META-INF/encryption.xml", "<encryption><CipherReference URI=\"" + Name + "\"/></encryption>");
		return Zip(Files);
	};
	CHECK(SAMPLE<EPUB>(Locked("o/p0.html")).Db.Records.empty());
	CHECK(SAMPLE<EPUB>(Locked("o/font.ttf")).Db.Records.size() == 1);
	CHECK(SAMPLE<EPUB>(Zip({ { "word/document.xml", "" } })).Db.Records.empty());
}

TEST_CASE("The names of the lines at the start are not words", "[zipdoc]") {
	SAMPLE<DOCX> File(Zip(Word(Par("Title: text"), "", "<dc:title>Whales: a study</dc:title>")));
	std::string Text = File.Text;
	const INT Length = (INT)Text.size();
	Text += '\0';
	File.Type.ReplaceWithSpace(&Text[0], Length);
	Text.resize(Length);
	CHECK(Text == "       whales  a study  title  text ");
}

TEST_CASE("Paths of unpacked text lead to the document and back", "[common]") {
	for (const char* Path : { "", "/a/b/", "../../c/", "a..b/", "100%/", "C:/x%2E/" }) {
		STRING Place = UnpackedPath("/db/BOOKS", Path), File = "m.epub.txt";
		CHECK(std::string((const CHR*)Place).find("/db/BOOKS.unpacked/") == 0);
		CHECK(std::string((const CHR*)Place).find("/../") == std::string::npos);
		const STRING Stored = StoredPath("/db/BOOKS", Place);
		CHECK(std::string((const CHR*)Stored).find("BOOKS") == std::string::npos);
		CHECK(FullPath("/new/B2", Stored) == UnpackedPath("/new/B2", Path));
		CHECK(OriginalFile(&Place, &File));
		CHECK(Place == Path);
		CHECK(File == "m.epub");
	}
	// Those of other documents stay as they are.
	STRING Path = "/db/BOOKS/", File = "m.txt";
	CHECK_FALSE(OriginalFile(&Path, &File));
	CHECK(StoredPath("/db/BOOKS", Path) == Path);
	CHECK(FullPath("/db/BOOKS", Path) == Path);
	Path = "/db/BOOKS.unpacked/";
	File = "m.epub";
	CHECK_FALSE(OriginalFile(&Path, &File));
}

TEST_CASE("A document table finds unpacked text after the database was moved", "[mdt]") {
	for (const char* Kind : { "flat", "sqlite" }) {
		FOLDER Folder;
		setenv("ISEARCH_MDT", Kind, 1);
		const std::string Old = Folder.Path + "/old", New = Folder.Path + "/new";
		std::filesystem::create_directory(Old);
		{
			std::unique_ptr<MDT> Table(MDT::Open((Old + "/D").c_str(), GDT_FALSE));
			Table->Resize(1);
			MDTREC Record;
			Record.SetKey("1");
			Record.SetPathName(UnpackedPath((Old + "/D").c_str(), "/books/"));
			Record.SetFileName("m.epub.txt");
			Table->AddEntry(Record);
		}
		unsetenv("ISEARCH_MDT");
		std::filesystem::rename(Old, New);
		std::unique_ptr<MDT> Table(MDT::Open((New + "/D").c_str(), GDT_FALSE));
		MDTREC Record;
		STRING Path;
		Table->GetEntry(1, &Record);
		Record.GetPathName(&Path);
		CHECK(std::string((const CHR*)Path) == New + "/D.unpacked//books/");
	}
}

TEST_CASE("RemoveUnpacked deletes only what was unpacked", "[common]") {
	FOLDER Folder;
	const std::string Stem = Folder.Path + "/D", Inside = Stem + ".unpacked/a/b";
	std::filesystem::create_directories(Inside);
	Write(Inside + "/m.epub.txt", "x");
	Write(Stem + ".unpacked/mine.doc", "x");
	RemoveUnpacked(Stem.c_str());
	CHECK_FALSE(std::filesystem::exists(Stem + ".unpacked/a"));
	CHECK(std::filesystem::exists(Stem + ".unpacked/mine.doc"));
	std::filesystem::remove(Stem + ".unpacked/mine.doc");
	RemoveUnpacked(Stem.c_str());
	CHECK_FALSE(std::filesystem::exists(Stem + ".unpacked"));
	RemoveUnpacked(Stem.c_str());	// nothing there
}

TEST_CASE("RemoveUnpackedFile deletes one file and the folders empty then", "[common]") {
	FOLDER Folder;
	const std::string Stem = Folder.Path + "/D", Top = Stem + ".unpacked/";
	// As UnpackedPath() makes it, with two "/".
	std::filesystem::create_directories(Top + "/a/b");
	std::filesystem::create_directories(Top + "/a/c");
	Write(Top + "/a/b/m.epub.txt", "x");
	Write(Top + "/a/c/n.epub.txt", "x");
	Write(Folder.Path + "/other.txt", "x");
	Write(Top + "/a/mine.doc", "x");

	RemoveUnpackedFile(Stem.c_str(), (Folder.Path + "/other.txt").c_str());
	CHECK(std::filesystem::exists(Folder.Path + "/other.txt"));
	RemoveUnpackedFile(Stem.c_str(), (Top + "/a/mine.doc").c_str());
	CHECK(std::filesystem::exists(Top + "/a/mine.doc"));

	RemoveUnpackedFile(Stem.c_str(), (Top + "/a/b/m.epub.txt").c_str());
	CHECK_FALSE(std::filesystem::exists(Top + "/a/b"));
	CHECK(std::filesystem::exists(Top + "/a/c/n.epub.txt"));
	std::filesystem::remove(Top + "/a/mine.doc");
	RemoveUnpackedFile(Stem.c_str(), (Top + "/a/c/n.epub.txt").c_str());
	CHECK_FALSE(std::filesystem::exists(Stem + ".unpacked"));
	CHECK(std::filesystem::exists(Folder.Path));
	RemoveUnpackedFile(Stem.c_str(), (Top + "/a/c/n.epub.txt").c_str());	// nothing there
}

TEST_CASE("OutdatedText tells of files that changed or are gone", "[common]") {
	FOLDER Folder;
	const std::string File = Folder.Path + "/m.epub";
	const STRING Place = UnpackedPath((Folder.Path + "/D").c_str(), (Folder.Path + "/").c_str());
	const std::string Copy = std::string((const CHR*)Place) + "m.epub.txt";
	std::filesystem::create_directories((const CHR*)Place);
	Write(File, "x");
	Write(Copy, "x");
	const auto Problem = [&]() { return std::string((const CHR*)OutdatedText(Place, "m.epub.txt")); };
	const auto Time = std::filesystem::last_write_time(Copy);

	std::filesystem::last_write_time(File, Time - std::chrono::hours(1));
	CHECK(Problem() == "");
	std::filesystem::last_write_time(File, Time);
	CHECK(Problem() == "");
	std::filesystem::last_write_time(File, Time + std::chrono::seconds(1));
	CHECK(Problem().find("has changed") != std::string::npos);
	std::filesystem::remove(File);
	CHECK(Problem().find("not there any more") != std::string::npos);
	// Other documents are searched as they are.
	CHECK(OutdatedText((Folder.Path + "/").c_str(), "gone.txt") == "");
}
