// Tests for src/index.hxx / src/index.cxx (class INDEX).
// Linked against the real implementation via TEST_ENGINE_OBJS in the
// top-level Makefile, not reimplemented here.
//
// INDEX's constructor tolerates a minimal IDBOBJ: ComposeDbFn/ffopen
// both have harmless default bodies (ffopen returns nullptr), so the
// constructor takes the "file not found" branch and returns cleanly --
// same TESTIDBOBJ shape as tests/src/test_filemap.cxx, just without
// needing a real MDT. Search/AddRecordList/merge methods need a full
// on-disk index (DFDT, MDT, postings files) to exercise meaningfully
// and aren't covered here; this focuses on the bugs fixed this turn.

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
#include "index.hxx"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

class TESTIDBOBJ : public IDBOBJ {
public:
	void DfdtAddEntry(const DFD&) override {}
	INT IsStopWord(CHR*, INT) const override { return 0; }
	GPTYPE ParseWords(const STRING&, CHR*, INT, INT, GPTYPE*, INT) override { return 0; }
};

}  // namespace

TEST_CASE("INDEX constructor safely initializes pointer members", "[index]") {
	// BUGFIX #3 (see docs/BUG_CATALOG.md#srcindexcxx): SetCache,
	// DocTypePtr, and TheThesaurus used to be left uninitialized.
	// GetDocTypePtr() is the one public accessor that exposes one of
	// them directly, so it's the observable proxy for this fix: it must
	// read nullptr right after construction, not garbage.
	TESTIDBOBJ db;
	INDEX index(&db, STRING("/tmp/isearch2_test_index_ctor"));
	REQUIRE(index.GetDocTypePtr() == nullptr);
}

TEST_CASE("INDEX::IsStopWord recognizes stop words case-insensitively", "[index]") {
	// BUGFIX #7 (see docs/BUG_CATALOG.md#srcindexcxx): this used to
	// unconditionally `return 0` before the binary-search lookup ever
	// ran, so every word -- stop word or not -- came back as "not a
	// stop word". These cases would all have failed before the fix.
	TESTIDBOBJ db;
	INDEX index(&db, STRING("/tmp/isearch2_test_index_stopword"));

	char w1[] = "the";
	REQUIRE(index.IsStopWord(w1, 3) == 1);

	char w2[] = "The";  // case-insensitive match
	REQUIRE(index.IsStopWord(w2, 3) == 1);

	char w3[] = "a";
	REQUIRE(index.IsStopWord(w3, 1) == 1);

	char w4[] = "5";  // digits are in stoplist too
	REQUIRE(index.IsStopWord(w4, 1) == 1);
}

TEST_CASE("INDEX::IsStopWord returns 0 for ordinary words", "[index]") {
	TESTIDBOBJ db;
	INDEX index(&db, STRING("/tmp/isearch2_test_index_notstopword"));

	char w[] = "aardvark";
	REQUIRE(index.IsStopWord(w, (INT)strlen(w)) == 0);
}

TEST_CASE("INDEX::IsStopWord finds every word of the list and nothing that only resembles one", "[index]") {
	// The list is searched through a hash table now.
	TESTIDBOBJ db;
	INDEX index(&db, STRING("/tmp/isearch2_test_index_stoplist"));
	for (const char* Word : {"about", "and", "of", "with", "you", "z"}) {
		std::string w(Word);
		CAPTURE(w);
		REQUIRE(index.IsStopWord(&w[0], (INT)w.size()) == 1);
		std::string longer = w + "qq";
		REQUIRE(index.IsStopWord(&longer[0], (INT)longer.size()) == 0);
	}
	char next[] = "the end";	// the word ends at the space
	REQUIRE(index.IsStopWord(next, 7) == 1);
	char none[] = " the";
	REQUIRE(index.IsStopWord(none, 4) == 0);
}

TEST_CASE("INDEX::IsStopWord knows accented words in capitals and in ISO 8859-1", "[index]") {
	// BUGFIX #22 (docs/BUG_CATALOG.md#srcindexcxx)
	TESTIDBOBJ db;
	INDEX index(&db, STRING("/tmp/isearch2_test_index_accents"));
	const auto Common = [&](std::string Word) {
		return index.IsStopWord(&Word[0], (INT)Word.size()) == 1;
	};
	for (const GDT_BOOLEAN Fold : {GDT_FALSE, GDT_TRUE}) {
		CAPTURE(Fold);
		REQUIRE(index.SetLanguage("fr", Fold));
		CHECK(Common("m\xC3\xAAme"));
		CHECK(Common("M\xC3\x8AME"));
		CHECK(Common("m\xEAme"));
		CHECK(Common("M\xCAME"));
		CHECK(Common("sur"));
		CHECK(!Common("s\xC3\xBBr"));		// "sure", not "on"
		CHECK(!Common("m\xC3\xA8me"));		// another accent
		// Without its accent only if accents do not matter
		CHECK(Common("meme") == (Fold == GDT_TRUE));
	}
}

TEST_CASE("SortGps sorts like std::sort, for short and long lists", "[index]") {
	srand(12345);
	for (const size_t Count : {0, 1, 2, 100, 5000, 200000}) {
		for (const int Shift : {0, 20}) {
			std::vector<GPTYPE> a(Count);
			for (GPTYPE& g : a)
				g = ((GPTYPE)rand() << Shift) + 7;
			std::vector<GPTYPE> b = a;
			std::sort(b.begin(), b.end());
			SortGps(a.data(), a.size());
			REQUIRE(a == b);
		}
	}
}

TEST_CASE("SortWordIndex orders words as strncmp does, equal ones by position", "[index]") {
	// Few different letters and short words, so that many words are equal
	// for a while and some for all of the characters that count.
	srand(4711);
	for (const int Letters : {1, 2, 26}) {
		std::string Text;
		std::vector<GPTYPE> Index;
		while (Text.size() < 60000) {
			Index.push_back((GPTYPE)Text.size());
			const int Length = 1 + rand() % 6;
			for (int i = 0; i < Length; i++)
				Text += (char)('a' + rand() % Letters);
			Text += rand() % 50 ? ' ' : '\0';
			if (rand() % 20 == 0)
				Text += (char)0xe9;	// above 127
		}
		std::vector<GPTYPE> Expected = Index;
		std::stable_sort(Expected.begin(), Expected.end(),
				 [&Text](GPTYPE a, GPTYPE b) {
			return strncmp(Text.c_str() + a, Text.c_str() + b,
				       StringCompLength) < 0;
		});
		SortWordIndex(Index.data(), (INT)Index.size(), Text.c_str());
		REQUIRE(Index == Expected);
	}
}

TEST_CASE("SortWordIndex sorts the last words of a file by the text in that file", "[index]") {
	// Pieces of text from different files. What a search sees at a position
	// is the rest of the piece and then what follows it in its own file.
	srand(815);
	for (int Round = 0; Round < 20; Round++) {
		std::string Text;
		std::vector<GPTYPE> Index;
		std::vector<TEXTBREAK> Breaks;
		std::vector<std::string> Seen;	// by position
		while (Text.size() < 3000) {
			const size_t Start = Text.size();
			const int Words = rand() % 12;	// also none
			for (int w = 0; w < Words; w++) {
				Index.push_back((GPTYPE)Text.size());
				Text += (char)('a' + rand() % 2);
				if (w + 1 < Words || rand() % 2)
					Text += ' ';
			}
			static const char* const Rest[] = {"", " ", " B, a", "\n\n a bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"};
			std::string After = Rest[rand() % 4];
			TEXTBREAK Break;
			Break.End = (GPTYPE)Text.size();
			Break.SetAfter(After.data(), (INT)std::min(After.size(), (size_t)StringCompLength));
			Breaks.push_back(Break);
			for (size_t p = Start; p < Text.size(); p++)
				Seen.push_back((Text.substr(p) + Break.After).substr(0, StringCompLength));
		}
		std::vector<GPTYPE> Expected = Index;
		std::stable_sort(Expected.begin(), Expected.end(),
				 [&Seen](GPTYPE a, GPTYPE b) { return Seen[a] < Seen[b]; });
		SortWordIndex(Index.data(), (INT)Index.size(), Text.c_str(), Breaks);
		REQUIRE(Index == Expected);
	}
}

TEST_CASE("SortWordIndex copes with no words, one word and words at the end", "[index]") {
	SortWordIndex(nullptr, 0, "");
	GPTYPE one[] = {0};
	SortWordIndex(one, 1, "x");
	REQUIRE(one[0] == 0);
	GPTYPE some[] = {0, 2, 4, 6};
	SortWordIndex(some, 4, "b a b a");	// "a" ends the text
	REQUIRE(some[0] == 6);
	REQUIRE(some[1] == 2);
	REQUIRE(some[2] == 4);
	REQUIRE(some[3] == 0);
}
