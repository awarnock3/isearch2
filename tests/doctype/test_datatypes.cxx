// Tests for the document types for data: CSV, JSON and JSONL, and what they
// share (doctype/fielddoc.cxx). Linked against the real implementation via
// TEST_ENGINE_DOCTYPE_SRCS in the top-level Makefile.

#include "catch_amalgamated.hpp"

#include "isearch.hxx"
#include "result.hxx"
#include "idbobj.hxx"
#include "csv.hxx"
#include "json.hxx"
#include "jsonl.hxx"

#include <cstdio>
#include <string>
#include <vector>
#include <unistd.h>

namespace {

class TESTIDBOBJ : public IDBOBJ {
public:
	std::vector<RECORD> Records;
	std::vector<std::string> Fields;
	STRLIST Options;
	INT OldFields = 0;

	void DfdtAddEntry(const DFD& Dfd) override {
		STRING Name;
		Dfd.GetFieldName(&Name);
		Fields.push_back((const CHR*)Name);
	}
	INT DfdtGetTotalEntries() const override { return OldFields + (INT)Fields.size(); }
	void GetDocTypeOptions(STRLIST* Buffer) const override { *Buffer = Options; }
	INT IsStopWord(CHR*, INT) const override { return 0; }
	GPTYPE ParseWords(const STRING&, CHR*, INT, INT, GPTYPE*, INT) override { return 0; }
	void DocTypeAddRecord(const RECORD& Record) override { Records.push_back(Record); }
};

// A file, and the records that a document type finds in it.
template <class TYPE> struct SAMPLE {
	std::string Text, Path;
	TESTIDBOBJ Db;
	TYPE Type;

	explicit SAMPLE(const std::string& NewText, const char* Option = nullptr)
		: Text(NewText), Type(&Db) {
		char Name[] = "/tmp/isearch2_test_data_XXXXXX";
		const int fd = mkstemp(Name);
		REQUIRE(write(fd, Text.data(), Text.size()) == (ssize_t)Text.size());
		close(fd);
		Path = Name;
		if (Option) Db.Options.AddEntry(STRING(Option));
		RECORD File;
		File.SetPathName(STRING("/tmp/"));
		File.SetFileName(STRING(Name + 5));
		Type.ParseRecords(File);
	}
	~SAMPLE() { remove(Path.c_str()); }

	size_t Count() const { return Db.Records.size(); }
	// The bytes of a record.
	std::string Record(const size_t i) const {
		const RECORD& R = Db.Records.at(i);
		return Text.substr(R.GetRecordStart(), R.GetRecordEnd() - R.GetRecordStart() + 1);
	}
	std::string Show(const size_t i, const char* Element, const char* Syntax = nullptr) {
		RESULT Result;
		const RECORD& R = Db.Records.at(i);
		STRING S, Out;
		R.GetPathName(&S); Result.SetPathName(S);
		R.GetFileName(&S); Result.SetFileName(S);
		Result.SetRecordStart(R.GetRecordStart());
		Result.SetRecordEnd(R.GetRecordEnd());
		if (Syntax) Type.Present(Result, STRING(Element), STRING(Syntax), &Out);
		else Type.Present(Result, STRING(Element), &Out);
		return (const CHR*)Out;
	}
	// The fields of a record as "NAME=bytes in the file;".
	std::string Fields(const size_t i) {
		RECORD R = Db.Records.at(i);
		Type.ParseFields(&R);
		DFT Dft;
		R.GetDft(&Dft);
		std::string Result;
		for (INT x = 1; x <= Dft.GetTotalEntries(); x++) {
			DF Df; FCT Fct; FC Fc; STRING Name;
			Dft.GetEntry(x, &Df);
			Df.GetFieldName(&Name);
			Df.GetFct(&Fct);
			REQUIRE(Fct.GetTotalEntries() == 1);
			Fct.GetEntry(1, &Fc);
			Result += std::string((const CHR*)Name) + "=" +
				Record(i).substr(Fc.GetFieldStart(), Fc.GetFieldEnd() - Fc.GetFieldStart() + 1) + ";";
		}
		return Result;
	}
};

std::string Cleaned(JSON& Type, std::string Text) {
	const INT Length = (INT)Text.size();
	Text += '\0';
	Type.ReplaceWithSpace(&Text[0], Length);
	Text.resize(Length);
	return Text;
}

}  // namespace


TEST_CASE("CSV makes a record of each row and a field of each column", "[csv]") {
	SAMPLE<CSV> s("Name,Home Town\nAnna,Chur\n\nBob,\"Bern, Switzerland\"\n");
	REQUIRE(s.Count() == 2);
	REQUIRE(s.Record(0) == "Anna,Chur");
	REQUIRE(s.Fields(0) == "NAME=Anna;HOME_TOWN=Chur;");
	REQUIRE(s.Fields(1) == "NAME=Bob;HOME_TOWN=Bern, Switzerland;");
	REQUIRE(s.Show(1, "home_town") == "Bern, Switzerland");
	REQUIRE(s.Show(1, "B") == "Bob");
	REQUIRE(s.Show(1, "S") == "NAME: Bob\nHOME_TOWN: Bern, Switzerland\n");
	REQUIRE(s.Show(1, "F") == "Bob,\"Bern, Switzerland\"");
}

TEST_CASE("CSV reads quotes, line ends in values and Windows line ends", "[csv]") {
	SAMPLE<CSV> s("\xEF\xBB\xBF" "a;b\r\n\"one\r\ntwo\";\"say \"\"hi\"\"\"\r\nx;y");
	REQUIRE(s.Count() == 2);
	REQUIRE(s.Show(0, "a") == "one\r\ntwo");
	REQUIRE(s.Show(0, "b") == "say \"hi\"");
	REQUIRE(s.Record(1) == "x;y");
	// Without a title, the row.
	REQUIRE(s.Show(1, "B") == "x, y");
}

TEST_CASE("CSV finds the separator in the first row, or takes the option", "[csv]") {
	REQUIRE(SAMPLE<CSV>("a\tb\n1,5\t2\n").Fields(0) == "A=1,5;B=2;");
	REQUIRE(SAMPLE<CSV>("a;b\n1,5;2\n").Fields(0) == "A=1,5;B=2;");
	REQUIRE(SAMPLE<CSV>("a|b\n1,5|2\n").Fields(0) == "A=1,5;B=2;");
	REQUIRE(SAMPLE<CSV>("\"x;y;z\",b\n1;5,2\n").Fields(0) == "X_Y_Z=1;5;B=2;");
	REQUIRE(SAMPLE<CSV>("sep=;\na,b;c\n1;2\n").Fields(0) == "A_B=1;C=2;");
	REQUIRE(SAMPLE<CSV>("a,b;c\n1,2;3\n", "delimiter=semicolon").Fields(0) == "A_B=1,2;C=3;");
	REQUIRE(SAMPLE<CSV>("a#b\n1#2\n", "delimiter=#").Fields(0) == "A=1;B=2;");
}

TEST_CASE("CSV numbers the columns that have no name", "[csv]") {
	SAMPLE<CSV> s("1,2\n3,4\n", "header=no");
	REQUIRE(s.Count() == 2);
	REQUIRE(s.Fields(0) == "COLUMN1=1;COLUMN2=2;");
	REQUIRE(SAMPLE<CSV>("a,\n1,2,3\n").Fields(0) == "A=1;COLUMN2=2;COLUMN3=3;");
}

TEST_CASE("CSV does not take the rest of the file for one value if a quote is missing", "[csv]") {
	SAMPLE<CSV> s("a,b\n1,\"two\n3,four\n5,six\n");
	REQUIRE(s.Count() == 3);
	REQUIRE(s.Record(1) == "3,four");
	REQUIRE(s.Show(0, "b") == "two");
	REQUIRE(s.Show(2, "b") == "six");
}

TEST_CASE("CSV gives no records for an empty file, a header alone or UTF-16", "[csv]") {
	REQUIRE(SAMPLE<CSV>("").Count() == 0);
	REQUIRE(SAMPLE<CSV>("a,b\n").Count() == 0);
	REQUIRE(SAMPLE<CSV>(std::string("\xFF\xFE" "a\0,\0b\0\n\0", 10)).Count() == 0);
}

TEST_CASE("Field names keep letters and digits, whatever the encoding", "[csv]") {
	REQUIRE(SAMPLE<CSV>("  Pr\xC3\xA9nom (1) / \xE2\x82\xAC,x\n1,2\n").Fields(0) == "PR\xC3\xA9NOM_1=1;X=2;");
	REQUIRE(SAMPLE<CSV>("Pr\xE9nom,x\n1,2\n").Fields(0) == "PR\xC3\xA9NOM=1;X=2;");
	REQUIRE(SAMPLE<CSV>("()\n1\n").Fields(0) == "_=1;");
}

TEST_CASE("More fields than the database can have are left out", "[csv]") {
	SAMPLE<CSV> s("a,b,c\n1,2,3\n");
	s.Db.OldFields = 997;
	REQUIRE(s.Fields(0) == "A=1;B=2;");
}

TEST_CASE("JSON makes a record of each part of a list", "[json]") {
	SAMPLE<JSON> s("[ {\"a\": 1},\n {\"a\": \"]\\\"[\"} , 3, \"x\", [4, 5] ]\n");
	REQUIRE(s.Count() == 5);
	REQUIRE(s.Record(0) == "{\"a\": 1}");
	REQUIRE(s.Record(1) == "{\"a\": \"]\\\"[\"}");
	REQUIRE(s.Fields(2) == "VALUE=3;");
	REQUIRE(s.Fields(3) == "VALUE=x;");
	REQUIRE(s.Fields(4) == "VALUE=4;VALUE=5;");
}

TEST_CASE("JSON makes one record of an object, and several of several", "[json]") {
	REQUIRE(SAMPLE<JSON>("{\"a\": [1, 2]}\n").Count() == 1);
	REQUIRE(SAMPLE<JSON>("{\"a\": 1}\n{\n \"a\": 2\n}\n").Count() == 2);
	REQUIRE(SAMPLE<JSON>("").Count() == 0);
	REQUIRE(SAMPLE<JSON>("[]").Count() == 0);
}

TEST_CASE("JSON finds a list inside the file with the option records", "[json]") {
	const std::string Text = "{\"n\":{\"docs\":[0]},\"r\":{\"x\":\"}\",\"docs\":[{\"a\":1},{\"a\":2}]},\"z\":[3]}";
	SAMPLE<JSON> s(Text, "records=r.docs");
	REQUIRE(s.Count() == 2);
	REQUIRE(s.Record(1) == "{\"a\":2}");
	// Not there: as without the option.
	REQUIRE(SAMPLE<JSON>(Text, "records=r.nothing").Count() == 1);
	REQUIRE(SAMPLE<JSON>(Text, "records=r.x").Count() == 1);
}

TEST_CASE("JSON names fields after the objects they are in", "[json]") {
	SAMPLE<JSON> s("{\"book\":{\"title\":\"T\",\"by\":[{\"name\":\"A\"},{\"name\":\"B\"}]},\"tags\":[\"x\",\"y\"],\"n\":null,\"e\":\"\"}");
	REQUIRE(s.Fields(0) ==
		"BOOK={\"title\":\"T\",\"by\":[{\"name\":\"A\"},{\"name\":\"B\"}]};BOOK.TITLE=T;"
		"BOOK.BY={\"name\":\"A\"};BOOK.BY.NAME=A;BOOK.BY={\"name\":\"B\"};BOOK.BY.NAME=B;"
		"TAGS=x;TAGS=y;");
	REQUIRE(s.Show(0, "B") == "T");
	REQUIRE(s.Show(0, "book.by.name") == "A|B");
	REQUIRE(s.Show(0, "S") == "BOOK.TITLE: T\nBOOK.BY.NAME: A\nBOOK.BY.NAME: B\nTAGS: x\nTAGS: y\n");
	REQUIRE(s.Db.Fields.size() == 5);
}

TEST_CASE("JSON shows what its codes stand for", "[json]") {
	SAMPLE<JSON> s("{\"title\":\"caf\\u00e9 \\\"x\\\"\\n\\ud83d\\ude00 <b>\\/\\\\\"}");
	REQUIRE(s.Show(0, "title") == "caf\xC3\xA9 \"x\"\n\xF0\x9F\x98\x80 <b>/\\");
	REQUIRE(s.Show(0, "B") == "caf\xC3\xA9 \"x\" \xF0\x9F\x98\x80 <b>/\\");
	REQUIRE(s.Show(0, "title", HtmlRecordSyntax) == "caf\xC3\xA9 \"x\"\n\xF0\x9F\x98\x80 &lt;b&gt;/\\");
}

TEST_CASE("The brief record of JSON is a title, or a text of several words", "[json]") {
	REQUIRE(SAMPLE<JSON>("{\"id\":\"x7\",\"text\":\"two words\"}").Show(0, "B") == "two words");
	REQUIRE(SAMPLE<JSON>("{\"id\":7,\"text\":\"word\"}").Show(0, "B") == "word");
	REQUIRE(SAMPLE<JSON>("{\"a\":\"two words\",\"name\":\"N\"}").Show(0, "B") == "N");
	const std::string Long(300, 'x');
	REQUIRE(SAMPLE<JSON>("{\"title\":\"" + Long + "\"}").Show(0, "B") == std::string(100, 'x') + "...");
}

TEST_CASE("JSON takes names, null and codes out of the text to index", "[json]") {
	TESTIDBOBJ Db;
	JSON Type(&Db);
	REQUIRE(Cleaned(Type, "{\"ab\":\"Cd\\nef\\u00e9g\",\"h\":null,\"i\":true}") ==
		"       cd  ef      g               true ");
	// From a mistake on, everything stays.
	REQUIRE(Cleaned(Type, "{\"ab\":1 \"cd\":2}") == "      1  cd  2 ");
}

TEST_CASE("JSON finds the letters that are written as codes", "[json]") {
	TESTIDBOBJ Db;
	JSON Type(&Db);
	const std::string Text = "{\"\\u0041\":\"\\n\\u00e9\\\\u00e9\\ud83d\\ude00\\ud83d\"}";
	std::vector<TEXTESCAPE> Escapes;
	Type.FindEscapes(Text.data(), (INT)Text.size(), &Escapes);
	REQUIRE(Escapes.size() == 2);
	REQUIRE(Text.substr(Escapes[0].Start, Escapes[0].Length) == "\\u00e9");
	REQUIRE(Escapes[0].Text == "\xC3\xA9");
	REQUIRE(Text.substr(Escapes[1].Start, Escapes[1].Length) == "\\ud83d\\ude00");
}

TEST_CASE("JSON keeps what it can of a damaged file", "[json]") {
	SAMPLE<JSON> s("[{\"a\":\"one\"},{\"a\":\"two\",\"b\":{\"c\":\"three\", four}");
	REQUIRE(s.Count() == 2);
	REQUIRE(s.Fields(1) == "A=two;B={\"c\":\"three\", ;B.C=three;");
	// Any depth of brackets.
	SAMPLE<JSON> Deep(std::string(200000, '[') + std::string(200000, ']'));
	REQUIRE(Deep.Count() == 1);
	SAMPLE<JSON> Deeper("{\"a\":" + std::string(200000, '[') + "1" + std::string(200000, ']') + "}");
	REQUIRE(Deeper.Fields(0) == "A=1;");
}

TEST_CASE("JSON reads 1000 groups inside one another", "[json]") {
	// BUGFIX #1 (docs/BUG_CATALOG.md#doctypejsoncxx): 16000 needed 1 GB.
	const auto Groups = [](const int Depth) {
		std::string Text = "{\"n\":7";
		for (int x = 1; x < Depth; x++) Text += ",\"a\":{\"b\":1";
		return Text + std::string(Depth, '}');
	};
	SAMPLE<JSON> Good(Groups(1000));
	REQUIRE(Good.Fields(0).substr(0, 6) == "N=7;A=");
	REQUIRE(Good.Fields(0).size() < 10000000);
	SAMPLE<JSON> Bad(Groups(1001));
	REQUIRE(Bad.Count() == 1);
	REQUIRE(Bad.Fields(0).substr(0, 4) == "N=7;");
}

TEST_CASE("JSONL makes a record of each line, whatever is on the others", "[jsonl]") {
	SAMPLE<JSONL> s("\xEF\xBB\xBF{\"a\":\"one\"}\r\n\n  {\"a\":\"two\"\n{\"a\":\"three\"}  \n\t\n{\"a\":4}");
	REQUIRE(s.Count() == 4);
	REQUIRE(s.Record(0) == "{\"a\":\"one\"}");
	REQUIRE(s.Fields(1) == "A=two;");
	REQUIRE(s.Record(2) == "{\"a\":\"three\"}");
	REQUIRE(s.Fields(3) == "A=4;");
}

TEST_CASE("CSV reads quotes that were not doubled", "[csv]") {
	// As in the tables of the U.S. Government Publishing Office.
	const char* Rows =
		"t,n\n"
		"\"\"Hole\" of government : more /\",1\n"
		"\"Censor speech \"at scale\" and, then, more\",2\n"
		"\"Division G, \"Tax credits for leave,\" of H.R. 6201, the \"Act\" /\",3\n"
		"\"say \"\"hi\"\", or\",4\n"
		"\"one\" ,5\n"
		"\"one\"x,\"6\"\n"
		"\"\",7\n";
	SAMPLE<CSV> s(Rows);
	REQUIRE(s.Db.Records.size() == 7);
	REQUIRE(s.Fields(0) == "T=\"Hole\" of government : more /;N=1;");
	REQUIRE(s.Fields(1) == "T=Censor speech \"at scale\" and, then, more;N=2;");
	REQUIRE(s.Fields(2) == "T=Division G, \"Tax credits for leave,\" of H.R. 6201, the \"Act\" /;N=3;");
	REQUIRE(s.Fields(4) == "T=one;N=5;");
	REQUIRE(s.Fields(5) == "T=one;N=6;");
}

TEST_CASE("CSV leaves out lines before the table", "[csv]") {
	const std::string Table = "1,2\n3,4\n5,6\n7,8\n";
	SAMPLE<CSV> s("My table\n\na,b\n" + Table);
	REQUIRE(s.Count() == 4);
	REQUIRE(s.Fields(0) == "A=1;B=2;");
	// The delimiter is that of most lines.
	REQUIRE(SAMPLE<CSV>("----\n| *a* | *b*\n|:---|:---\na,b\n" + Table).Fields(0) == "A=1;B=2;");
	REQUIRE(SAMPLE<CSV>("My table\n1;2\n3;4\n5;6\n", "columns=x,y").Fields(0) == "X=1;Y=2;");
	// Not if skip= is there, or if the table has one column.
	REQUIRE(SAMPLE<CSV>("My table\na,b\n" + Table, "skip=0").Fields(0) == "MY_TABLE=a;COLUMN2=b;");
	REQUIRE(SAMPLE<CSV>("word\none\ntwo\nthree, four\n").Count() == 3);
	REQUIRE(SAMPLE<CSV>("My table\n").Count() == 0);
}

TEST_CASE("CSV does not take a row with an address for names", "[csv]") {
	const std::string Rows = "One,http://x.org/1\nTwo,http://x.org/2\n";
	SAMPLE<CSV> s(Rows);
	REQUIRE(s.Count() == 2);
	REQUIRE(s.Fields(1) == "COLUMN1=Two;COLUMN2=http://x.org/2;");
	REQUIRE(SAMPLE<CSV>(Rows, "header=yes").Count() == 1);
	REQUIRE(SAMPLE<CSV>(Rows, "columns=NAME,URL").Fields(0) == "NAME=One;URL=http://x.org/1;");
}

TEST_CASE("Numbers and dates are the fields that the options name", "[csv]") {
	const std::string Text = "name,price,sold,code\nchair,\"1,200\",2025-12-22,007\nlamp,n/a,soon,008\n";
	SAMPLE<CSV> s(Text, "numbers=Price");
	s.Db.Options.AddEntry(STRING("dates= sold ,"));
	CHECK(s.Fields(0) == "NAME=chair;PRICE=1,200;SOLD=2025-12-22;CODE=007;");
	// Values that are none are only left out of these fields.
	CHECK(s.Fields(1) == "NAME=lamp;CODE=008;");
	STRING Type;
	s.Db.FieldTypes.GetValue(STRING("PRICE"), &Type);
	CHECK(Type.Equals("NUM"));
	s.Db.FieldTypes.GetValue(STRING("SOLD"), &Type);
	CHECK(Type.Equals("DATE"));
	s.Db.FieldTypes.GetValue(STRING("CODE"), &Type);
	CHECK(Type.Equals(""));
	CHECK(s.Type.ParseNumeric("1,200") == 1200);
	DOUBLE Start, End;
	s.Type.ParseDate("22 Dec 2025", &Start, &End);
	CHECK(Start == 20251222);
	CHECK(End == 20251222);
	s.Type.ParseDate("soon", &Start, &End);
	CHECK(Start < 0);
}

TEST_CASE("JSON reads the codes in a date, and takes no object for a number", "[json]") {
	SAMPLE<JSON> s("[{\"d\": \"2025\\/12\\/22\", \"n\": 1.5e3}, {\"n\": {\"n\": 2}, \"d\": null}, {\"n\": [1, \"2\", true]}]", "numbers=n,n.n");
	s.Db.Options.AddEntry(STRING("dates=d"));
	CHECK(s.Fields(0) == "D=2025\\/12\\/22;N=1.5e3;");
	CHECK(s.Fields(1) == "N.N=2;");
	CHECK(s.Fields(2) == "N=1;N=2;");
}
