// Tests for src/stem.hxx / src/stem.cxx (StemWord), which Iindex -stem uses.
// Linked against the real implementation via TEST_ENGINE_OBJS in the
// top-level Makefile, not reimplemented here.

#include "catch_amalgamated.hpp"

#include <string>

#include "stem.hxx"

static std::string Stem(const char* Language, const std::string& Word,
			const int Plain = 1) {
	char Buffer[StemSize];
	const int Length = StemWord(Language, Word.data(), (int)Word.size(), Plain, Buffer);
	return std::string(Buffer, Length);
}

// All words, with spaces between them, have the same stem.
static void Same(const char* Language, const std::string& Words, const int Plain = 1) {
	std::string First;
	size_t Start = 0;
	while (Start < Words.size()) {
		size_t End = Words.find(' ', Start);
		if (End == std::string::npos)
			End = Words.size();
		const std::string Word = Words.substr(Start, End - Start);
		if (First.empty())
			First = Stem(Language, Word, Plain);
		INFO(Word << " in " << Words);
		CHECK(Stem(Language, Word, Plain) == First);
		Start = End + 1;
	}
}

TEST_CASE("StemWord finds the forms of a word in each language", "[stem]") {
	Same("en", "act acts acted acting");
	Same("en", "patent patents patented");
	CHECK(Stem("en", "university") != Stem("en", "universe"));
	Same("de", "gesetz gesetze gesetzen");
	Same("de", "stadt stadte");
	Same("de", "st\xC3\xA4" "dte stadt", 0);
	Same("de", "munchen muenchen");
	Same("it", "legge leggi");
	Same("it", "cantone cantoni");
	Same("fr", "national nationale nationaux nationales");
}

TEST_CASE("StemWord: French plurals that Snowball does not see", "[stem]") {
	for (int Plain = 0; Plain < 2; Plain++) {
		Same("fr", "loi lois", Plain);
		Same("fr", "commission commissions", Plain);
		Same("fr", "danger dangers", Plain);
		Same("fr", "conflit conflits", Plain);
		Same("fr", "lieu lieux", Plain);
		Same("fr", "travail travaux", Plain);
		Same("fr", "loisir loisirs", Plain);
		Same("fr", "tenu tenus tenue tenues", Plain);
	}
	Same("fr", "mat\xC3\xA9riau mat\xC3\xA9riaux", 0);
	Same("fr", "d\xC3\xA9lai d\xC3\xA9lais", 0);
	Same("fr", "delai delais");
	Same("fr", "elu elus");
	Same("fr", "divers diverse diverses");
	Same("fr", "confus confuse");
}

TEST_CASE("StemWord: French masculine and feminine", "[stem]") {
	for (int Plain = 0; Plain < 2; Plain++) {
		Same("fr", "petit petits petite petites", Plain);
		Same("fr", "interdit interdits interdite interdites", Plain);
		Same("fr", "compris comprise comprises", Plain);
		Same("fr", "natif natifs native natives", Plain);
	}
	Same("fr", "\xC3\xA9tranger \xC3\xA9trangers \xC3\xA9trang\xC3\xA8re \xC3\xA9trang\xC3\xA8res", 0);
	Same("fr", "etranger etrangers etrangere etrangeres");
}

TEST_CASE("StemWord: French words without their accents", "[stem]") {
	Same("fr", "employer employe employes employee employees");
	Same("fr", "modifier modifie modifies modifiee");
	Same("fr", "accepter accepte acceptee");
	Same("fr", "premier premiers premiere premieres premierement");
	Same("fr", "activite activites actif active");
	CHECK(Stem("fr", "loyer") != Stem("fr", "loi"));
	CHECK(Stem("fr", "foyers") != Stem("fr", "foi"));
}

TEST_CASE("StemWord leaves other things alone", "[stem]") {
	CHECK(StemKnown("fr") == 1);
	CHECK(StemKnown("rm") == 0);
	CHECK(StemKnown("") == 0);
	CHECK(Stem("rm", "leschas") == "leschas");
	CHECK(Stem("en", "10881042s") == "10881042s");
	CHECK(Stem("fr", "a") == "a");
	CHECK(Stem("fr", "s") == "s");
	const std::string Long(100, 's');
	CHECK(Stem("fr", Long) == Long);
	char Buffer[StemSize];
	const std::string TooLong(StemSize, 'x');
	CHECK(StemWord("fr", TooLong.data(), StemSize, 1, Buffer) == 0);
	CHECK(StemWord("fr", "", 0, 1, Buffer) == 0);
}
