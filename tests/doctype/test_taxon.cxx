#include "catch_amalgamated.hpp"

#include "isearch.hxx"
#include "dtreg.hxx"
#include "idbobj.hxx"
#include "taxon.hxx"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <unistd.h>

namespace {

/// A database that keeps the records it gets, with a folder for its files.
class TAXONDB : public IDBOBJ {
public:
  std::string Folder;
  std::vector<RECORD> Records;
  std::vector<std::string> Fields;

  TAXONDB() {
    char Name[] = "/tmp/isearch2_test_taxon_XXXXXX";
    REQUIRE(mkdtemp(Name) != nullptr);
    Folder = Name;
  }
  ~TAXONDB() { std::filesystem::remove_all(Folder); }
  void DfdtAddEntry(const DFD& Dfd) override {
    STRING Name;
    Dfd.GetFieldName(&Name);
    Fields.push_back((const CHR*)Name);
  }
  INT IsStopWord(CHR*, INT) const override { return 0; }
  GPTYPE ParseWords(const STRING&, CHR*, INT, INT, GPTYPE*, INT) override {
    return 0;
  }
  void ComposeDbFn(STRING* Buffer, const CHR* Suffix) const override {
    *Buffer = (Folder + "/db" + Suffix).c_str();
  }
  void DocTypeAddRecord(const RECORD& Record) override {
    Records.push_back(Record);
  }

  /// Makes the records of a file with these authors on page 7 of volume 3, and
  /// finds their fields.
  void Read(TAXON* Type, const std::string& Authors) {
    ReadFile(Type, "<TL2><Volume Number=\"3\" supplemental_volume=\"no\"><Pages>"
	     "<Page Number=\"7\"><Authors>" + Authors + "</Authors></Page>"
	     "</Pages></Volume></TL2>");
  }
  /// The same for any text.
  void ReadFile(TAXON* Type, const std::string& Xml) {
    std::ofstream(Folder + "/a.xml", std::ios::binary) << Xml;
    RECORD File;
    File.SetPathName(STRING((Folder + "/").c_str()));
    File.SetFileName(STRING("a.xml"));
    File.SetDocumentType(STRING("TAXON"));
    Records.clear();
    Type->ParseRecords(File);
    for (RECORD& Record : Records) Type->ParseFields(&Record);
  }
  /// The text of a record.
  std::string Text(const size_t Number) const {
    STRING Name;
    const RECORD& Record = Records.at(Number);
    Record.GetFullFileName(&Name);
    std::ifstream In((const CHR*)Name, std::ios::binary);
    const std::string All((std::istreambuf_iterator<char>(In)),
			  std::istreambuf_iterator<char>());
    return All.substr(Record.GetRecordStart(), Record.GetRecordEnd() -
		      Record.GetRecordStart() + 1);
  }
  /// The texts of a field in a record, with "|" between them. It also checks
  /// that they do not overlap, since a search could not find them then.
  std::string Field(const size_t Number, const char* Name) const {
    const std::string All = Text(Number);
    const DFT& Dft = Records.at(Number).DftRef();
    std::string Result;
    for (INT x = 1; x <= Dft.GetTotalEntries(); x++) {
      if (!Dft.EntryRef(x).FieldNameRef().CaseEquals(Name)) continue;
      std::vector<FC> Places;
      Dft.EntryRef(x).FctRef().GetAll(&Places);
      std::sort(Places.begin(), Places.end(), [](FC a, FC b) {
	return a.GetFieldStart() < b.GetFieldStart(); });
      for (size_t y = 0; y < Places.size(); y++) {
	const GPTYPE Start = Places[y].GetFieldStart(), End = Places[y].GetFieldEnd();
	CHECK(End < All.size());
	if (y > 0) CHECK(Places[y-1].GetFieldEnd() < Start);
	Result += (y ? "|" : "") + All.substr(Start, End - Start + 1);
      }
    }
    return Result;
  }
  /// A record as Isearch shows it.
  std::string Present(TAXON* Type, const size_t Number, const char* ElementSet,
		      const char* Syntax = "") const {
    RESULT Result;
    STRING Path, Name, Shown;
    Records.at(Number).GetPathName(&Path);
    Records.at(Number).GetFileName(&Name);
    Result.SetPathName(Path);
    Result.SetFileName(Name);
    Result.SetRecordStart(Records.at(Number).GetRecordStart());
    Result.SetRecordEnd(Records.at(Number).GetRecordEnd());
    Type->Present(Result, ElementSet, Syntax, &Shown);
    return (const CHR*)Shown;
  }
};

const std::string Linden =
  "<Author><Name>Linden, Ada (1801-1877), at the Depart-\n<br/>ment of Mosses. "
  "(<em>Lind.</em>).</Name>\n<Sections>\n<Section><sm>TYPES</sm>: Kew</Section>"
  "<Section>Letters</Section></Sections></Author>";

} // namespace

TEST_CASE("TAXON makes a record of each author, with its fields", "[taxon]") {
  TAXONDB Db;
  TAXON Type(&Db);
  Db.Read(&Type, Linden + "\n<Author><Name>Mill, B.</Name><Sections/></Author>");
  REQUIRE(Db.Records.size() == 2);
  CHECK(Db.Field(0, "NAME") ==
	"Linden, Ada (1801-1877), at the Department of Mosses. (Lind.).");
  CHECK(Db.Field(0, "EM") == "Lind.");
  CHECK(Db.Field(0, "SECTION") == "TYPES: Kew|Letters");
  CHECK(Db.Field(1, "NAME") == "Mill, B.");
  CHECK(Db.Field(1, "SECTION") == "");
  // What the record is in counts too.
  CHECK(Db.Field(1, "TL2") == "Mill, B.");
  CHECK(Db.Field(1, "BR") == "");
}

TEST_CASE("TAXON has attributes with a @ before their name", "[taxon]") {
  TAXONDB Db;
  TAXON Type(&Db);
  Db.Read(&Type, Linden);
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "@NUMBER") == "3|7");
  CHECK(Db.Field(0, "VOLUME@NUMBER") == "3");
  CHECK(Db.Field(0, "PAGE@NUMBER") == "7");
  CHECK(Db.Field(0, "@SUPPLEMENTAL_VOLUME") == "no");
  // The element of that name is another field.
  CHECK(Db.Field(0, "NUMBER") == "");
}

TEST_CASE("TAXON makes a record of each index", "[taxon]") {
  TAXONDB Db;
  TAXON Type(&Db);
  Db.ReadFile(&Type,
    "<TL2><Volume Number=\"2\" supplemental_volume=\"yes\"><Indexes>"
    "<Index Type=\"_Index_To_Names\"><Entries><Entry>Mill 7</Entry>"
    "<Entry>Linden <em>see</em> Mill</Entry></Entries></Index>"
    "</Indexes></Volume></TL2>");
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "ENTRY") == "Mill 7|Linden see Mill");
  // "_" is a letter in a search.
  CHECK(Db.Field(0, "@TYPE") == "_Index_To_Names|Index To Names");
  CHECK(Db.Field(0, "INDEX@TYPE") == Db.Field(0, "@TYPE"));
}

TEST_CASE("TAXON has the text of a record once", "[taxon]") {
  TAXONDB Db;
  TAXON Type(&Db);
  Db.Read(&Type, "<Author><Name>Mill</Name><Sections><Section>A  <em>b</em>\n c"
	  "<br/>D</Section></Sections></Author>");
  REQUIRE(Db.Records.size() == 1);
  // Only one character between two words, or a phrase would not be found.
  CHECK(Db.Text(0) == "Mill\n\nA b c\nD\n\n3\n\nno\n\n7");
}

TEST_CASE("TAXON puts words together that were divided", "[taxon]") {
  TAXONDB Db;
  TAXON Type(&Db);
  Db.Read(&Type, "<Author><Name>a gar-\n<br/>den, Aix-\n<br/>Est, 1775-\n<br/>"
	  "1789, <em>kl\xC3\xA4-</em>\n<br/>\xC3\xA4rt, on - \n<br/>and</Name>"
	  "</Author>");
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "NAME") == "a garden, Aix-\nEst, 1775-\n1789, "
	"kl\xC3\xA4\xC3\xA4rt, on -\nand");
  CHECK(Db.Field(0, "EM") == "kl\xC3\xA4");
  // The halves are there too, for words with a "-" of their own.
  CHECK(Db.Text(0).find("\n\ngar den\n\n") != std::string::npos);
}

TEST_CASE("TAXON copies what a search could not find in its place", "[taxon]") {
  TAXONDB Db;
  TAXON Type(&Db);
  Db.Read(&Type, "<Author><Name>De<em>uxi</em>eme <em>one <em>two</em> three</em>"
	  "</Name></Author>");
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "NAME") == "Deuxieme one two three");
  CHECK(Db.Field(0, "EM") == "one two three|uxi|two");
}

TEST_CASE("TAXON shows records", "[taxon]") {
  TAXONDB Db;
  TAXON Type(&Db);
  Db.Read(&Type, "<Author><Name>Mill</Name></Author>\n" + Linden +
	  "<Author/><Author></Author>");
  REQUIRE(Db.Records.size() == 4);
  CHECK(Db.Present(&Type, 1, "F") == Linden);
  CHECK(Db.Present(&Type, 2, "F") == "<Author/>");
  CHECK(Db.Present(&Type, 3, "F") == "<Author></Author>");
  CHECK(Db.Present(&Type, 0, "F", HtmlRecordSyntax) ==
	"&lt;Author&gt;&lt;Name&gt;Mill&lt;/Name&gt;&lt;/Author&gt;");
  CHECK(Db.Present(&Type, 0, "S") == "VOLUME@NUMBER: 3\n"
	"VOLUME@SUPPLEMENTAL_VOLUME: no\nPAGE@NUMBER: 7\nNAME: Mill\n");
  CHECK(Db.Present(&Type, 1, "B") ==
	"Linden, Ada (1801-1877), at the Department of Mosses. (Lind.).");
  // Another object does not have the file in memory.
  TAXON Other(&Db);
  CHECK(Db.Present(&Other, 1, "F") == Linden);
  // If the file is not the same any more, it shows the text that it has.
  std::ofstream(Db.Folder + "/a.xml") << "<TL2/>";
  TAXON Third(&Db);
  CHECK(Db.Present(&Third, 0, "F") == "Mill\n\n3\n\nno\n\n7");
}

TEST_CASE("TAXON goes on after tags that do not fit", "[taxon]") {
  TAXONDB Db;
  TAXON Type(&Db);
  SECTION("no end tag") {
    Db.Read(&Type, "<Author><Name><em>Mill (<em>B.</em>)</Name></Author>");
    REQUIRE(Db.Records.size() == 1);
    CHECK(Db.Field(0, "NAME") == "Mill (B.)");
    CHECK(Db.Field(0, "EM") == "B.");
    CHECK(Db.Present(&Type, 0, "F") ==
	  "<Author><Name><em>Mill (<em>B.</em>)</Name></Author>");
  }
  SECTION("no start tag") {
    Db.Read(&Type, "<Author><Name>Mill</em></Name></Author>");
    REQUIRE(Db.Records.size() == 1);
    CHECK(Db.Field(0, "NAME") == "Mill");
  }
  SECTION("too many") {
    std::string Name;
    for (int x = 0; x < 101; x++) Name += "a</em>";
    Db.Read(&Type, "<Author><Name>" + Name + "</Name></Author>");
    CHECK(Db.Records.empty());
  }
  SECTION("other errors") {
    Db.Read(&Type, "<Author><Name>Mill & Son</Name></Author>");
    CHECK(Db.Records.empty());
    Db.ReadFile(&Type, "<TL2><Author><Name>Mill</Name></Author>");
    CHECK(Db.Records.empty());
    Db.ReadFile(&Type, "");
    CHECK(Db.Records.empty());
    Db.ReadFile(&Type, "<!DOCTYPE TL2 [<!ENTITY x SYSTEM \"/etc/passwd\">]>"
		"<TL2><Author><Name>&x;</Name></Author></TL2>");
    CHECK(Db.Records.empty());
  }
}

TEST_CASE("TAXON takes only the names of its schema as fields", "[taxon]") {
  TAXONDB Db;
  TAXON Type(&Db);
  Db.Read(&Type, "<Author id=\"x9\"><Name>Mill <Other>abc</Other></Name></Author>");
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "NAME") == "Mill abc");
  CHECK(Db.Field(0, "OTHER") == "");
  CHECK(Db.Field(0, "@ID") == "");
  CHECK(Db.Text(0).find("x9") != std::string::npos);
  CHECK(std::count(Db.Fields.begin(), Db.Fields.end(), "OTHER") == 0);
  // A file of something else.
  Db.ReadFile(&Type, "<html><p>Hello</p></html>");
  CHECK(Db.Records.empty());
}
