#include "schemadb.hxx"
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
  for (const char* Text : { "", "PATN\nWKU 1", "<html></html>" }) {
    MESSAGES Messages;
    Db.ReadFile(&Type, Text);
    CHECK(Db.Records.empty());
    CHECK(Messages.Out.str().find("there is no patent") != std::string::npos);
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
