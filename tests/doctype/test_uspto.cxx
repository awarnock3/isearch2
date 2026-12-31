#include <algorithm>
#include "schemadb.hxx"
#include "greenbook.hxx"
#include "uspat.hxx"
#include "uspto.hxx"

namespace {

const std::string Head = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";

/// The number, kind and date of a patent, or of an application.
std::string Id(const std::string& Element, const std::string& Number,
	       const std::string& Kind, const std::string& Date) {
  return "<" + Element + "><document-id><country>US</country><doc-number>" + Number +
    "</doc-number>" + (Kind.empty() ? "" : "<kind>" + Kind + "</kind>") +
    "<date>" + Date + "</date></document-id></" + Element + ">";
}

/// Somebody with a name and an address.
std::string Person(const std::string& Element, const std::string& Last,
		   const std::string& First, const std::string& Place,
		   const std::string& More = "") {
  return "<" + Element + More + "><addressbook><last-name>" + Last + "</last-name>\n"
    "<first-name>" + First + "</first-name><address>" + Place +
    "</address></addressbook></" + Element + ">";
}

/// A class, such as A47G 19/22.
std::string Class(const std::string& Element, const std::string& Group) {
  return "<" + Element + "><section>A</section>\n<class>47</class>\n"
    "<subclass>G</subclass>\n<main-group>19</main-group>\n<subgroup>" + Group +
    "</subgroup></" + Element + ">";
}

/// A patent with this in its bibliography and after it.
std::string Grant(const std::string& About, const std::string& Rest = "",
		  const std::string& Number = "09900001") {
  return "<us-patent-grant lang=\"EN\"><us-bibliographic-data-grant>" +
    Id("publication-reference", Number, "B2", "20260106") +
    Id("application-reference", "18900001", "", "20240229") + About +
    "</us-bibliographic-data-grant>" + Rest + "</us-patent-grant>";
}

/// The older form of a patent, and what is before it. Without the second line, the
/// names of the letters in it would be errors.
const std::string OldHead = Head + "<!DOCTYPE PATDOC SYSTEM \"x.dtd\" [\n"
  "<!ENTITY A.TIF SYSTEM \"A.TIF\" NDATA TIF>\n]>\n";
const std::string Old =
  "<PATDOC DTD=\"2.5\"><SDOBI><B100><B110><DNUM><PDAT>0D990004</PDAT></DNUM></B110>"
  "<B130><PDAT>S1</PDAT></B130><B140><DATE><PDAT>20020101</PDAT></DATE></B140></B100>"
  "<B200><B220><DATE><PDAT>20010320</PDAT></DATE></B220></B200>"
  "<B500><B540><STEXT><PDAT>Handle &agr;</PDAT></STEXT></B540></B500>"
  "<B700><B721><PARTY-US><NAM><FNM><PDAT>Joan</PDAT></FNM><SNM><STEXT><PDAT>Birch"
  "</PDAT></STEXT></SNM></NAM><ADR><CITY><PDAT>Salem</PDAT></CITY><STATE><PDAT>WA"
  "</PDAT></STATE></ADR></PARTY-US></B721></B700></SDOBI></PATDOC>";

/// What the FTS5 engine reads instead of a piece of XML.
std::string Read(USPTO* Type, const std::string& Xml) {
  std::vector<TEXTESCAPE> Escapes;
  Type->FindEscapes((const CHR*)Xml.c_str(), (INT)Xml.size(), &Escapes);
  std::string Text;
  size_t Next = 0;
  for (const TEXTESCAPE& Escape : Escapes) {
    REQUIRE((size_t)Escape.Start >= Next);
    Text += Xml.substr(Next, Escape.Start - Next) + Escape.Text;
    Next = Escape.Start + Escape.Length;
  }
  Text += Xml.substr(Next);
  Text.erase(std::unique(Text.begin(), Text.end(), [](char a, char b) {
    return a == ' ' && b == ' '; }), Text.end());
  return Text;
}

/// What std::cerr gets while this exists.
struct MESSAGES {
  std::ostringstream Out;
  std::streambuf* Old = std::cerr.rdbuf(Out.rdbuf());
  ~MESSAGES() { std::cerr.rdbuf(Old); }
};

/// A row of a table with these cells.
std::string Row(const std::vector<std::string>& Cells) {
  std::string Result = "<row>";
  for (const std::string& Cell : Cells) Result += "<entry>" + Cell + "</entry>";
  return Result + "</row>";
}

/// A part of a table with columns of these widths.
std::string Part(const std::vector<int>& Widths, const std::string& Rows) {
  std::string Result = "<tgroup>";
  for (size_t x = 0; x < Widths.size(); x++)
    Result += "<colspec colname=\"" + std::to_string(x+1) + "\" colwidth=\"" +
      std::to_string(Widths[x]) + "pt\"/>";
  return Result + "<tbody>" + Rows + "</tbody></tgroup>";
}

/// The table in a patent, as HTML.
std::string Table(const std::string& Parts) {
  SCHEMADB Db;
  USPTO Type(&Db);
  Db.ReadFile(&Type, Head + Grant("", "<description><table>" + Parts +
				  "</table></description>"));
  REQUIRE(Db.Records.size() == 1);
  const std::string Page = Db.Present(&Type, 0, "F", HtmlRecordSyntax);
  const size_t Start = Page.find("<table>\n") + 8;
  std::string Result = Page.substr(Start, Page.find("</table>") - Start);
  Result.erase(std::remove(Result.begin(), Result.end(), '\n'), Result.end());
  return Result;
}

}

TEST_CASE("USPTO makes a record of every patent in a file", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  const std::string First = Grant("<invention-title>Cup</invention-title>"),
    Second = "<us-patent-application><p>The first line is &lt;?xml version. In "
      "others <![CDATA[<?xml ]]> is in it.</p></us-patent-application>";
  MESSAGES Messages;
  Db.ReadFile(&Type, Head + "<!DOCTYPE us-patent-grant SYSTEM \"x.dtd\" [ ]>\n" +
	      First + "\n" + Head + "<sequence-cwu><a>acgt</a></sequence-cwu>\n" +
	      Head + Second + OldHead + Old + "\n");
  REQUIRE(Db.Records.size() == 3);
  CHECK(Db.Text(0) == First);
  CHECK(Db.Text(1) == Second);
  CHECK(Db.Text(2) == Old);
  CHECK(Messages.Out.str() == "");
}

TEST_CASE("USPTO finds patents in a file larger than its buffer", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  // The beginning of each one is at another place in a megabyte.
  std::string All;
  for (int x = 0; x < 250; x++)
    All += Head + Grant("<invention-title>Cup " + std::to_string(x) +
			"</invention-title>", "<description><p>" +
			std::string(10000 + x, 'x') + "</p></description>") + "\n";
  Db.ReadFile(&Type, All);
  REQUIRE(Db.Records.size() == 250);
  for (int x : { 0, 100, 101, 102, 249 })
    CHECK(Db.Field(x, "TTL") == "Cup " + std::to_string(x));
}

TEST_CASE("USPTO leaves out only the patent with an error", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  MESSAGES Messages;
  const std::string Good = Grant("");
  Db.ReadFile(&Type, Head + Good + "\n" + Head + "<us-patent-grant><a></b>\n" +
	      OldHead + Old + "\n" + Head + "<us-patent-grant><a>");
  REQUIRE(Db.Records.size() == 2);
  CHECK(Db.Text(1) == Old);
  const std::string Text = Messages.Out.str();
  CHECK(Text.find("Not indexed: the document at byte " +
		  std::to_string((Head + Good).size() + 1)) != std::string::npos);
  CHECK(Text.find("mismatched tag at line 2") != std::string::npos);
  CHECK(std::count(Text.begin(), Text.end(), '\n') == 2);
}

TEST_CASE("USPTO says if there is no patent in a file", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  for (const char* Text : { "", "PATNX\nWKU 1", "<html></html>" }) {
    MESSAGES Messages;
    Db.ReadFile(&Type, Text);
    CHECK(Db.Records.empty());
    CHECK(Messages.Out.str().find("there is no US patent") != std::string::npos);
  }
}

TEST_CASE("USPTO has the fields of the patent office", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  const std::string England = "<city>Fernhill</city><country>GB</country>",
    Oregon = "<city>Portland</city><state>OR</state><country>US</country>";
  Db.ReadFile(&Type, Head + Grant(
    Class("classification-ipcr", "22") + Class("classification-cpc", "2288") +
    "<invention-title>Cup</invention-title><us-references-cited><patcit>"
    "<document-id><doc-number>9800002</doc-number></document-id></patcit><nplcit>"
    "<othercit>Warm drinks</othercit></nplcit><classification-cpc-text>F25D 3/08"
    "</classification-cpc-text></us-references-cited>" +
    Person("us-applicant", "Oak", "Eve", England, " app-type=\"applicant\"") +
    Person("inventor", "Linden", "Ada", England) +
    Person("inventor", "Rowan", "Lee", Oregon) +
    "<assignee><addressbook><orgname>Cups Ltd.</orgname><address>" + England +
    "</address></addressbook></assignee>"
    "<primary-examiner><last-name>Alder</last-name></primary-examiner>",
    "<abstract><p>Warm</p></abstract><description><p>Tea</p></description>"
    "<claims><claim>A cup</claim></claims>"));
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "PN") == "09900001");
  CHECK(Db.Field(0, "KD") == "B2");
  CHECK(Db.Field(0, "ISD") == "20260106");
  CHECK(Db.Field(0, "APN") == "18900001");
  CHECK(Db.Field(0, "APD") == "20240229");
  CHECK(Db.Field(0, "TTL") == "Cup");
  CHECK(Read(&Type, Db.Field(0, "ICL")) == "A47G 19/22");
  CHECK(Read(&Type, Db.Field(0, "CPC")) == "A47G 19/2288");
  CHECK(Db.Field(0, "REF") == "9800002");
  CHECK(Db.Field(0, "OREF") == "Warm drinks");
  CHECK(Db.Field(0, "AANM") == "Oak</last-name>\n<first-name>Eve");
  CHECK(Db.Field(0, "IN") == "Linden</last-name>\n<first-name>Ada|"
	"Rowan</last-name>\n<first-name>Lee");
  CHECK(Db.Field(0, "IC") == "Fernhill|Portland");
  CHECK(Db.Field(0, "IS") == "OR");
  CHECK(Db.Field(0, "ICN") == "GB|US");
  CHECK(Db.Field(0, "AN") == "Cups Ltd.");
  CHECK(Db.Field(0, "AC") == "Fernhill");
  CHECK(Db.Field(0, "EXP") == "Alder");
  CHECK(Db.Field(0, "ABST") == "<p>Warm</p>");
  CHECK(Db.Field(0, "SPEC") == "<p>Tea</p>");
  CHECK(Db.Field(0, "CLMS") == "<claim>A cup</claim>");
}

TEST_CASE("USPTO reads the inventors of files until 2012", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  const std::string Place = "<city>Fernhill</city>";
  Db.ReadFile(&Type, Head + Grant(
    Person("applicant", "Linden", "Ada", Place, " app-type=\"applicant-inventor\"") +
    Person("applicant", "Oak", "Eve", Place, " app-type=\"applicant\"")));
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Field(0, "IN") == "Linden</last-name>\n<first-name>Ada");
  CHECK(Db.Field(0, "AANM") == "Oak</last-name>\n<first-name>Eve");
}

TEST_CASE("USPTO reads the files of 2002 to 2004", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  Db.ReadFile(&Type, OldHead + Old);
  REQUIRE(Db.Records.size() == 1);
  CHECK(Read(&Type, "<B110>" + Db.Field(0, "PN") + "</B110>") == " D990004 ");
  CHECK(Read(&Type, Db.Field(0, "TTL")) == " Handle \xCE\xB1 ");
  CHECK(Read(&Type, Db.Field(0, "IN")) == " Joan Birch ");
  CHECK(Db.Field(0, "IS").find("WA") != std::string::npos);
  CHECK(Db.Field(0, "ISD").find("20020101") != std::string::npos);
  CHECK(Db.Present(&Type, 0, "B") == "(D990,004) Handle \xCE\xB1");
}

TEST_CASE("USPTO joins words that have tags in them", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  CHECK(Read(&Type, "H<sub>2</sub>O") == "H2O");
  CHECK(Read(&Type, "<b>t</b>he <i>thermo</i>meter") == "the thermometer");
  CHECK(Read(&Type, "CO</PDAT><HIL><SB><PDAT>2</PDAT></SB></HIL><PDAT>.") == "CO2.");
  // A power is no part of the number before it.
  CHECK(Read(&Type, "10<sup>6</sup> W/m<sup>2</sup>K") == "10^6 W/m^2 K");
  CHECK(Read(&Type, "<p>one</p><p>two</p>") == " one two ");
  CHECK(Read(&Type, "one<br/>two") == "one two");
  CHECK(Read(&Type, "&lt;b&gt; &#xe9;&amp;&ldquo;x&rdquo;&Dgr;&sfgr;&none;") ==
	"<b> \xC3\xA9&\xE2\x80\x9Cx\xE2\x80\x9D\xCE\x94\xCF\x82 ");
}

TEST_CASE("USPTO drops the zeros only from the number of the patent", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  const std::string Text = Read(&Type, Grant("<doc-number>0123</doc-number>"));
  CHECK(Text.find(" US 9900001 B2 ") != std::string::npos);
  CHECK(Text.find(" 0123 ") != std::string::npos);
  CHECK(Read(&Type, Grant("", "", "D0452720")).find(" D452720 ") !=
	std::string::npos);
  CHECK(Read(&Type, Grant("", "", "0000")).find(" 0 ") != std::string::npos);
}

TEST_CASE("USPTO writes numbers as people do", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  const std::string Title = "<invention-title>Cup</invention-title>";
  for (const auto& Pair : std::vector<std::pair<std::string, std::string>>{
	 { "09900001", "9,900,001" }, { "12612498", "12,612,498" },
	 { "D0990004", "D990,004" }, { "RE049999", "RE49,999" },
	 { "20269900003", "2026/9900003" }, { "2026/9900003", "2026/9900003" },
	 { "H0000123", "H123" }, { "WO 99/12345", "WO 99/12345" } }) {
    Db.ReadFile(&Type, Head + Grant(Title, "", Pair.first));
    REQUIRE(Db.Records.size() == 1);
    CHECK(Db.Present(&Type, 0, "B") == "(" + Pair.second + ") Cup");
  }
}

TEST_CASE("USPTO shows a patent as a page", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  Db.ReadFile(&Type, Head + Grant(
    "<classifications-cpc>" + Class("classification-cpc", "2288") +
    "</classifications-cpc><invention-title>Cup of H<sub>2</sub>O &amp; tea</invention-title>" +
    Person("us-applicant", "Linden", "Ada", "<city>Fernhill</city>") +
    Person("inventor", "Linden", "Ada", "<city>Fernhill</city>") +
    "<patcit><document-id><country>US</country><doc-number>9800002</doc-number>"
    "<name>Birch</name><date>19990800</date></document-id></patcit>",
    "<description><heading>USE</heading><p>For &lt;script&gt; tea.<maths><math><mi>t"
    "</mi></math><img file=\"x.tif\"/></maths></p><img file=\"y.tif\"/></description>"
    "<claims><claim><claim-text>1. A cup:<claim-text>a wall</claim-text></claim-text>"
    "</claim><claim><claim-text>2. The cup of <claim-ref>claim 1</claim-ref>."
    "</claim-text></claim></claims>"));
  REQUIRE(Db.Records.size() == 1);
  CHECK(Db.Present(&Type, 0, "F") ==
	"United States Patent 9,900,001 B2\nCup of H2O & tea\n\n"
	"Granted: January 6, 2026\nFiled: February 29, 2024\nApplication: 18900001\n"
	"Inventor: Ada Linden (Fernhill)\nClasses (CPC): A47G 19/2288\n\n"
	"Claims\n\n1. A cup:\n  a wall\n\n2. The cup of claim 1.\n\n"
	"Description\n\nUSE\n\nFor <script> tea.\nt\n\n[picture]\n\n"
	"Cited documents (1)\n\n- US 9,800,002, Birch, August 1999\n");
  const std::string Page = Db.Present(&Type, 0, "F", HtmlRecordSyntax);
  for (const char* Piece : {
	 "<h1>Cup of H<sub>2</sub>O &amp; tea</h1>", "<h3>USE</h3>",
	 "For &lt;script&gt; tea.", "<div class=\"formula\"><math><mi>t</mi></math>",
	 "<div class=\"claim\">1. A cup:<div class=\"step\">a wall</div>",
	 "<div class=\"claim depends\">2. The cup of claim 1.</div>",
	 "<dt>Inventor</dt><dd> Ada Linden (Fernhill)</dd>" }) {
    INFO(Piece << " in " << Page);
    CHECK(Page.find(Piece) != std::string::npos);
  }
  CHECK(Page.find("Applicant") == std::string::npos);
}

TEST_CASE("USPTO shows parts of a patent", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  const std::string Text = Grant("<invention-title>Cup</invention-title>"
    "<patcit><doc-number>9800002</doc-number></patcit>",
    "<abstract><p>Warm.</p></abstract><description><p>Pour.</p></description>"
    "<claims><claim><claim-text>1. A cup.</claim-text></claim></claims>");
  Db.ReadFile(&Type, Head + Text);
  REQUIRE(Db.Records.size() == 1);
  const std::string Front = "United States Patent 9,900,001 B2\nCup\n\nGranted: "
    "January 6, 2026\nFiled: February 29, 2024\nApplication: 18900001\n";
  CHECK(Db.Present(&Type, 0, "COMPACT") == Front);
  CHECK(Db.Present(&Type, 0, "FRO") == Front + "\nAbstract\n\nWarm.\n");
  CHECK(Db.Present(&Type, 0, "CLM,FRO") ==
	Front + "\nAbstract\n\nWarm.\n\nClaims\n\n1. A cup.\n");
  CHECK(Db.Present(&Type, 0, "AB") == "Abstract\n\nWarm.\n");
  CHECK(Db.Present(&Type, 0, "DES") == "Description\n\nPour.\n");
  CHECK(Db.Present(&Type, 0, "CIT") ==
	"Cited documents (1)\n\n- US 9,800,002\n");
  CHECK(Db.Present(&Type, 0, "OF") == Db.Present(&Type, 0, "F"));
  CHECK(Db.Present(&Type, 0, "CLASSIC") == Db.Present(&Type, 0, "F"));
  CHECK(Db.Present(&Type, 0, "SOURCE") == Text);
  CHECK(Db.Present(&Type, 0, "SOURCE", HtmlRecordSyntax).find("&lt;claims&gt;") !=
	std::string::npos);
  CHECK(Db.Present(&Type, 0, "TI") == "Cup");
  CHECK(Db.Present(&Type, 0, "PN") == "9900001");
  CHECK(Db.Present(&Type, 0, "PN,TI,ISD") == "9900001 | Cup | 20260106");
}

TEST_CASE("USPTO joins the parts of a table", "[uspto]") {
  // The title is as wide as the columns, which do not have the same edges.
  const std::string Rule =
    "<row><entry namest=\"1\" nameend=\"3\" rowsep=\"1\"/></row>";
  CHECK(Table(Part({ 90 }, Row({ "TABLE 1" }) + "<row><entry/></row>") +
	      Part({ 30, 60 }, Row({ "a", "b" })) +
	      Part({ 30, 31, 30 }, Rule + Row({ "1", "2", "3" }))) ==
	"<tr><td colspan=\"3\">TABLE 1</td></tr>"
	"<tr class=\"line\"><td>a</td><td colspan=\"2\">b</td></tr>"
	"<tr class=\"line\"><td>1</td><td>2</td><td>3</td></tr>");
  // Columns that are not there, and cells of more than one row.
  CHECK(Table(Part({ 30, 30, 30 },
		   "<row><entry morerows=\"1\">a</entry><entry colname=\"3\">c</entry>"
		   "</row><row><entry>b</entry><entry>d</entry></row>" +
		   Row({ "e", "f", "g" }))) ==
	"<tr><td rowspan=\"2\">a</td><td></td><td>c</td></tr>"
	"<tr><td>b</td><td>d</td></tr><tr><td>e</td><td>f</td><td>g</td></tr>");
  // More cells than columns, and columns without a width.
  CHECK(Table("<tgroup><tbody>" + Row({ "a", "b" }) + "</tbody></tgroup>") ==
	"<tr><td>a</td><td>b</td></tr>");
}

TEST_CASE("USPTO shows something else in a changed file as it is", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  Db.ReadFile(&Type, Head + Grant(""));
  REQUIRE(Db.Records.size() == 1);
  for (const char* Text : { "<subgroup>1</subgroup>", "</a>", "plain & <b>text" }) {
    const std::string Now = Text + std::string(2000, ' ');
    std::ofstream(Db.Folder + "/a.xml", std::ios::binary) << Head << Now;
    CHECK(Db.Present(&Type, 0, "F").substr(0, strlen(Text)) == Text);
    CHECK(Db.Present(&Type, 0, "F", HtmlRecordSyntax).find("<b>") ==
	  std::string::npos);
    Db.Present(&Type, 0, "S");
    Db.Present(&Type, 0, "B");
  }
}

TEST_CASE("GREENBOOK writes numbers and classes as people do", "[uspto]") {
  CHECK(GREENBOOK::Number("058638741") == "5863874");
  CHECK(GREENBOOK::Number("D04045351") == "D404535");
  CHECK(GREENBOOK::Number("RE0360711") == "RE36071");
  CHECK(GREENBOOK::Number("PP0107770") == "PP10777");
  CHECK(GREENBOOK::Number("0000") == "0");
  CHECK(GREENBOOK::Number("") == "");
  CHECK(GREENBOOK::Application("9269584", "8") == "08926958");
  CHECK(GREENBOOK::Application("084053&", "D") == "29084053");
  CHECK(GREENBOOK::Application("658960", "8") == "658960");
  CHECK(GREENBOOK::Application("9269584", "") == "9269584");
  for (const auto& Pair : std::vector<std::pair<std::string, std::string>>{
	 { "508521", "508/521" }, { " 40406", "40/406" }, { "450 95", "450/95" },
	 { "  2 47", "2/47" }, { "  2  1", "2/1" }, { "D 1101", "D1/101" },
	 { " D1118", "D1/118" }, { "D34 25", "D34/25" }, { "3405225", "340/522.5" },
	 { "128 9011", "128/90.11" }, { "340522.5", "340/522.5" },
	 { "PLT 741", "PLT/74.1" }, { "435 691", "435/69.1" }, { "D13182", "D13/182" }, { "42811-13", "428/11-13" },
	 { "508/521", "508/521" }, { "508", "508" }, { "", "" } })
    CHECK(GREENBOOK::UsClass(Pair.first) == Pair.second);
  for (const auto& Pair : std::vector<std::pair<std::string, std::string>>{
	 { "C10M12926", "C10M 129/26" }, { "G09F 1900", "G09F 19/00" },
	 { "A47G  922", "A47G 9/22" }, { "H04L012403", "H04L 012/403" },
	 { "A47G 19/22", "A47G 19/22" }, { "0101", "0101" }, { "G06 1730", "G06 1730" },
	 { "", "" } })
    CHECK(GREENBOOK::WorldClass(Pair.first) == Pair.second);
}

TEST_CASE("GREENBOOK joins formulas", "[uspto]") {
  auto Joined = [](const std::string& Text) {
    std::string Result;
    size_t Next = 0;
    for (const TEXTESCAPE& Escape : GREENBOOK::FindCodes(Text, true)) {
      REQUIRE((size_t)Escape.Start >= Next);
      Result += Text.substr(Next, Escape.Start - Next) + Escape.Text;
      Next = Escape.Start + Escape.Length;
    }
    return Result + Text.substr(Next);
  };
  CHECK(Joined("H.sub.2 O") == "H2O");
  CHECK(Joined("CH.sub.3 (CH.sub.2).sub.n COOH") == "CH3 (CH2)nCOOH");
  CHECK(Joined("CO.sub.2 gas") == "CO2 gas");
  CHECK(Joined("CO.sub.2 In the") == "CO2 In the");
  CHECK(Joined("V.sub.1 COUNT") == "V1 COUNT");
  CHECK(Joined("H.sub.2 \r\n      SO.sub.4, ") == "H2SO4, ");
  CHECK(Joined("10.sup.-9 sec at 5.degree. C.") == "10^-9 sec at 5\xC2\xB0 C.");
  CHECK(Joined("x.sup.a.sub.1 y") == "x^a1 y");
  CHECK(Joined(".DELTA. .delta. .Iadd.new.Iaddend.") == "\xCE\x94 \xCE\xB4 new");
  CHECK(Joined("e.g. this. and. www.site.com .sub") ==
	"e.g. this. and. www.site.com .sub");
  CHECK(Joined("a.sub.") == "a");
}

TEST_CASE("USPTO reads the patents until 2001", "[uspto]") {
  for (const char* End : { "\n", "\r\n" }) {
    INFO("lines of " << strlen(End));
    std::string Book;
    for (const char* Line : {
	   "HHHHHT        APS1        ISSUE - 990105", "PATN", "WKU  059000064",
	   "SRC  8", "APN  9000065", "APD  19970910",
	   "TTL  Teapot with a layer of CO.sub.2", "      foam", "ISD  19990105",
	   "INVT", "NAM  Rowan; Lee", "CTY  Osaka", "CNT  JPX", "INVT",
	   "NAM  Linden; Max", "STA  OR", "CLAS", "OCL  508521", "XCL   40406",
	   "ICL  A47G 1922", "UREF", "PNO  9800007", "ISD  19781200", "NAM  Birch",
	   "OCL  12690", "ABST", "PAL  Tea & <milk>.", "BSUM", "PAC  USE", "PAR  Pour.",
	   "TBL  ____", "     a  b", "       c", "DETD", "PAR  Drink.", "CLMS", "STM  I claim:",
	   "NUM  1.", "PAR  1. A pot:", "PA1  a wall", "NUM  2.",
	   "PAR  2. The pot of claims", "      1 with a lid.", "PATN", "WKU  D09900081",
	   "TTL  PATN pending", "CLAS", "ICL  0701" })
      Book += std::string(Line) + End;
    SCHEMADB Db;
    USPTO Type(&Db);
    Db.ReadFile(&Type, Book);
    REQUIRE(Db.Records.size() == 2);
    CHECK(Db.Field(0, "PN") == "059000064");
    CHECK(Db.Field(0, "TTL") == std::string("Teapot with a layer of CO.sub.2") + End +
	  "      foam");
    CHECK(Db.Field(0, "IN") == "Rowan; Lee|Linden; Max");
    CHECK(Db.Field(0, "ICN") == "JPX");
    // One place more, for the "/" of "508/521".
    std::string Classes = Db.Field(0, "CCL");
    Classes.erase(std::remove_if(Classes.begin(), Classes.end(),
				 [](const char c) { return c == '\r' || c == '\n'; }),
		  Classes.end());
    CHECK(Classes == "508521| 40406");
    CHECK(Db.Field(0, "ISD") == "19990105");
    CHECK(Db.Field(0, "REF") == "9800007");
    CHECK(Db.Field(1, "LOC") == "0701");
    CHECK(Db.Field(1, "ICL") == "");
    const std::string Words = Read(&Type, Db.Text(0));
    for (const char* Piece : { " 5900006 ", " 08900006 ", " CO2", " JP ", " 508/521 ",
			       " 40/406 ", " A47G 19/22 " }) {
      INFO(Piece << " in " << Words);
      CHECK(Words.find(Piece) != std::string::npos);
    }
    CHECK(Words.find("INVT") == std::string::npos);
    std::string Blank = Db.Text(0);
    Type.ReplaceWithSpace((CHR*)&Blank[0], (INT)Blank.size());
    CHECK(Blank.find("sub") == std::string::npos);
    CHECK(Blank.find("osaka") != std::string::npos);

    CHECK(Db.Present(&Type, 1, "B") == "(D990,008) PATN pending");
    CHECK(Db.Present(&Type, 0, "F") ==
	  "United States Patent 5,900,006\nTeapot with a layer of CO2 foam\n\n"
	  "Granted: January 5, 1999\nFiled: September 10, 1997\nApplication: 08900006\n"
	  "Inventors: Lee Rowan (Osaka, JP); Max Linden (OR)\n"
	  "Classes (US): 508/521, 40/406\nInternational: A47G 19/22\n\n"
	  "Abstract\n\nTea & <milk>.\n\n"
	  "Claims\n\n1. A pot:\n  a wall\n\n2. The pot of claims 1 with a lid.\n\n"
	  "Description\n\nUSE\n\nPour.\n\n____\na  b\n  c\n\nDrink.\n\n"
	  "Cited documents (1)\n\n- US 9,800,007, Birch, December 1978\n");
    const std::string Page = Db.Present(&Type, 0, "F", HtmlRecordSyntax);
    for (const char* Piece : { "<p>Tea &amp; &lt;milk&gt;.</p>", "CO<sub>2</sub>",
			       "<pre>____\na  b\n  c</pre>",
			       "<div class=\"claim depends\">2. The pot" }) {
      INFO(Piece << " in " << Page);
      CHECK(Page.find(Piece) != std::string::npos);
    }
  }
}

TEST_CASE("USPTO has the pages of USPAT for older patents", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  USPAT Old(&Db);
  Db.ReadFile(&Type, "PATN\nWKU  059000064\nSRC  8\nAPN  9000065\nTTL  Teapot\n"
	      "ABST\nPAL  Warm.\n");
  REQUIRE(Db.Records.size() == 1);
  for (const char* Syntax : { SutrsRecordSyntax, HtmlRecordSyntax }) {
    const std::string Page = Db.Present(&Type, 0, "CLASSIC", Syntax);
    CHECK(Page.find("Teapot") != std::string::npos);
    CHECK(Page == Db.Present(&Old, 0, "F", Syntax));
  }
  CHECK(Db.Present(&Type, 0, "SOURCE").substr(0, 9) == "PATN\nWKU ");
}

TEST_CASE("USPTO finds older patents in a file larger than its buffer", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  std::string All = "HHHHHT\r\n";
  for (int x = 0; x < 250; x++)
    All += "PATN\r\nWKU  0" + std::to_string(5000000 + x) + "1\r\nABST\r\nPAL  " +
      std::string(10000 + x, 'x') + "\r\n";
  Db.ReadFile(&Type, All);
  REQUIRE(Db.Records.size() == 250);
  for (int x : { 0, 100, 101, 102, 249 })
    CHECK(Db.Present(&Type, x, "PN").find(std::to_string(5000000 + x)) !=
	  std::string::npos);
}

TEST_CASE("USPTO writes the older classes in XML with a sign between", "[uspto]") {
  SCHEMADB Db;
  USPTO Type(&Db);
  CHECK(Read(&Type, "<classification-national><country>US</country>"
	     "<main-classification> 40406</main-classification><further-classification>"
	     "3405225</further-classification></classification-national>") ==
	" US 40/406 340/522.5 ");
  CHECK(Read(&Type, "<B510><B511><PDAT>G09F 1900</PDAT></B511></B510><B520><B521>"
	     "<PDAT> 40406</PDAT></B521></B520>") == " G09F 19/00 40/406 ");
  CHECK(Read(&Type, "<classification-locarno><main-classification>1303"
	     "</main-classification></classification-locarno>") == " 1303 ");
}
