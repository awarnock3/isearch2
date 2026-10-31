// Tests for src/iindex_prompt.hxx / src/iindex_prompt.cxx (Iindex's
// interactive prompts). Driven with fmemopen() streams.

#include "catch_amalgamated.hpp"

#include "iindex_prompt.hxx"

#include <string.h>

using namespace iindex_prompt;

namespace {
struct Streams {
	char outbuf[2048];
	FILE *in;
	FILE *out;
	explicit Streams(const char *input) {
		memset(outbuf, 0, sizeof(outbuf));
		in = fmemopen((void *)input, strlen(input), "r");
		out = fmemopen(outbuf, sizeof(outbuf), "w");
	}
	~Streams() { fclose(in); fclose(out); }
};
}

TEST_CASE("PromptLine returns default on empty input, EOF cancels", "[iindex_prompt]") {
	std::string a;
	{ Streams s("\n"); REQUIRE(PromptLine(s.in, s.out, "Q", "def", a)); REQUIRE(a == "def"); }
	{ Streams s("  mine  \n"); REQUIRE(PromptLine(s.in, s.out, "Q", "def", a)); REQUIRE(a == "mine"); }
	{ Streams s(""); REQUIRE_FALSE(PromptLine(s.in, s.out, "Q", "def", a)); }
}

TEST_CASE("PromptYesNo re-asks on junk", "[iindex_prompt]") {
	bool a = false;
	Streams s("maybe\nYES\n");
	REQUIRE(PromptYesNo(s.in, s.out, "Q", false, a));
	REQUIRE(a);
	Streams t("\n");
	REQUIRE(PromptYesNo(t.in, t.out, "Q", false, a));
	REQUIRE_FALSE(a);
}

TEST_CASE("PromptChoice accepts number or name and re-asks", "[iindex_prompt]") {
	std::vector<std::string> c = {"HTML", "SGMLTAG", "SIMPLE"};
	std::string a;
	{ Streams s("2\n"); REQUIRE(PromptChoice(s.in, s.out, "T", c, "", a)); REQUIRE(a == "SGMLTAG"); }
	{ Streams s("simple\n"); REQUIRE(PromptChoice(s.in, s.out, "T", c, "", a)); REQUIRE(a == "SIMPLE"); }
	{ Streams s("9\nbogus\n1\n"); REQUIRE(PromptChoice(s.in, s.out, "T", c, "", a)); REQUIRE(a == "HTML"); }
	{ Streams s("\n"); REQUIRE(PromptChoice(s.in, s.out, "T", c, "", a)); REQUIRE(a.empty()); }
	{ Streams s("\n"); REQUIRE(PromptChoice(s.in, s.out, "T", c, "HTML", a)); REQUIRE(a == "HTML"); }
}

TEST_CASE("BuildCommandLine quotes and orders arguments", "[iindex_prompt]") {
	REQUIRE(BuildCommandLine("POETRY", "SIMPLE", false, false, {"*.txt"}) ==
	        "Iindex -d POETRY -t SIMPLE *.txt");
	REQUIRE(BuildCommandLine("my db", "", true, true, {"a b", "it's"}) ==
	        "Iindex -d 'my db' -a -r 'a b' 'it'\\''s'");
}
