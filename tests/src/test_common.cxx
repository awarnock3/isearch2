// Tests for src/common.hxx / src/common.cxx (free-function grab bag:
// path helpers, file/db existence checks, endianness helpers, and a
// few string/date utilities).
// Linked against the real implementation via TEST_ENGINE_OBJS in the
// top-level Makefile, not reimplemented here.

#include "catch_amalgamated.hpp"

#include "common.hxx"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace {

// Owns a real temp file on disk and removes it on scope exit.
struct TempFile {
	STRING Path;

	TempFile() {
		char tmpl[] = "/tmp/isearch2_test_common_XXXXXX";
		int fd = mkstemp(tmpl);
		REQUIRE(fd != -1);
		REQUIRE(write(fd, "hello", 5) == 5);
		close(fd);
		Path = tmpl;
	}

	~TempFile() {
		remove(Path);
	}
};

}  // namespace

TEST_CASE("AddTrailingSlash appends DIR_SLASH when missing", "[common]") {
	STRING s("/some/dir");
	AddTrailingSlash(&s);
	REQUIRE(s == "/some/dir/");
}

TEST_CASE("AddTrailingSlash is a no-op when already present", "[common]") {
	STRING s("/some/dir/");
	AddTrailingSlash(&s);
	REQUIRE(s == "/some/dir/");
}

TEST_CASE("AddTrailingSlash appends a slash to a single-character path like \".\"", "[common]") {
	// BUGFIX #7 (docs/BUG_CATALOG.md#srccommoncxx): the length guard used
	// to be `> 1`, so a single-character path never got a trailing slash
	// at all -- confirmed via Isearch-cgi/api_search.cxx's own "." db_path
	// fallback silently concatenating into ".mydb.mdt" instead of
	// "./mydb.mdt".
	STRING s(".");
	AddTrailingSlash(&s);
	REQUIRE(s == "./");
}

TEST_CASE("AddTrailingSlash leaves an empty path empty", "[common]") {
	// Not the same as the single-character case above: appending a slash
	// to "" would change "no path" into "root directory", a real,
	// deliberate behavior difference -- confirmed this stays untouched.
	STRING s("");
	AddTrailingSlash(&s);
	REQUIRE(s.GetLength() == 0);
}

TEST_CASE("RemovePath keeps only the last path component", "[common]") {
	STRING s("/some/dir/file.txt");
	RemovePath(&s);
	REQUIRE(s == "file.txt");
}

TEST_CASE("RemovePath is a no-op with no DIR_SLASH", "[common]") {
	STRING s("file.txt");
	RemovePath(&s);
	REQUIRE(s == "file.txt");
}

TEST_CASE("RemoveFileName keeps only the directory prefix", "[common]") {
	STRING s("/some/dir/file.txt");
	RemoveFileName(&s);
	REQUIRE(s == "/some/dir/");
}

TEST_CASE("RemoveFileName yields empty with no DIR_SLASH", "[common]") {
	// Complement of RemovePath(): no directory component means the
	// directory part IS empty -- see Iindex.cxx's DBPathName/DBFileName
	// split, which relies on exactly this pairing.
	STRING s("file.txt");
	RemoveFileName(&s);
	REQUIRE(s == "");
}

TEST_CASE("RemoveFileExtension strips the last extension, keeping the dot", "[common]") {
	STRING s("archive.tar.gz");
	RemoveFileExtension(&s);
	REQUIRE(s == "archive.tar.");
}

TEST_CASE("RemoveFileExtension is a no-op with no '.'", "[common]") {
	// BUGFIX #4 (see docs/BUG_CATALOG.md#srccommoncxx): used to wipe the
	// whole string via EraseAfter(0) instead of leaving it untouched.
	STRING s("myfile");
	RemoveFileExtension(&s);
	REQUIRE(s == "myfile");
}

TEST_CASE("GetFileSize overloads agree on a real file", "[common]") {
	TempFile f;
	REQUIRE(GetFileSize(f.Path) == 5);
	REQUIRE(GetFileSize((const CHR*)f.Path) == 5);

	PFILE fp = fopen(f.Path, "rb");
	REQUIRE(fp != nullptr);
	REQUIRE(GetFileSize(fp) == 5);
	fclose(fp);
}

TEST_CASE("GetFileSize returns -1 for a missing file", "[common]") {
	REQUIRE(GetFileSize(STRING("/nonexistent/isearch2_test_common_missing")) == (off_t)-1);
}

TEST_CASE("IsFile is true for a regular file, false for a directory or missing path", "[common]") {
	TempFile f;
	REQUIRE(IsFile(f.Path) == GDT_TRUE);
	REQUIRE(IsFile((const CHR*)f.Path) == GDT_TRUE);
	REQUIRE(IsFile(STRING("/tmp")) == GDT_FALSE);
	REQUIRE(IsFile(STRING("/nonexistent/isearch2_test_common_missing")) == GDT_FALSE);
}

TEST_CASE("DBExists finds a matching .dbi or .vdb, not an unrelated stem", "[common]") {
	char tmpl[] = "/tmp/isearch2_test_common_db_XXXXXX";
	int fd = mkstemp(tmpl);
	close(fd);
	remove(tmpl);
	STRING Stem(tmpl);

	REQUIRE(DBExists(Stem) == GDT_FALSE);

	STRING DbiPath = Stem;
	DbiPath.Cat(".dbi");
	FILE* fp = fopen(DbiPath, "w");
	REQUIRE(fp != nullptr);
	fclose(fp);

	REQUIRE(DBExists(Stem) == GDT_TRUE);
	remove(DbiPath);
}

TEST_CASE("IsAlnum accepts letters, digits, and underscore", "[common]") {
	REQUIRE(IsAlnum('a') == GDT_TRUE);
	REQUIRE(IsAlnum('Z') == GDT_TRUE);
	REQUIRE(IsAlnum('5') == GDT_TRUE);
	REQUIRE(IsAlnum('_') == GDT_TRUE);
}

TEST_CASE("IsAlnum rejects whitespace and punctuation", "[common]") {
	REQUIRE(IsAlnum(' ') == GDT_FALSE);
	REQUIRE(IsAlnum('.') == GDT_FALSE);
	REQUIRE(IsAlnum(',') == GDT_FALSE);
}

TEST_CASE("trimWhitespace strips leading and trailing spaces", "[common]") {
	char buf[32];
	strcpy(buf, "  hello world  ");
	trimWhitespace(buf);
	REQUIRE(std::string(buf) == "hello world");
}

TEST_CASE("trimWhitespace handles an empty string without crashing", "[common]") {
	char buf[8] = "";
	trimWhitespace(buf);
	REQUIRE(std::string(buf) == "");
}

TEST_CASE("ParseIsoDate returns 0.0 for an empty string", "[common]") {
	REQUIRE(ParseIsoDate(STRING("")) == 0.0);
}

TEST_CASE("ParseIsoDate parses a bare date to a whole-number day value", "[common]") {
	DOUBLE d = ParseIsoDate(STRING("2026-08-07"));
	REQUIRE(d == 20260807.0);
}

TEST_CASE("ParseIsoDate folds a T..Z time into the fractional part", "[common]") {
	// BUGFIX #5 (see docs/BUG_CATALOG.md#srccommoncxx): date_val/time_val
	// used to be uninitialized reads whenever the date lacked '-' or the
	// time lacked ':'; a well-formed date+time exercises both branches
	// that now seed them explicitly.
	DOUBLE d = ParseIsoDate(STRING("2026-08-07T12:00:00Z"));
	REQUIRE(d > 20260807.0);
	REQUIRE(d < 20260808.0);
	REQUIRE(d == Catch::Approx(20260807.5).epsilon(0.001));
}

TEST_CASE("ParseIsoDate returns the sentinel for a non-digit date", "[common]") {
	REQUIRE(ParseIsoDate(STRING("not-a-date")) == -99999999.0);
}

TEST_CASE("IsBigEndian returns a stable value", "[common]") {
	// Just confirms it runs and is self-consistent; the actual value is
	// host-dependent.
	GDT_BOOLEAN a = IsBigEndian();
	GDT_BOOLEAN b = IsBigEndian();
	REQUIRE(a == b);
}

TEST_CASE("GpSwab reverses every byte of a GPTYPE in place", "[common]") {
	const size_t n = sizeof(GPTYPE);
	GPTYPE g = 0;
	unsigned char* b = (unsigned char*)&g;
	for (size_t i = 0; i < n; i++) b[i] = (unsigned char)(0x11 * (i + 1));
	GpSwab(&g);
	for (size_t i = 0; i < n; i++) REQUIRE(b[i] == (unsigned char)(0x11 * (n - i)));
}

TEST_CASE("GpSwab is its own inverse", "[common]") {
	// BUGFIX #2 (see docs/BUG_CATALOG.md#srccommoncxx): previously read
	// an uninitialized local on every call in this build.
	GPTYPE original = (GPTYPE)0x123456789abcdef0ull;
	GPTYPE g = original;
	GpSwab(&g);
	REQUIRE(g != original);
	GpSwab(&g);
	REQUIRE(g == original);
}

TEST_CASE("rename() actually renames a file instead of recursing forever", "[common]") {
	// BUGFIX #3 (see docs/BUG_CATALOG.md#srccommoncxx): this overload
	// used to call itself instead of the C library, overflowing the
	// stack on every invocation.
	char tmpl[] = "/tmp/isearch2_test_common_rename_XXXXXX";
	int fd = mkstemp(tmpl);
	close(fd);
	STRING From(tmpl);
	STRING To(tmpl);
	To.Cat(".renamed");

	REQUIRE(rename(From, To) == 0);
	REQUIRE(IsFile(To) == GDT_TRUE);
	REQUIRE(IsFile(From) == GDT_FALSE);
	remove(To);
}

TEST_CASE("CharTable: letters, digits and underscore, and the text cleaned for indexing", "[common]") {
	const CHARTABLE& Chars = CharTable();
	for (int c = 0; c < 256; c++) {
		CAPTURE(c);
		REQUIRE((IsAlnum((CHR)c) != 0) == (Chars.Alnum[c] != 0));
		if (c < 128) {
			const bool Word = isalnum(c) || c == '_';
			REQUIRE((Chars.Alnum[c] != 0) == Word);
			REQUIRE(Chars.Clean[c] == (Word ? tolower(c) : ' '));
		}
	}
}

TEST_CASE("BlankMarks takes out UTF-8 characters that are no letters", "[common]") {
	// BUGFIX #20 (docs/BUG_CATALOG.md#srcindexcxx)
	const std::pair<std::string, std::string> Cases[] = {
		{ "", "" },
		{ "plain, text", "plain, text" },
		{ "\xE2\x80\x9Cyes\xE2\x80\x9D", "   yes   " },		// curly quotes
		{ "l\xE2\x80\x99homme", "l   homme" },
		{ "war\xE2\x80\x94" "and", "war   and" },			// a dash
		{ "deep\xC2\xA0" "fried", "deep  fried" },			// a fixed space
		{ "\xEF\xBB\xBFword", "   word" },				// the start of a file
		{ "\xF0\x9F\x98\x80ha", "    ha" },
		{ "5\xC3\x97" "6", "5  6" },
		{ "Acme\xE2\x84\xA2", "Acme   " },
		// Letters and digits stay, also those of other scripts.
		{ "\xC3\x89mile na\xC3\xAFve \xC5\x93uvre x\xC2\xB2", "\xC3\x89mile na\xC3\xAFve \xC5\x93uvre x\xC2\xB2" },
		{ "\xE3\x81\x82\xE3\x80\x82\xE6\x97\xA5", "\xE3\x81\x82   \xE6\x97\xA5" },
		// ISO 8859-1: not UTF-8, so nothing changes.
		{ "caf\xE9 \xE2ge \xC2ge", "caf\xE9 \xE2ge \xC2ge" },
		// Cut off at the end. A letter could follow the last one.
		{ "yes\xE2\x80", "yes  " },
		{ "yes\xE2", "yes " },
		{ "caf\xC3", "caf\xC3" } };
	for (const auto& Case : Cases) {
		std::string Text = Case.first;
		CAPTURE(Text);
		BlankMarks(&Text[0], Text.size());
		CHECK(Text == Case.second);
	}
}

TEST_CASE("BlankMarks takes bytes that are no UTF-8 for Windows-1252", "[common]") {
	const std::pair<std::string, std::string> Cases[] = {
		{ "\x93yes\x94", " yes " },
		{ "l\x92homme", "l homme" },
		{ "war\x97" "and", "war and" },
		{ "deep\xA0" "fried\xAE", "deep fried " },
		{ "c\x9Cur na\xEFve", "c\x9Cur na\xEFve" },
		// Not the start of a character with three bytes
		{ "Zo\xEB\x94", "Zo\xEB " } };
	for (const auto& Case : Cases) {
		std::string Text = Case.first;
		CAPTURE(Text);
		BlankMarks(&Text[0], Text.size(), GDT_TRUE);
		CHECK(Text == Case.second);
	}
	std::string Text = "Zo\xEB\x94";
	BlankMarks(&Text[0], Text.size());
	CHECK(Text == "Zo\xEB\x94");		// more could follow
}

TEST_CASE("FoldLetters leaves out accents and makes small letters", "[common]") {
	const std::pair<std::string, std::string> Cases[] = {
		{ "", "" },
		{ "Plain, TEXT", "Plain, TEXT" },	// ASCII is left to others
		{ "caf\xC3\xA9 CAF\xC3\x89", "cafe CAFe" },
		{ "cafe\xCC\x81", "cafe" },		// an accent of its own
		{ "caf\xE9 \xD6l", "cafe ol" },		// ISO 8859-1
		{ "stra\xC3\x9F" "e STRA\xE1\xBA\x9E" "E stra\xDF" "e", "strasse STRAssE strasse" },
		{ "\xC5\x93uvre \xC5\x92UVRE \x9Cuvre", "oeuvre oeUVRE oeuvre" },
		{ "\xC3\xA6on \xC3\x86ON", "aeon aeON" },
		{ "Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t", "Tieng Viet" },
		{ "\xC5\x81\xC3\xB3" "d\xC5\xBA", "\xC5\x82" "odz" },	// l with a stroke is a letter
		{ "\xD0\x9C\xD0\x9E", "\xD0\xBC\xD0\xBE" },	// Cyrillic capitals
		{ "\xE6\x97\xA5\xF0\x9F\x98\x80", "\xE6\x97\xA5\xF0\x9F\x98\x80" } };
	for (const auto& Case : Cases) {
		std::string Result = "x";
		CAPTURE(Case.first);
		FoldLetters(Case.first.data(), Case.first.size(), FOLD_ACCENTS, &Result);
		CHECK(Result == "x" + Case.second);
	}
	CHECK(IsAscii("caf", 3));
	CHECK(!IsAscii("caf\xE9", 4));
}

TEST_CASE("FoldLetters leaves out strokes, unless the database is older", "[common]") {
	const std::pair<std::string, std::string> Cases[] = {
		{ "\xC5\x81\xC3\xB3" "d\xC5\xBA w\xC5\x82oski", "lodz wloski" },
		{ "S\xC3\xB8ren \xC3\x98rsted s\xF8ren", "Soren orsted soren" },
		{ "\xC4\x90or\xC4\x91" "e \xC3\xB0", "dorde d" },
		{ "\xC3\x9Eingvellir \xFEing", "thingvellir thing" },
		{ "\xC4\xA6" "a\xC4\xA7 \xC5\xA6\xC5\xA7 \xC4\xB1", "hah tt i" },
		{ "stra\xC3\x9F" "e", "strasse" } };
	for (const auto& Case : Cases) {
		std::string Result;
		CAPTURE(Case.first);
		FoldLetters(Case.first.data(), Case.first.size(), FOLD_STROKES, &Result);
		CHECK(Result == Case.second);
	}
	std::string Old;
	FoldLetters("\xC3\x9E\xC3\xB8", 4, FOLD_ACCENTS, &Old);
	CHECK(Old == "\xC3\xBE\xC3\xB8");
}

TEST_CASE("FoldedKey reads as much of a file as it needs", "[common]") {
	const auto Key = [](const std::string& Text) {
		return FoldedKey([&](CHR* Buffer, const INT Bytes) {
			const size_t Length = std::min(Text.size(), (size_t)Bytes);
			memcpy(Buffer, Text.data(), Length);
			return (INT)Length;
		}, FOLD_STROKES);
	};
	CHECK(Key("") == "");
	CHECK(Key("\xC5\x81\xC3\xB3" "d\xC5\xBA") == "lodz");
	CHECK(Key("caf\xC3\xA9\xE2\x80\x9D") == "cafe   ");
	// 500 accents on the first letter
	std::string Text = "a", Accents;
	for (int x = 0; x < 500; x++) Accents += "\xCC\x81";
	CHECK(Key("a" + Accents + "bcdefghijklmnopqrstuvwxyz0123456789") ==
	      "abcdefghijklmnopqrstuvwxyz012345");
	CHECK(Key("a" + Accents) == "a");
}

TEST_CASE("HtmlText makes text harmless in a web page", "[common]") {
	CHECK(HtmlText("plain text") == "plain text");
	CHECK(HtmlText("") == "");
	CHECK(HtmlText("<b a=\"1\" c='2'>&amp;</b>") ==
	      "&lt;b a=&quot;1&quot; c=&#39;2&#39;&gt;&amp;amp;&lt;/b&gt;");
	// Letters in UTF-8 stay as they are.
	CHECK(HtmlText("caf\xC3\xA9 < 1") == "caf\xC3\xA9 &lt; 1");
}

TEST_CASE("A text with a zero byte is shown completely", "[common]") {
	const STRING Text("a\0<b", 4);
	REQUIRE(JsonQuoted(Text) == "\"a\\u0000<b\"");
	const STRING Html = HtmlText(Text);
	REQUIRE(std::string(Html, Html.GetLength()) == std::string("a\0&lt;b", 7));
}

TEST_CASE("AfterLine counts zero bytes", "[common]") {
	FILE* const Fp = tmpfile();
	REQUIRE(Fp != nullptr);
	fwrite("one\ntw\0o\nthree", 1, 14, Fp);
	rewind(Fp);
	CHR Line[100];
	GPTYPE Position = 0;
	for (const GPTYPE Expected : {4, 9, 14}) {
		REQUIRE(fgets(Line, sizeof(Line), Fp) != nullptr);
		Position = AfterLine(Fp, Line, Position);
		REQUIRE(Position == Expected);
	}
	fclose(Fp);
}
