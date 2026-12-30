// Tests for the codes for letters in HTML: ReadHtmlCode(), FindHtmlCodes() and
// BlankHtmlCodes() in src/common.cxx, and the document types that use them.

#include "catch_amalgamated.hpp"

#include "isearch.hxx"
#include "common.hxx"
#include "idbobj.hxx"
#include "html.hxx"
#include "taglist.hxx"

#include <string>
#include <vector>

namespace {

class TESTIDBOBJ : public IDBOBJ {
public:
	INT IsStopWord(CHR*, INT) const override { return 0; }
	GPTYPE ParseWords(const STRING&, CHR*, INT, INT, GPTYPE*, INT) override { return 0; }
	void DfdtAddEntry(const DFD&) override {}
};

/// What a code stands for and how long it is, such as "é8", or "0".
std::string Code(const std::string& Text) {
	std::string Letters;
	const INT Length = ReadHtmlCode(Text.data(), Text.size(), &Letters);
	return Letters + std::to_string(Length);
}

/// Text as the FTS5 engine gets it from a document type.
template <class TYPE> std::string Read(const std::string& Text) {
	TESTIDBOBJ Db;
	TYPE Type(&Db);
	std::vector<TEXTESCAPE> Escapes;
	Type.FindEscapes(Text.data(), (INT)Text.size(), &Escapes);
	std::string Result;
	size_t Next = 0;
	for (const TEXTESCAPE& Escape : Escapes) {
		REQUIRE((size_t)Escape.Start >= Next);
		REQUIRE(Escape.Text.size() <= (size_t)Escape.Length);
		Result += Text.substr(Next, Escape.Start - Next) + Escape.Text;
		Next = Escape.Start + Escape.Length;
	}
	return Result + Text.substr(Next);
}

/// Text as it is when the document type looks for words.
template <class TYPE> std::string Cleaned(std::string Text) {
	TESTIDBOBJ Db;
	TYPE Type(&Db);
	const INT Length = (INT)Text.size();
	Text += '\0';
	Type.ReplaceWithSpace(&Text[0], Length);
	Text.resize(Length);
	return Text;
}

}  // namespace


TEST_CASE("Codes for letters in HTML are read", "[htmlcodes]") {
	CHECK(Code("&eacute;s") == "\xC3\xA9" "8");
	CHECK(Code("&Eacute;") == "\xC3\x89" "8");
	CHECK(Code("&#233;") == "\xC3\xA9" "6");
	CHECK(Code("&#xE9;") == "\xC3\xA9" "6");
	CHECK(Code("&#Xe9;") == "\xC3\xA9" "6");
	CHECK(Code("&lstrok;") == "\xC5\x82" "8");
	CHECK(Code("&thetasym;") == "\xCF\x91" "10");
	CHECK(Code("&amp;") == "&5");
	CHECK(Code("&lt;") == "<4");
	CHECK(Code("&nbsp;") == "\xC2\xA0" "6");
	// Windows-1252, as in older pages: an apostrophe.
	CHECK(Code("&#146;") == "\xE2\x80\x99" "6");
	// It only says where a word can be divided.
	CHECK(Code("&shy;") == "5");
	CHECK(Code("&#173;") == "6");
}

TEST_CASE("Other texts are no codes in HTML", "[htmlcodes]") {
	for (const char* Text : { "", "&", "&;", "&#;", "&#x;", "&eacute", "&eacute ;",
			"&unknown;", "&EACUTE;", "eacute;", "&#0;", "&#xD800;", "&#x110000;",
			"&#99999999999999999999;", "&#2x3;", "& amp;", "&copy=2" })
		CHECK((std::string(Text) + Code(Text)) == std::string(Text) + "0");
}

TEST_CASE("HTML gives the letters and not the names of codes", "[htmlcodes]") {
	CHECK(Read<HTML>("<p>caf&eacute; &unknown; R&D &amp;") ==
	      "<p>caf\xC3\xA9 &unknown; R&D &");
	CHECK(Cleaned<HTML>("<p>caf&eacute;s &nbsp;x &so;") ==
	      " p caf        s       x  so ");
}

TEST_CASE("TAGLIST only reads the text in its tags", "[htmlcodes]") {
	const std::string Text = "a&eacute;<title>&Eacute;t&eacute;</title>\xC3\xA9<h1>x<b>y</b></h1>z&eacute;";
	CHECK(Read<TAGLIST>(Text) == " \xC3\x89t\xC3\xA9 x<b>y</b> ");
	std::string Words;
	for (const char c : Cleaned<TAGLIST>(Text))
		if (c != ' ') Words += c;
	CHECK(Words == "txy");
	CHECK(Read<TAGLIST>("no tags") == " ");
	CHECK(Read<TAGLIST>("") == "");
	CHECK(Read<TAGLIST>("<title>x") == " ");
	CHECK(Read<TAGLIST>("<title></title>") == "  ");
}
