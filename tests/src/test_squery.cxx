// Tests for src/squery.hxx / src/squery.cxx (class SQUERY).
// Linked against the real implementation via TEST_ENGINE_SRCS in the
// top-level Makefile, not reimplemented here.
//
// OpenThesaurus() constructs a real THESAURUS, but THESAURUS's
// search-time constructor tolerates a nonexistent path/file cleanly
// (its OpenParentsFile()/OpenChildrenFile() just fopen() and return
// early on failure -- see src/thesaurus.cxx), so these tests point it
// at a scratch path that doesn't exist rather than building real
// .syn/.spx/.scx files on disk.

#include "catch_amalgamated.hpp"

#include <string>
#include <vector>

#include "gdt.h"
#include "defs.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "attr.hxx"
#include "strlist.hxx"
#include "attrlist.hxx"
#include "mdtrec.hxx"
#include "mdt.hxx"
#include "dfd.hxx"
#include "dfdt.hxx"
#include "fc.hxx"
#include "fct.hxx"
#include "df.hxx"
#include "dft.hxx"
#include "record.hxx"
#include "result.hxx"
#include "idbobj.hxx"
#include "iresult.hxx"
#include "opobj.hxx"
#include "operand.hxx"
#include "termobj.hxx"
#include "sterm.hxx"
#include "rset.hxx"
#include "irset.hxx"
#include "opstack.hxx"
#include "operator.hxx"
#include "tokengen.hxx"
#include "thesaurus.hxx"
#include "squery.hxx"

TEST_CASE("SQUERY SetTerm/GetTerm round-trips a single term", "[squery]") {
	SQUERY q;
	q.SetTerm("dolphin");
	STRING term;
	q.GetTerm(&term);
	REQUIRE(term == "dolphin");
}

TEST_CASE("SQUERY SetTerm/GetTerm round-trips a field-qualified, right-truncated term", "[squery]") {
	SQUERY q;
	q.SetTerm("TITLE/whale*");
	STRING term;
	q.GetTerm(&term);
	REQUIRE(term == "TITLE/whale*");
}

TEST_CASE("SQUERY SetTerm/GetTerm round-trips multiple OR-joined terms", "[squery]") {
	// BUGFIX #10: they came back with the last one first.
	SQUERY q;
	q.SetTerm("dolphin whale");
	STRING term;
	q.GetTerm(&term);
	REQUIRE(term == "dolphin whale");
	q.SetTerm("title/\"blue whale\":3 dolph* \"a b*\"");
	q.GetTerm(&term);
	REQUIRE(term == "TITLE/\"blue whale\":3 dolph* \"a b*\"");
}

namespace {

struct ParsedTerm { std::string term, field, weight; bool truncated; };

// The terms of a parsed query in the order they were written, without the
// operators.
std::vector<ParsedTerm> Terms(const SQUERY& q) {
	std::vector<ParsedTerm> out;
	OPSTACK Stack;
	q.GetOpstack(&Stack);
	POPOBJ Op;
	for (Stack >> Op; Op; Stack >> Op) {
		if (Op->GetOpType() == TypeOperand) {
			STRING s;
			ATTRLIST a;
			Op->GetTerm(&s);
			Op->GetAttributes(&a);
			ParsedTerm t;
			t.term = (const char*)s;
			if (a.AttrGetFieldName(&s)) t.field = (const char*)s;
			if (a.AttrGetTermWeight(&s)) t.weight = (const char*)s;
			t.truncated = a.AttrGetRightTruncation();
			out.insert(out.begin(), t);
		}
		delete Op;
	}
	return out;
}

}  // namespace

TEST_CASE("SQUERY removes both quotes from a phrase", "[squery]") {
	const bool rpn = GENERATE(false, true);
	const char* text = GENERATE("\"neural network\"", "TITLE/\"neural network\"",
	                            "\"neural network\":5", "TITLE/\"neural network\":5",
	                            "\"neural netw*\"");
	CAPTURE(rpn, text);
	SQUERY q;
	if (rpn) q.SetRpnTerm(text); else q.SetTerm(text);
	std::vector<ParsedTerm> t = Terms(q);
	REQUIRE(t.size() == 1);
	const std::string in = text;
	const bool star = in.find('*') != std::string::npos;
	REQUIRE(t[0].term == (star ? "neural netw" : "neural network"));
	REQUIRE(t[0].truncated == star);
	REQUIRE(t[0].field == (in[0] == 'T' ? "TITLE" : ""));
	REQUIRE(t[0].weight == (in.find(":5") != std::string::npos ? "5" : ""));
}

TEST_CASE("SQUERY takes a slash in a quoted phrase as part of the phrase", "[squery]") {
	const bool rpn = GENERATE(false, true);
	CAPTURE(rpn);
	struct { const char *text, *term, *field, *weight; } const cases[] = {
		{"\"and/or\"", "and/or", "", ""},
		{"\"read/write memory\"", "read/write memory", "", ""},
		{"\"read/write memory\":5", "read/write memory", "", "5"},
		{"TITLE/\"read/write memory\"", "read/write memory", "TITLE", ""},
		{"TITLE/\"read/write memory\":5", "read/write memory", "TITLE", "5"},
		{"read/write", "write", "READ", ""},
	};
	for (const auto& c : cases) {
		CAPTURE(c.text);
		SQUERY q;
		if (rpn) q.SetRpnTerm(c.text); else q.SetTerm(c.text);
		std::vector<ParsedTerm> t = Terms(q);
		REQUIRE(t.size() == 1);
		REQUIRE(t[0].term == c.term);
		REQUIRE(t[0].field == c.field);
		REQUIRE(t[0].weight == c.weight);
	}
}

TEST_CASE("SQUERY keeps the weights of terms after a phrase", "[squery]") {
	SQUERY q;
	q.SetTerm("\"neural network\" apple:5 pear");
	std::vector<ParsedTerm> t = Terms(q);
	REQUIRE(t.size() == 3);
	REQUIRE(t[1].term == "apple");
	REQUIRE(t[1].weight == "5");
	REQUIRE(t[2].weight == "");

	q.SetRpnTerm("\"neural network\" apple:5 OR");
	t = Terms(q);
	REQUIRE(t.size() == 2);
	REQUIRE(t[1].term == "apple");
	REQUIRE(t[1].weight == "5");
}

TEST_CASE("SQUERY takes only a number after a colon as a weight", "[squery]") {
	// BUGFIX #8 (see docs/BUG_CATALOG.md#srcsquerycxx)
	const bool rpn = GENERATE(false, true);
	CAPTURE(rpn);
	struct { const char *text, *term, *field, *weight; bool star; } const cases[] = {
		{"apple:5", "apple", "", "5", false},
		{"apple:-1", "apple", "", "-1", false},
		{"TITLE/app*:-1", "app", "TITLE", "-1", true},
		{"\"neural network\":-3", "neural network", "", "-3", false},
		{"re:invent", "re:invent", "", "", false},
		{"apple:", "apple:", "", "", false},
		{"apple:-", "apple:-", "", "", false},
		{"re:invent:4", "re:invent", "", "4", false},
		{"\"at 12:30\"", "at 12:30", "", "", false},
	};
	for (const auto& c : cases) {
		CAPTURE(c.text);
		SQUERY q;
		if (rpn) q.SetRpnTerm(c.text); else q.SetTerm(c.text);
		std::vector<ParsedTerm> t = Terms(q);
		REQUIRE(t.size() == 1);
		CHECK(t[0].term == c.term);
		CHECK(t[0].field == c.field);
		CHECK(t[0].weight == c.weight);
		CHECK(t[0].truncated == c.star);
	}
}

TEST_CASE("SQUERY copes with quotes that are not a phrase", "[squery]") {
	const char* text = GENERATE("\"", "\"\"", "\"unclosed phrase", "\"\":5", "\":\"");
	CAPTURE(text);
	SQUERY q;
	REQUIRE_NOTHROW(q.SetTerm(text));
	REQUIRE_NOTHROW(q.SetRpnTerm(text));
}

TEST_CASE("SQUERY SetOpstack/GetOpstack round-trips the underlying stack", "[squery]") {
	SQUERY q;
	q.SetTerm("porpoise");

	OPSTACK stack;
	q.GetOpstack(&stack);

	SQUERY q2;
	q2.SetOpstack(stack);
	STRING term;
	q2.GetTerm(&term);
	REQUIRE(term == "porpoise");
}

TEST_CASE("SQUERY's copy constructor copies term/KWAQS state but starts with no thesaurus", "[squery]") {
	SQUERY Source;
	Source.SetTerm("spatial");
	STRING Kwaqs = "some kwaqs term";
	Source.SetKWAQSTerm(Kwaqs);
	Source.OpenThesaurus("/tmp/isearch2_test_squery_nonexistent", "db");

	// BUGFIX #1 (docs/BUG_CATALOG.md#srcsqueryhxx): the compiler-
	// generated copy constructor (there was no user-declared one at
	// all) shallow-copied Thesaurus, so both Source and Copy would share
	// one THESAURUS* -- confirmed heap-use-after-free once both called
	// CloseThesaurus(). The real fix starts Copy with no thesaurus of
	// its own, so both CloseThesaurus() calls below must be safe
	// independently.
	SQUERY Copy(Source);

	STRING Term;
	Copy.GetTerm(&Term);
	REQUIRE(Term == "spatial");

	STRING CopiedKwaqs;
	Copy.GetKWAQSTerm(&CopiedKwaqs);
	REQUIRE(CopiedKwaqs == "some kwaqs term");

	Copy.CloseThesaurus();    // must be a safe no-op (Copy's Thesaurus is nullptr)
	Source.CloseThesaurus();  // must still correctly free Source's own real one
	SUCCEED();
}

TEST_CASE("SQUERY's operator= copies term/KWAQS state and does not share Thesaurus", "[squery]") {
	SQUERY Source;
	Source.SetTerm("terrestrial");
	STRING Kwaqs = "another kwaqs term";
	Source.SetKWAQSTerm(Kwaqs);
	Source.OpenThesaurus("/tmp/isearch2_test_squery_nonexistent", "db");

	SQUERY Target;
	Target.OpenThesaurus("/tmp/isearch2_test_squery_nonexistent", "db2");
	// BUGFIX #1, continued: operator= used to do `Thesaurus =
	// OtherSquery.Thesaurus;`, aliasing the source's pointer and leaking
	// Target's own previous Thesaurus in the same stroke. Also used to
	// never copy c_kwaqs_term at all (a separate incomplete-copy bug
	// found while fixing this).
	Target = Source;

	STRING Term;
	Target.GetTerm(&Term);
	REQUIRE(Term == "terrestrial");

	STRING CopiedKwaqs;
	Target.GetKWAQSTerm(&CopiedKwaqs);
	REQUIRE(CopiedKwaqs == "another kwaqs term");

	Target.CloseThesaurus();  // must be a safe no-op (Target's Thesaurus is nullptr post-assignment)
	Source.CloseThesaurus();  // must still correctly free Source's own real one
	SUCCEED();
}

TEST_CASE("SQUERY::OpenThesaurus does not leak when called twice", "[squery]") {
	// BUGFIX #4: OpenThesaurus() used to overwrite Thesaurus
	// unconditionally, leaking whatever it already pointed to.
	SQUERY Q;
	Q.OpenThesaurus("/tmp/isearch2_test_squery_nonexistent", "db1");
	Q.OpenThesaurus("/tmp/isearch2_test_squery_nonexistent", "db2");
	Q.CloseThesaurus();
	SUCCEED();
}

TEST_CASE("SQUERY::CloseThesaurus is safe to call twice", "[squery]") {
	// BUGFIX #3: CloseThesaurus() used to leave Thesaurus dangling
	// (freed but not reset to nullptr) instead of making a second call
	// a safe no-op.
	SQUERY Q;
	Q.OpenThesaurus("/tmp/isearch2_test_squery_nonexistent", "db");
	Q.CloseThesaurus();
	Q.CloseThesaurus();
	SUCCEED();
}

TEST_CASE("SQUERY's destructor frees an open Thesaurus without a matching CloseThesaurus", "[squery]") {
	// BUGFIX #2: ~SQUERY() used to be empty, leaking Thesaurus (and its
	// open file handles) for any SQUERY destroyed without an explicit
	// CloseThesaurus() call first.
	SQUERY Q;
	Q.OpenThesaurus("/tmp/isearch2_test_squery_nonexistent", "db");
	SUCCEED();
	// Q goes out of scope here without CloseThesaurus() ever being called.
}

namespace {

// A query in RPN order, with the field, * and weight of each term.
std::string Written(const SQUERY& Query) {
	OPSTACK Stack;
	Query.GetOpstack(&Stack);
	Stack.Reverse();
	std::string Text;
	POPOBJ Op;
	while (Stack >> Op) {
		if (!Text.empty())
			Text += ' ';
		if (Op->GetOpType() == TypeOperator) {
			const OPERATOR* Operator = (const OPERATOR*)Op;
			switch (Op->GetOperatorType()) {
			case OperatorOr: Text += Operator->IsSynonym() ? "syn" : "or"; break;
			case OperatorAnd: Text += "and"; break;
			case OperatorAndNot: Text += "andnot"; break;
			case OperatorNear: Text += "near/" + std::to_string(Operator->GetDistance()); break;
			}
		} else {
			STRING Term, Value;
			ATTRLIST Attributes;
			Op->GetTerm(&Term);
			Op->GetAttributes(&Attributes);
			if (Attributes.AttrGetFieldName(&Value))
				Text += std::string((const char*)Value) + "/";
			Text += "[" + std::string((const char*)Term) + "]";
			if (Attributes.AttrGetRightTruncation())
				Text += "*";
			if (Attributes.AttrGetTermWeight(&Value))
				Text += ":" + std::string((const char*)Value);
		}
		delete Op;
	}
	return Text;
}

std::string Expanded(const char* Rpn) {
	SQUERY Query;
	Query.SetRpnTerm(STRING(Rpn));
	Query.OpenThesaurus("/tmp", "isearch2_test_squery_syn");
	Query.ExpandQuery();
	return Written(Query);
}

}  // namespace

TEST_CASE("SQUERY::ExpandQuery keeps operators, phrases, fields and weights", "[squery]") {
	// BUGFIX #9: it made a plain list of words out of the query.
	const char* Source = "/tmp/isearch2_test_squery_syn.txt";
	FILE* fp = fopen(Source, "w");
	REQUIRE(fp != nullptr);
	fputs("car = automobile + motor car\ncat=feline\nmany=mani*\n", fp);
	fclose(fp);
	{
		THESAURUS Th(STRING(Source), STRING("/tmp"), STRING("isearch2_test_squery_syn"));
	}

	CHECK(Expanded("dog") == "[dog]");
	CHECK(Expanded("cat") == "[cat] [FELINE] syn");
	CHECK(Expanded("Feline") == "[Feline] [CAT] syn");
	CHECK(Expanded("dog car andnot") ==
	      "[dog] [car] [AUTOMOBILE] syn [MOTOR CAR] syn andnot");
	CHECK(Expanded("\"motor car\" dog and") ==
	      "[motor car] [CAR] syn [AUTOMOBILE] syn [dog] and");
	CHECK(Expanded("title/cat:3 dog or") == "TITLE/[cat]:3 TITLE/[FELINE]:3 syn [dog] or");
	CHECK(Expanded("dog title/cat or") == "[dog] TITLE/[cat] TITLE/[FELINE] syn or");
	CHECK(Expanded("cat*") == "[cat]*");
	CHECK(Expanded("many") == "[many] [MANI]* syn");
	CHECK(Expanded("cat dog near/3") == "[cat] [dog] near/3 [FELINE] [dog] near/3 syn");
	// Not a complete query. VIDB::CheckQuery() refuses it.
	CHECK(Expanded("cat or") == "[cat] or");
	CHECK(Expanded("dog cat") == "[dog] [cat] [FELINE] syn");

	remove(Source);
	remove("/tmp/isearch2_test_squery_syn.syn");
	remove("/tmp/isearch2_test_squery_syn.spx");
	remove("/tmp/isearch2_test_squery_syn.scx");
}
