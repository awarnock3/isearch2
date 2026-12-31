// Tests for Isearch-cgi/cgi-util.hxx / Isearch-cgi/cgi-util.cxx
// (class CGIAPP and the plustospace/unescape_url/escape_url/
// spacetoplus/x2c helpers). Linked against the real implementation via
// TEST_ENGINE_CGI_SRCS in the top-level Makefile, not reimplemented
// here.
//
// CGIAPP::GetInput() (called from the constructor) reads directly from
// getenv() and cin -- real process/global state, not anything
// injectable through the constructor -- so these tests set the
// relevant environment variables with setenv() and, for POST, swap
// cin's streambuf, before constructing a CGIAPP. This means these
// tests are NOT safe to run in parallel with each other if this
// binary is ever split up; Catch2 runs them serially by default.
//
// CGIAPP::GetInput() calls exit(1) if REQUEST_METHOD isn't set to
// exactly "GET" or "POST", so every test case sets it first.

#include "catch_amalgamated.hpp"

#include "gdt.h"
#include "defs.hxx"
#include "string.hxx"
#include "cgi-util.hxx"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <iostream>
#include <string>

namespace {

// RAII helper: swaps cin's streambuf to read from a string, restoring
// the original on destruction. It also clears CONTENT_LENGTH: Catch2 runs
// the tests in random order, and a later POST test in another file would
// otherwise wait for that many bytes from the real stdin, which hung
// "make tests" at a terminal.
struct StdinRedirect {
	std::istringstream stream;
	std::streambuf* saved;
	explicit StdinRedirect(const std::string& body)
	    : stream(body), saved(std::cin.rdbuf(stream.rdbuf())) {}
	~StdinRedirect() {
		std::cin.rdbuf(saved);
		unsetenv("CONTENT_LENGTH");
	}
};

}  // namespace

TEST_CASE("CGIAPP parses a normal GET query string", "[cgi-util]") {
	setenv("REQUEST_METHOD", "GET", 1);
	setenv("QUERY_STRING", "a=1&b=hello+world", 1);
	CGIAPP app;
	REQUIRE(STRING(app.GetValueByName("a")) == "1");
	REQUIRE(STRING(app.GetValueByName("b")) == "hello world");
	REQUIRE(app.GetValueByName("nonexistent") == nullptr);
}

TEST_CASE("CGIAPP handles a GET request with no QUERY_STRING at all", "[cgi-util]") {
	// BUGFIX #3 (see docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx): query
	// used to be pointed at a string literal "" in this case, and
	// unescape_url()/plustospace() write through their argument
	// unconditionally -- a write to read-only memory that crashed
	// (SEGV) on a typical modern OS. Confirmed with a standalone ASan
	// repro before fixing. This test just needs to construct a CGIAPP
	// without crashing; make tests-asan is what actually verifies the
	// fix, same as the repro did.
	setenv("REQUEST_METHOD", "GET", 1);
	unsetenv("QUERY_STRING");
	CGIAPP app;
	REQUIRE(app.GetValueByName("anything") == nullptr);
}

TEST_CASE("CGIAPP reads a long GET field completely", "[cgi-util]") {
	// BUGFIX #2: the GET-branch copy loops had no bound on the write
	// index at all -- QUERY_STRING is fully attacker-controlled with no
	// length limit. Confirmed a real stack-buffer-overflow with a
	// standalone ASan repro (a 400-byte field name) before fixing.
	// BUGFIX #10: later, it was cut after 255 bytes without a message.
	setenv("REQUEST_METHOD", "GET", 1);
	std::string longName(400, 'A');
	std::string qs = longName + "=x";
	setenv("QUERY_STRING", qs.c_str(), 1);
	CGIAPP app;
	REQUIRE(STRING(app.GetValueByName(longName.c_str())) == "x");

	std::string words;
	for (int x = 0; x < 100; x++) words += "word" + std::to_string(x) + "+";
	setenv("QUERY_STRING", ("q=" + words + "end&b=2").c_str(), 1);
	CGIAPP query;
	std::replace(words.begin(), words.end(), '+', ' ');
	REQUIRE(std::string(query.GetValueByName("q")) == words + "end");
	REQUIRE(STRING(query.GetValueByName("b")) == "2");
}

TEST_CASE("CGIAPP parses a normal POST body", "[cgi-util]") {
	setenv("REQUEST_METHOD", "POST", 1);
	std::string body = "a=1&b=hello+world";
	setenv("CONTENT_LENGTH", std::to_string(body.size()).c_str(), 1);
	StdinRedirect redirect(body);
	CGIAPP app;
	REQUIRE(STRING(app.GetValueByName("a")) == "1");
	REQUIRE(STRING(app.GetValueByName("b")) == "hello world");
}

TEST_CASE("CGIAPP reads a long POST field with no '&' completely", "[cgi-util]") {
	// BUGFIX #1: this told getline the buffer was ContentLen+1 bytes
	// (attacker-controlled via Content-Length) when the real buffer is
	// a fixed 256-byte stack array. Confirmed a real stack-buffer-
	// overflow with a standalone ASan repro (a 400-byte POST body, no
	// '&') before fixing.
	setenv("REQUEST_METHOD", "POST", 1);
	std::string body = "a=" + std::string(400, 'B');
	setenv("CONTENT_LENGTH", std::to_string(body.size()).c_str(), 1);
	StdinRedirect redirect(body);
	CGIAPP app;
	std::string value = app.GetValueByName("a") ? app.GetValueByName("a") : "";
	REQUIRE(value == std::string(400, 'B'));
}

TEST_CASE("CGIAPP stops reading a POST body at CONTENT_LENGTH", "[cgi-util]") {
	// BUGFIX #4: the last field was read up to end of file, so the program
	// hung if the web server kept stdin open.
	setenv("REQUEST_METHOD", "POST", 1);
	std::string body = "a=1&b=2";
	setenv("CONTENT_LENGTH", std::to_string(body.size()).c_str(), 1);
	StdinRedirect redirect(body + "NOT PART OF THE BODY");
	CGIAPP app;
	REQUIRE(STRING(app.GetValueByName("a")) == "1");
	REQUIRE(STRING(app.GetValueByName("b")) == "2");
	REQUIRE(std::cin.peek() == 'N');
}

TEST_CASE("CGIAPP keeps an encoded & or = inside its value", "[cgi-util]") {
	// BUGFIX #5: a GET query was decoded before it was split into fields,
	// so "term=AT%26T" searched for "AT".
	const std::string form = "term=AT%26T&expr=a%3Db&next=100%2525";
	SECTION("GET") {
		setenv("REQUEST_METHOD", "GET", 1);
		setenv("QUERY_STRING", form.c_str(), 1);
		CGIAPP app;
		REQUIRE(STRING(app.GetValueByName("term")) == "AT&T");
		REQUIRE(STRING(app.GetValueByName("expr")) == "a=b");
		REQUIRE(STRING(app.GetValueByName("next")) == "100%25");
	}
	SECTION("POST") {
		setenv("REQUEST_METHOD", "POST", 1);
		setenv("CONTENT_LENGTH", std::to_string(form.size()).c_str(), 1);
		StdinRedirect redirect(form);
		CGIAPP app;
		REQUIRE(STRING(app.GetValueByName("term")) == "AT&T");
		REQUIRE(STRING(app.GetValueByName("expr")) == "a=b");
		REQUIRE(STRING(app.GetValueByName("next")) == "100%25");
	}
}

TEST_CASE("CGIAPP::GetValueByName rejects a null or empty field name", "[cgi-util]") {
	setenv("REQUEST_METHOD", "GET", 1);
	setenv("QUERY_STRING", "a=1", 1);
	CGIAPP app;
	REQUIRE(app.GetValueByName(nullptr) == nullptr);
	REQUIRE(app.GetValueByName("") == nullptr);
}

TEST_CASE("unescape_url decodes %XX escapes in place", "[cgi-util]") {
	char buf[] = "hello%20world%21";
	unescape_url(buf);
	REQUIRE(STRING(buf) == "hello world!");
}

TEST_CASE("unescape_url leaves a trailing incomplete escape alone", "[cgi-util]") {
	char buf[] = "abc%2";
	unescape_url(buf);
	REQUIRE(STRING(buf) == "abc%2");
}

TEST_CASE("plustospace and spacetoplus are inverses over +/space", "[cgi-util]") {
	char buf[] = "a+b+c";
	plustospace(buf);
	REQUIRE(STRING(buf) == "a b c");
	spacetoplus(buf);
	REQUIRE(STRING(buf) == "a+b+c");
}

TEST_CASE("x2c converts a two-hex-digit escape to its byte value", "[cgi-util]") {
	char hex1[] = "41";  // 'A'
	REQUIRE(x2c(hex1) == 'A');
	char hex2[] = "2f";  // '/' (lowercase hex digits)
	REQUIRE(x2c(hex2) == '/');
}

TEST_CASE("ExtractPathParam extracts segments by index", "[cgi-util]") {
	REQUIRE(ExtractPathParam("/mydb/search", 0) == "mydb");
	REQUIRE(ExtractPathParam("/mydb/search", 1) == "search");
	REQUIRE(ExtractPathParam("/mydb/search/extra", 2) == "extra");
}

TEST_CASE("ExtractPathParam returns empty for an out-of-range index", "[cgi-util]") {
	REQUIRE(ExtractPathParam("/mydb/search", 5).GetLength() == 0);
}

TEST_CASE("ExtractPathParam returns empty for a null or empty pathInfo", "[cgi-util]") {
	REQUIRE(ExtractPathParam(nullptr, 0).GetLength() == 0);
	REQUIRE(ExtractPathParam("", 0).GetLength() == 0);
	REQUIRE(ExtractPathParam("/", 0).GetLength() == 0);
}

TEST_CASE("ExtractPathParam works without a leading slash", "[cgi-util]") {
	REQUIRE(ExtractPathParam("mydb/search", 0) == "mydb");
	REQUIRE(ExtractPathParam("mydb/search", 1) == "search");
}

TEST_CASE("ExtractPathParam returns empty for a negative index", "[cgi-util]") {
	REQUIRE(ExtractPathParam("/mydb/search", -1).GetLength() == 0);
}

TEST_CASE("CGIAPP::GetName and GetValue give nullptr after the last field", "[cgi-util]") {
	// BUGFIX #6: with as many fields as fit, a loop up to nullptr went on
	// past the end of the arrays.
	std::string query;
	for (int i = 0; i < CGI_MAXENTRIES + 20; i++)
		query += "a=1&";
	setenv("REQUEST_METHOD", "GET", 1);
	setenv("QUERY_STRING", query.c_str(), 1);
	CGIAPP cgi;
	REQUIRE(cgi.GetName(CGI_MAXENTRIES - 1) != nullptr);
	REQUIRE(cgi.GetName(CGI_MAXENTRIES) == nullptr);
	REQUIRE(cgi.GetValue(CGI_MAXENTRIES) == nullptr);
	REQUIRE(cgi.GetName(-1) == nullptr);
}

TEST_CASE("ReadRequestBody checks the length of the body", "[cgi-util]") {
	// BUGFIX #9: it read any number of bytes.
	setenv("ISEARCH_MAX_BODY", "10", 1);
	struct { const char *length, *body; INT status; const char *result; } cases[] = {
		{ "10", "0123456789", 0, "0123456789" },
		{ "3", "0123456789", 0, "012" },
		{ "0", "0123456789", 0, "" },
		{ "11", "0123456789a", 413, "" },
		{ "99999999999999999999999999", "", 413, "" },
		{ "10", "012345678", 400, "012345678" },
		{ "-1", "0123", 400, "" },
		{ "3x", "0123", 400, "" },
		{ "", "0123456789", 0, "0123456789" },
		{ "", "0123456789a", 413, "" }
	};
	for (const auto& entry : cases) {
		CAPTURE(entry.length, entry.body);
		StdinRedirect in(entry.body);
		setenv("CONTENT_LENGTH", entry.length, 1);
		std::string body;
		STRING error;
		CHECK(ReadRequestBody(&body, &error) == entry.status);
		CHECK(body == entry.result);
		CHECK((error.GetLength() > 0) == (entry.status != 0));
	}
	unsetenv("ISEARCH_MAX_BODY");
	// The default is 1 MB.
	StdinRedirect in(std::string(1048577, 'a'));
	std::string body;
	STRING error;
	CHECK(ReadRequestBody(&body, &error) == 413);
}

TEST_CASE("UrlEncode keeps separators in a value apart from those of the URL", "[cgi-util]") {
	REQUIRE(UrlEncode("AT&T a=b \"x/y\"") == "AT%26T+a%3Db+%22x%2Fy%22");
	REQUIRE(UrlEncode("") == "");
}

TEST_CASE("UrlOfFile gives a URL only for files in DOCUMENT_ROOT", "[cgi-util]") {
	// BUGFIX #7: the folder was looked for anywhere in the name.
	setenv("DOCUMENT_ROOT", "/no/www", 1);
	REQUIRE(std::string(UrlOfFile("/no/www/docs/a.html")) == "/docs/a.html");
	REQUIRE(UrlOfFile("/no/www2/a.html") == nullptr);
	REQUIRE(UrlOfFile("/backup/no/www/a.html") == nullptr);
	REQUIRE(UrlOfFile(nullptr) == nullptr);
	setenv("DOCUMENT_ROOT", "/no/www/", 1);
	REQUIRE(std::string(UrlOfFile("/no/www/a.html")) == "/a.html");
	setenv("DOCUMENT_ROOT", "/", 1);
	REQUIRE(std::string(UrlOfFile("/no/www/a.html")) == "/no/www/a.html");
	setenv("DOCUMENT_ROOT", "", 1);
	REQUIRE(UrlOfFile("/no/www/a.html") == nullptr);
	unsetenv("DOCUMENT_ROOT");
	REQUIRE(UrlOfFile("/no/www/a.html") == nullptr);
}
