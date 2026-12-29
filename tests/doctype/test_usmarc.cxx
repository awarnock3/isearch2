// Tests for doctype/usmarc.hxx / doctype/usmarc.cxx (class USMARC).
// Linked against the real implementation via TEST_ENGINE_DOCTYPE_SRCS
// in the top-level Makefile, not reimplemented here.
//
// USMARC's constructor forwards to DOCTYPE(DbParent), so the same
// minimal TESTIDBOBJ shape used by other doctype/ tests works here
// too, extended with a DocTypeAddRecord() override so
// ParseRecords()'s record-splitting can be observed.
//
// A minimal, hand-built, well-formed MARC record is used throughout:
// a 24-byte leader (record length "00053", base address "00037"), a
// single directory entry for field "245" (length 15, offset 0), the
// directory terminator (0x1e), the field's own bytes ("  " indicators,
// 0x1f + 'a' + "Test Title", 0x1e field terminator), and the record
// terminator (0x1d). Byte offsets were verified with a standalone
// script before being hard-coded here (see conversation notes) --
// tagPos=41, tagLength=10, so the subfield 'a' content occupies bytes
// [41, 50] inclusive ("Test Title").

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
#include "usmarc.hxx"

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

	explicit TempFile(const std::string& Contents) {
		char tmpl[] = "/tmp/isearch2_test_usmarc_XXXXXX";
		int fd = mkstemp(tmpl);
		write(fd, Contents.data(), Contents.size());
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

std::string ExtractField(const std::string& FileContents, FC& fc) {
	return FileContents.substr(fc.GetFieldStart(),
				    fc.GetFieldEnd() - fc.GetFieldStart() + 1);
}

bool FindField(DFT& dft, const char* Name, DF* Out) {
	INT total = dft.GetTotalEntries();
	for (INT i = 1; i <= total; i++) {
		DF df;
		dft.GetEntry(i, &df);
		STRING fieldName;
		df.GetFieldName(&fieldName);
		if (fieldName == Name) {
			*Out = df;
			return true;
		}
	}
	return false;
}

// One well-formed record: leader + one "245" directory entry (a title
// field, subfield 'a' = "Test Title") + field data. See the file
// header comment for the exact byte layout.
std::string MakeWellFormedRecord() {
	std::string leader = "00053" + std::string("0000000") + "00037" + std::string("0000000");
	std::string directory = "245" + std::string("0015") + std::string("00000");
	std::string dirterm(1, (char)0x1e);
	std::string fielddata = "  " + std::string(1, (char)0x1f) + "a" + "Test Title" + std::string(1, (char)0x1e);
	std::string recterm(1, (char)0x1d);
	return leader + directory + dirterm + fielddata + recterm;
}

}  // namespace

TEST_CASE("USMARC::ParseRecords splits a batch file at each record's own length prefix", "[usmarc]") {
	std::string record1 = MakeWellFormedRecord();
	std::string record2 = MakeWellFormedRecord();
	std::string content = record1 + record2;
	TempFile file(content);
	TESTIDBOBJ db;
	USMARC dt(&db);

	RECORD fileRecord;
	fileRecord.SetPathName(file.Dir);
	fileRecord.SetFileName(file.Base);

	dt.ParseRecords(fileRecord);

	REQUIRE(db.Records.size() == 2);
	REQUIRE(db.Records[0].first == 0);
	REQUIRE(db.Records[0].second == record1.size() - 1);
	REQUIRE(db.Records[1].first == record1.size());
	REQUIRE(db.Records[1].second == content.size() - 1);
}

TEST_CASE("USMARC::ParseFields indexes both the raw MARC tag and the friendly field name", "[usmarc]") {
	std::string content = MakeWellFormedRecord();
	TempFile file(content);
	TESTIDBOBJ db;
	USMARC dt(&db);

	RECORD record;
	record.SetPathName(file.Dir);
	record.SetFileName(file.Base);
	record.SetRecordStart(0);
	record.SetRecordEnd(0);  // 0 => ParseFields reads to EOF itself

	dt.ParseFields(&record);

	DFT dft;
	record.GetDft(&dft);
	DF rawDf;
	// DF::SetFieldName() (src/df.cxx) uppercases internally.
	REQUIRE(FindField(dft, "245", &rawDf));

	DF titleDf;
	REQUIRE(FindField(dft, "TITLE", &titleDf));

	// BUGFIX #7 (docs/BUG_CATALOG.md#doctypeusmarccxx): the
	// subfield-specific addSearchEntry() call used to store an
	// exclusive end (tagPos + tagLength), one byte past the real
	// content -- this field's stored span would have included the
	// 0x1e field-terminator byte right after "Test Title".
	FCT fct;
	titleDf.GetFct(&fct);
	FC fc;
	fct.GetEntry(1, &fc);
	REQUIRE(ExtractField(content, fc) == "Test Title");

	// RecBuffer/marcDir are globals ParseFields() left allocated for a
	// following ParseWords() call to free (see BUGFIX #3) -- clean up
	// explicitly here so this test doesn't leave a leak for whichever
	// test Catch2's randomized run order happens to execute last.
	GPTYPE gpBuffer[64];
	dt.ParseWords((CHR*)content.c_str(), (INT)content.size(), 0, gpBuffer, 64);
}

TEST_CASE("USMARC::ParseWords returns a sentinel instead of overflowing GpBuffer", "[usmarc]") {
	// BUGFIX #1 (docs/BUG_CATALOG.md#doctypeusmarccxx): GpLength was
	// never checked at all before writing to GpBuffer[GpListSize++] --
	// confirmed unused via -Wunused-parameter before the fix. "Test
	// Title" has two words; GpLength=1 forces an overflow on the
	// second. This also exercises BUGFIX #2 (the IsStopWord bound
	// fix) along the way, since IsStopWord() runs for every candidate
	// word found here.
	std::string content = MakeWellFormedRecord();
	TempFile file(content);
	TESTIDBOBJ db;
	USMARC dt(&db);

	RECORD record;
	record.SetPathName(file.Dir);
	record.SetFileName(file.Base);
	record.SetRecordStart(0);
	record.SetRecordEnd(0);
	dt.ParseFields(&record);  // Populates the global marcDir/RecBuffer.

	GPTYPE gpBuffer[1];
	GPTYPE result = dt.ParseWords((CHR*)content.c_str(), (INT)content.size(),
				       0, gpBuffer, 1);
	REQUIRE(result == (GPTYPE)-1);
}

TEST_CASE("USMARC::ParseFields does not leak RecBuffer/marcDir when called twice without an intervening ParseWords", "[usmarc]") {
	// BUGFIX #3 (docs/BUG_CATALOG.md#doctypeusmarccxx): RecBuffer and
	// marcDir are globals, reassigned on every ParseFields() call
	// without freeing whatever they held from a previous call --
	// exactly the scenario a multi-record batch file creates, since
	// ParseFields() runs once per record while ParseWords() (which
	// frees them) may not run again until much later, for a different
	// record.
	std::string content1 = MakeWellFormedRecord();
	std::string content2 = MakeWellFormedRecord();
	TempFile file1(content1);
	TempFile file2(content2);
	TESTIDBOBJ db;
	USMARC dt(&db);

	RECORD record1;
	record1.SetPathName(file1.Dir);
	record1.SetFileName(file1.Base);
	record1.SetRecordStart(0);
	record1.SetRecordEnd(0);
	dt.ParseFields(&record1);

	RECORD record2;
	record2.SetPathName(file2.Dir);
	record2.SetFileName(file2.Base);
	record2.SetRecordStart(0);
	record2.SetRecordEnd(0);
	dt.ParseFields(&record2);  // Must not leak the first call's buffers.

	// Clean up what the second call allocated so this test itself
	// doesn't leak (mirrors the normal ParseWords() cleanup step).
	GPTYPE gpBuffer[64];
	dt.ParseWords((CHR*)content2.c_str(), (INT)content2.size(), 0, gpBuffer, 64);

	SUCCEED();
}

TEST_CASE("USMARC::readFileContents (via ParseFields) does not crash or leak when the file can't be opened", "[usmarc]") {
	// BUGFIX #5 (docs/BUG_CATALOG.md#doctypeusmarccxx): `file` (a
	// NewCString() copy of the path, used only for perror()) was never
	// freed anywhere -- leaking on every single call, not just this
	// error path.
	TESTIDBOBJ db;
	USMARC dt(&db);

	RECORD record;
	record.SetPathName("/tmp/");
	record.SetFileName("isearch2_test_usmarc_does_not_exist");
	record.SetRecordStart(0);
	record.SetRecordEnd(0);

	dt.ParseFields(&record);  // Must not crash or leak.
	SUCCEED();
}

TEST_CASE("USMARC::ParseFields does not overrun the buffer on a field missing its end-of-field delimiter", "[usmarc]") {
	// BUGFIX #6 (docs/BUG_CATALOG.md#doctypeusmarccxx): findNextTag()'s
	// scan loops used to have no bound but END_OF_FIELD/
	// START_OF_SUBFIELD -- for a malformed record where a subfield's
	// content never hits either of those bytes, the scan ran straight
	// past the record terminator (0x1d, not itself a checked stop
	// byte) and into whatever memory follows the buffer's allocation.
	// This corrupts the well-formed record by overwriting its 0x1e
	// field terminator (the last content byte before the record
	// terminator) with an ordinary character, so findNextTag()'s
	// second scan (computing the subfield's tagLength) never finds a
	// real delimiter and must fall back to RecBuffer's own null
	// terminator instead.
	std::string content = MakeWellFormedRecord();
	content[content.size() - 2] = 'X';  // overwrite the 0x1e field terminator
	TempFile file(content);
	TESTIDBOBJ db;
	USMARC dt(&db);

	RECORD record;
	record.SetPathName(file.Dir);
	record.SetFileName(file.Base);
	record.SetRecordStart(0);
	record.SetRecordEnd(0);

	dt.ParseFields(&record);  // Must not crash (heap-buffer-overflow).

	// Clean up RecBuffer/marcDir explicitly (see the comment in the
	// "indexes both..." test above for why).
	GPTYPE gpBuffer[64];
	dt.ParseWords((CHR*)content.c_str(), (INT)content.size(), 0, gpBuffer, 64);
	SUCCEED();
}

namespace {

// A record with these fields, each a tag and its text without the terminator.
std::string MakeRecord(const std::vector<std::pair<std::string, std::string>>& Fields) {
	std::string directory, data;
	char number[16];
	for (const auto& field : Fields) {
		snprintf(number, sizeof(number), "%04d%05d", (int)field.second.size() + 1, (int)data.size());
		directory += field.first + number;
		data += field.second + '\x1e';
	}
	const int base = 24 + (int)directory.size() + 1;
	char leader[25];
	snprintf(leader, sizeof(leader), "%05dnam  22%05d a 4500", base + (int)data.size() + 1, base);
	return leader + directory + '\x1e' + data + '\x1d';
}

RECORD WholeFile(const TempFile& file, const std::string& content) {
	RECORD record;
	record.SetPathName(file.Dir);
	record.SetFileName(file.Base);
	record.SetRecordStart(0);
	record.SetRecordEnd(content.size() - 1);
	return record;
}

const std::string Title = "10\x1f" "aBirds :\x1f" "bhouse and garden /\x1f" "cJane.";

}  // namespace

TEST_CASE("USMARC::ParseFields does not believe wrong numbers in a record", "[usmarc]") {
	// BUGFIX #10: the address of the text, and the place and length of a field.
	const std::string good = MakeRecord({{"245", Title}});
	for (const auto& change : std::vector<std::pair<size_t, std::string>>{
	     {12, "99999"}, {12, "00000"}, {12, "00024"}, {12, "-0001"},
	     {27, "9999"}, {27, "0000"}, {27, "-001"}, {31, "99999"}, {31, "-9999"}, {31, "00040"}}) {
		std::string content = good;
		content.replace(change.first, change.second.size(), change.second);
		TempFile file(content);
		TESTIDBOBJ db;
		USMARC dt(&db);
		RECORD record = WholeFile(file, content);
		dt.ParseFields(&record);
		std::vector<CHR> text(content.begin(), content.end());
		text.push_back('\0');
		dt.ReplaceWithSpace(text.data(), (INT)content.size());
		GPTYPE words[100];
		REQUIRE(dt.ParseWords(text.data(), (INT)content.size(), 0, words, 100) <= 100);
	}
}

TEST_CASE("USMARC::ParseRecords takes what there is of a record that is cut off", "[usmarc]") {
	// BUGFIX #11
	const std::string one = MakeRecord({{"245", Title}});
	const std::string content = one + one.substr(0, one.size() - 10);
	TempFile file(content);
	TESTIDBOBJ db;
	USMARC dt(&db);
	dt.ParseRecords(WholeFile(file, content));
	REQUIRE(db.Records.size() == 2);
	REQUIRE(db.Records[1].second == content.size() - 1);
}

TEST_CASE("USMARC indexes the words of every subfield without its code", "[usmarc]") {
	// BUGFIX #12
	const std::string content = MakeRecord({{"001", "ocm1"}, {"245", Title}});
	TempFile file(content);
	TESTIDBOBJ db;
	USMARC dt(&db);
	RECORD record = WholeFile(file, content);
	dt.ParseFields(&record);
	std::vector<CHR> text(content.begin(), content.end());
	text.push_back('\0');
	dt.ReplaceWithSpace(text.data(), (INT)content.size());
	GPTYPE gps[100];
	const GPTYPE count = dt.ParseWords(text.data(), (INT)content.size(), 0, gps, 100);
	std::string words;
	for (GPTYPE i = 0; i < count; i++)
		for (const char* p = text.data() + gps[i]; ; p++) {
			words += isalnum((unsigned char)*p) ? *p : ' ';
			if (!isalnum((unsigned char)*p)) break;
		}
	REQUIRE(words == "ocm1 birds house and garden jane ");
}

TEST_CASE("USMARC makes fields of the later subfields too", "[usmarc]") {
	// BUGFIX #13: title is $a and $b, and used to be $a only.
	const std::string content = MakeRecord({{"100", "1 \x1f" "aDoe, Jane"}, {"245", Title}});
	TempFile file(content);
	TESTIDBOBJ db;
	USMARC dt(&db);
	RECORD record = WholeFile(file, content);
	dt.ParseFields(&record);
	DFT dft;
	record.GetDft(&dft);
	std::string titles, authors;
	for (INT i = 1; i <= dft.GetTotalEntries(); i++) {
		DF df;
		dft.GetEntry(i, &df);
		STRING name;
		df.GetFieldName(&name);
		FCT fct;
		df.GetFct(&fct);
		for (INT j = 1; j <= fct.GetTotalEntries(); j++) {
			FC fc;
			fct.GetEntry(j, &fc);
			if (name.CaseEquals("title")) titles += ExtractField(content, fc) + "|";
			if (name.CaseEquals("author")) authors += ExtractField(content, fc) + "|";
		}
	}
	REQUIRE(titles == "Birds :|house and garden /|");
	REQUIRE(authors == "Doe, Jane|");
}

namespace {
/// A record's text after FindEscapes(), as the FTS5 engine gets it. Leader9 is
/// what the record says about its characters.
std::string Letters(const char Leader9, const std::string& Text) {
	TESTIDBOBJ db;
	USMARC um(&db);
	const std::string Whole = std::string("000000000") + Leader9 + "00000000000000" + Text;
	std::vector<TEXTESCAPE> Escapes;
	um.FindEscapes(Whole.data(), (INT)Whole.size(), &Escapes);
	std::string Result;
	size_t Next = 24;
	for (const TEXTESCAPE& Escape : Escapes) {
		Result.append(Whole, Next, (size_t)Escape.Start - Next);
		Result += Escape.Text;
		Next = (size_t)(Escape.Start + Escape.Length);
	}
	return Result + Whole.substr(Next);
}
}  // namespace

TEST_CASE("USMARC::FindEscapes reads MARC-8, where the accent comes first", "[usmarc]") {
	// BUGFIX #14: "Biblioth\xE1eque" was taken for ISO 8859-1.
	CHECK(Letters(' ', "Biblioth\xE1" "eque du Mus\xE2" "eon") == "Biblioth\xC3\xA8que du Mus\xC3\xA9on");
	CHECK(Letters(' ', "G\xE8" "odel, \xA1\xE2" "od\xE2z, fa\xF0" "cade") ==
	      "G\xC3\xB6" "del, \xC5\x81\xC3\xB3" "d\xC5\xBA, fa\xC3\xA7" "ade");
	// Signs that nobody types, and accents that Unicode has no letter for.
	CHECK(Letters(' ', "Gogol\xA7, \xEBi\xEC" "a, Qur\xAE\xE5" "an") == "Gogol, ia, Qur\xC4\x81n");
	CHECK(Letters(' ', "\xE1") == "\xE1");
	CHECK(Letters(' ', "") == "");
	CHECK(Letters(' ', "Plain") == "Plain");
}

TEST_CASE("USMARC::FindEscapes leaves UTF-8 and ISO 8859-1 alone", "[usmarc]") {
	CHECK(Letters('a', "Biblioth\xE1" "eque") == "Biblioth\xE1" "eque");
	CHECK(Letters(' ', "Biblioth\xC3\xA8que") == "Biblioth\xC3\xA8que");
	const std::string Latin = "\xC9" "t\xE9 pr\xE9" "par\xE9, bient\xF4t \xE0 No\xEBl";
	CHECK(Letters(' ', Latin) == Latin);
}
