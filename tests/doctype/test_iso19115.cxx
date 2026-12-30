#include "schemadb.hxx"
#include "fieldvalue.hxx"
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

/// The numbers that a field of this type has for a piece of XML, or "".
std::string Value(ISO19115* Type, const char* FieldType, const std::string& Xml) {
  FIELDVALUE Value = FIELDVALUE();
  if (std::string(FieldType) == "GPOLY") {
    if (Type->ParseGPoly(Xml.c_str(), Value.Numbers) != 2) return "";
  } else {
    if (std::string(FieldType) == "DATE")
      Type->ParseDate(Xml.c_str(), Value.Numbers, Value.Numbers + 1);
    else
      Type->ParseDateRange(Xml.c_str(), Value.Numbers, Value.Numbers + 1);
    if (Value.Numbers[0] < 0) return "";
  }
  return Value.GetText(FieldType);
}

/// A box in degrees.
std::string Box(const char* West, const char* East, const char* South,
		const char* North) {
  auto Edge = [](const std::string& Name, const char* Value) {
    return "<g:" + Name + "><c:Decimal>" + Value + "</c:Decimal></g:" + Name +
      ">\n"; };
  return "<g:EX_GeographicBoundingBox>" + Edge("westBoundLongitude", West) +
    Edge("eastBoundLongitude", East) + Edge("southBoundLatitude", South) +
    Edge("northBoundLatitude", North) + "</g:EX_GeographicBoundingBox>";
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
	"Tides at Fernhill</c:CharacterString></g:title><g:date><g:CI_Date><g:date>"
	"<c:Date>1986-02-01|Harbour Words");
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
  // A date is found by its value, and the place is only where that is.
  CHECK(Db.Field(0, "DATE.DATE") == "<c:Date>1986-02-01</c:Date>");
  // Only for those with a value.
  CHECK(Db.Field(0, "IDENTIFICATIONINFO.CITATION") == "");
}

TEST_CASE("ISO19115 has attributes with a @ before their name", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  Db.ReadFile(&Type, Metadata(Contact + Contact, Title));
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "@CODELISTVALUE") == "owner|owner");
  CHECK(Db.Field(0, "CI_ROLECODE@CODELISTVALUE") == "owner|owner");
  CHECK(Db.Field(0, "INDIVIDUALNAME@NILREASON") == "missing|missing");
  CHECK(Db.Field(0, "@CODELIST") == "");
  // They are not in the elements around them.
  CHECK(Db.Field(0, "CI_RESPONSIBLEPARTY") == "owner|owner");
}

TEST_CASE("ISO19115 indexes the file itself", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  const std::string Xml = "<Answer>" + Metadata(Contact, Title) + "</Answer>";
  Db.ReadFile(&Type, Xml);
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Text(0) == Metadata(Contact, Title));
  int Files = 0;
  for (const auto& Entry : std::filesystem::directory_iterator(Db.Folder)) {
    CHECK(Entry.path().filename() == "a.xml");
    Files++;
  }
  CHECK(Files == 1);
}

TEST_CASE("ISO19115 takes tags and codes out of the text", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  const std::string Xml = "<a xmlns:c='urn:c' xsi:type='t' codeList='u' uom = "
    "\"deg&#x7b;north&#x7d;\"><!-- no <b> --><b>caf&#233; &amp; bar</b><?p q?>"
    "<![CDATA[x<y & z]]></a>";
  std::vector<CHR> Data(Xml.begin(), Xml.end());
  Data.push_back(0);
  Type.ReplaceWithSpace(Data.data(), (INT)Xml.size());
  std::string Words((const char*)Data.data(), Xml.size());
  Words.erase(std::unique(Words.begin(), Words.end(), [](char a, char b) {
    return a == ' ' && b == ' '; }), Words.end());
  CHECK(Words == " deg north caf bar x y z ");

  std::vector<TEXTESCAPE> Escapes;
  Type.FindEscapes((const CHR*)Xml.c_str(), (INT)Xml.size(), &Escapes);
  std::string Text;
  size_t Next = 0;
  for (const TEXTESCAPE& Escape : Escapes) {
    REQUIRE((size_t)Escape.Start >= Next);
    Text += Xml.substr(Next, Escape.Start - Next) + Escape.Text;
    Next = Escape.Start + Escape.Length;
  }
  Text += Xml.substr(Next);
  CHECK(Text == " deg{north}   caf\xC3\xA9 & bar   x<y & z  ");
}

TEST_CASE("ISO19115 has one place for elements in one of the same name",
	  "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  Db.ReadFile(&Type, Metadata("<g:keyword>one <g:keyword>two</g:keyword> three"
			      "</g:keyword>"));
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "KEYWORD") ==
	"one <g:keyword>two</g:keyword> three");
}

TEST_CASE("ISO19115 does not index UTF-16 and damaged files", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  std::string Wide = "\xFF\xFE";
  for (const char c : Metadata("", Title)) (Wide += c) += '\0';
  Db.ReadFile(&Type, Wide);
  CHECK(Db.Records.empty());
  Db.ReadFile(&Type, "<MD_Metadata><title>x</MD_Metadat");
  CHECK(Db.Records.empty());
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

TEST_CASE("ISO19115 has fields with numbers, dates and areas", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  const std::string Extent = "<g:extent><g:EX_Extent><g:geographicElement>" +
    Box("-10", "30.5", "&#x2d;35", "60") + "</g:geographicElement>"
    "</g:EX_Extent></g:extent>";
  Db.ReadFile(&Type, Metadata("<g:dateStamp><c:Date>2026-12-30</c:Date>"
			      "</g:dateStamp>", Title + Extent));
  REQUIRE(Db.Records.size() == 1);
  STRING FieldType;
  auto TypeOf = [&](const char* Name) {
    Db.FieldTypes.GetValue(Name, &FieldType);
    return std::string((const CHR*)FieldType);
  };
  CHECK(TypeOf("DATESTAMP") == "DATE");
  CHECK(TypeOf("DATE.DATE") == "DATE");
  CHECK(TypeOf("NORTHBOUNDLATITUDE") == "NUM");
  CHECK(TypeOf("GEOGRAPHICELEMENT.NORTHBOUNDLATITUDE") == "NUM");
  CHECK(TypeOf("EX_GEOGRAPHICBOUNDINGBOX") == "GPOLY");
  CHECK(TypeOf("TITLE") == "");
  CHECK(Type.ParseNumeric(Db.Field(0, "SOUTHBOUNDLATITUDE").c_str()) == -35);
  CHECK(Value(&Type, "GPOLY", Db.Field(0, "EX_GEOGRAPHICBOUNDINGBOX")) ==
	"60 -35 -10 30.5");
}

TEST_CASE("ISO19115 reads times", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  auto Period = [&](const std::string& Begin, const std::string& End) {
    return Value(&Type, "DATE-RANGE", "<t:TimePeriod t:id=\"t\">"
		 "<t:beginPosition>" + Begin + "</t:beginPosition>" + End +
		 "</t:TimePeriod>");
  };
  CHECK(Period("1985-01-16T12:00:00Z", "<t:endPosition>2016-12</t:endPosition>")
	== "1985-01-16/2016-12");
  CHECK(Period("1985", "<t:endPosition indeterminatePosition=\"now\"/>") ==
	"1985/present");
  CHECK(Period("", "<t:endPosition>1990</t:endPosition>") == "/1990");
  // The same year is not before one of its days.
  CHECK(Period("1985-05-03", "<t:endPosition>1985</t:endPosition>") ==
	"1985-05-03/1985");
  CHECK(Period("1985", "<t:endPosition>1984</t:endPosition>") == "");
  CHECK(Period("", "") == "");
  CHECK(Value(&Type, "DATE-RANGE", "<t:TimeInstant><t:timePosition>1985-02-03"
	      "</t:timePosition></t:TimeInstant>") == "1985-02-03");
  CHECK(Value(&Type, "DATE", "<c:Date>1985-02</c:Date>") == "1985-02");
  CHECK(Value(&Type, "DATE", "<c:Date>1985-13</c:Date>") == "");
  CHECK(Value(&Type, "DATE", "<c:Date>unknown</c:Date>") == "");
}

TEST_CASE("ISO19115 leaves out areas that are none", "[iso19115]") {
  SCHEMADB Db;
  ISO19115 Type(&Db);
  CHECK(Value(&Type, "GPOLY", Box("170", "-170", "-5", "5")) == "5 -5 170 -170");
  CHECK(Value(&Type, "GPOLY", Box("0", "10", "5", "-5")) == "");
  CHECK(Value(&Type, "GPOLY", Box("0", "10", "5", "95")) == "");
  CHECK(Value(&Type, "GPOLY", Box("0", "east", "5", "9")) == "");
  Db.ReadFile(&Type, Metadata("<g:dateStamp><c:Date>soon</c:Date></g:dateStamp>"));
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "DATESTAMP") == "");
}
