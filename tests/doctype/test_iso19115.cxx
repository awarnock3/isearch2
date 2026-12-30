#include "schemadb.hxx"
#include "iso19115.hxx"

namespace {

const std::string Title =
  "<g:citation><g:CI_Citation><g:title><c:CharacterString>Tides at Fernhill"
  "</c:CharacterString></g:title><g:date><g:CI_Date><g:date><c:Date>1986-02-01"
  "</c:Date></g:date></g:CI_Date></g:date></g:CI_Citation></g:citation>";
const std::string Contact =
  "<g:contact><g:CI_ResponsibleParty><g:individualName c:nilReason=\"missing\"/>"
  "<g:role><g:CI_RoleCode codeList=\"http://x.org/#role\" codeListValue=\"owner\">"
  "owner</g:CI_RoleCode></g:role></g:CI_ResponsibleParty></g:contact>";
const std::string Keywords =
  "<g:descriptiveKeywords><g:MD_Keywords><g:keyword><c:CharacterString>sea level"
  "</c:CharacterString></g:keyword><g:thesaurusName><g:CI_Citation><g:title>"
  "<c:CharacterString>Harbour Words</c:CharacterString></g:title></g:CI_Citation>"
  "</g:thesaurusName></g:MD_Keywords></g:descriptiveKeywords>";

/// A record with these things in it.
std::string Metadata(const std::string& Contents, const std::string& More = "",
		     const std::string& Root = "MD_Metadata") {
  return "<g:" + Root + " xmlns:g=\"http://www.isotc211.org/2005/gmd\" "
    "xmlns:c=\"http://www.isotc211.org/2005/gco\">" + Contents +
    "<g:identificationInfo><g:MD_DataIdentification>" + More +
    "</g:MD_DataIdentification></g:identificationInfo></g:" + Root + ">";
}

} // namespace

TEST_CASE("ISO19115 has a field for each property and type", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  Db.ReadFile(&Type, Metadata(Contact, Title + Keywords));
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "TITLE") == "Tides at Fernhill|Harbour Words");
  CHECK(Db.Field(0, "KEYWORD") == "sea level");
  CHECK(Db.Field(0, "CI_CITATION") ==
	"Tides at Fernhill\n\n1986-02-01|Harbour Words");
  CHECK(Db.Field(0, "ROLE") == "owner");
  // The type of a value says nothing.
  CHECK(Db.Field(0, "CHARACTERSTRING") == "");
  CHECK(Db.Field(0, "CI_ROLECODE") == "");
}

TEST_CASE("ISO19115 tells properties of the same name apart", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  Db.ReadFile(&Type, Metadata(Contact, Title + Keywords));
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "CITATION.TITLE") == "Tides at Fernhill");
  CHECK(Db.Field(0, "THESAURUSNAME.TITLE") == "Harbour Words");
  CHECK(Db.Field(0, "CONTACT.ROLE") == "owner");
  CHECK(Db.Field(0, "DATE.DATE") == "1986-02-01");
  // Only for those with a value.
  CHECK(Db.Field(0, "IDENTIFICATIONINFO.CITATION") == "");
}

TEST_CASE("ISO19115 has attributes with a @ before their name", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  Db.ReadFile(&Type, Metadata(Contact + Contact, Title));
  REQUIRE(Db.Records.size() == 1);
  // Each only once in a record.
  CHECK(Db.Field(0, "@CODELISTVALUE") == "owner");
  CHECK(Db.Field(0, "CI_ROLECODE@CODELISTVALUE") == "owner");
  CHECK(Db.Field(0, "INDIVIDUALNAME@NILREASON") == "missing");
  CHECK(Db.Field(0, "@CODELIST") == "");
  CHECK(Db.Text(0).find("x.org") == std::string::npos);
}

TEST_CASE("ISO19115 shows the title of the data", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  Db.ReadFile(&Type, Metadata(Contact, Title));
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Present(&Type, 0, "S") == "CONTACT.ROLE: owner\n"
	"CITATION.TITLE: Tides at Fernhill\nDATE.DATE: 1986-02-01\n"
	"INDIVIDUALNAME@NILREASON: missing\nCI_ROLECODE@CODELISTVALUE: owner\n");
  CHECK(Db.Present(&Type, 0, "F") == Metadata(Contact, Title));
}

TEST_CASE("ISO19115 finds each record in a file", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  Db.ReadFile(&Type, "<Answer>" + Metadata("", Title) + "\n" +
	      Metadata("", Keywords, "MI_Metadata") + "</Answer>");
  REQUIRE(Db.Records.size() == 2);
  CHECK(Db.Field(0, "CITATION.TITLE") == "Tides at Fernhill");
  CHECK(Db.Field(1, "KEYWORD") == "sea level");
  CHECK(Db.Present(&Type, 1, "F") == Metadata("", Keywords, "MI_Metadata"));
  Db.ReadFile(&Type, "<metadata><idinfo/></metadata>");
  CHECK(Db.Records.empty());
}
