#include "catch_amalgamated.hpp"

#include "isearch.hxx"
#include "dtreg.hxx"
#include "idbobj.hxx"
#include "xmlnorm.hxx"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <unistd.h>

namespace {

struct XMLFOLDER {
  std::string Path;
  XMLFOLDER() {
    char name[] = "/tmp/isearch2_test_xmlnorm_XXXXXX";
    REQUIRE(mkdtemp(name) != nullptr);
    Path = name;
  }
  ~XMLFOLDER() { std::filesystem::remove_all(Path); }
};

class XMLDB : public IDBOBJ {
public:
  std::string Stem;
  std::vector<RECORD> Records;
  void DfdtAddEntry(const DFD&) override {}
  INT IsStopWord(CHR*, INT) const override { return 0; }
  GPTYPE ParseWords(const STRING&, CHR*, INT, INT, GPTYPE*, INT) override { return 0; }
  void ComposeDbFn(STRING* Buffer, const CHR* Suffix) const override {
    *Buffer = (Stem + Suffix).c_str();
  }
  void DocTypeAddRecord(const RECORD& Record) override { Records.push_back(Record); }
};

std::string FieldValue(const RECORD& Record, const std::string& Text,
                       const char* Name) {
  DFT Fields;
  Record.GetDft(&Fields);
  for (INT i = 1; i <= Fields.GetTotalEntries(); ++i) {
    DF Field;
    Fields.GetEntry(i, &Field);
    STRING Found;
    Field.GetFieldName(&Found);
    if (Found.CaseEquals(Name)) {
      FCT Places;
      Field.GetFct(&Places);
      std::string Value;
      for (INT n = 1; n <= Places.GetTotalEntries(); ++n) {
        FC Place;
        Places.GetEntry(n, &Place);
        if (n > 1) Value += '|';
        Value += Text.substr(Record.GetRecordStart() + Place.GetFieldStart(),
                             Place.GetFieldEnd() - Place.GetFieldStart() + 1);
      }
      return Value;
    }
  }
  return "";
}

RECORD InputFile(const XMLFOLDER& Folder, const std::string& Contents) {
  std::ofstream Out(Folder.Path + "/a.xml", std::ios::binary);
  Out << Contents;
  Out.close();
  RECORD File;
  File.SetPathName(STRING((Folder.Path + "/").c_str()));
  File.SetFileName(STRING("a.xml"));
  File.SetDocumentType(STRING("XMLNORM"));
  return File;
}

std::string RecordText(const RECORD& Record) {
  STRING Name;
  Record.GetFullFileName(&Name);
  std::ifstream In((const CHR*)Name, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(In),
                     std::istreambuf_iterator<char>());
}

std::string Shown(PDOCTYPE Type, const RECORD& Record, const char* ElementSet) {
  RESULT Result;
  STRING Path, Name, Text;
  Record.GetPathName(&Path);
  Record.GetFileName(&Name);
  Result.SetPathName(Path);
  Result.SetFileName(Name);
  Result.SetRecordStart(Record.GetRecordStart());
  Result.SetRecordEnd(Record.GetRecordEnd());
  Type->Present(Result, STRING(ElementSet), &Text);
  return (const CHR*)Text;
}

class NAMESPACE_XML : public XMLNORM {
public:
  explicit NAMESPACE_XML(PIDBOBJ Db) : XMLNORM(Db) {}
protected:
  std::string MapField(const std::vector<NAME>& Path, bool Attribute,
                       bool FullPath) const override {
    if (!Attribute && Path.back().Local == "name") {
      if (Path.back().Uri == "urn:first") return "FIRST";
      if (Path.back().Uri == "urn:second") return "SECOND";
    }
    return XMLNORM::MapField(Path, Attribute, FullPath);
  }
};

class FULL_XMLDB : public XMLDB {
public:
  INT DfdtGetTotalEntries() const override { return 999; }
  void DfdtGetEntry(INT, DFD* Definition) const override {
    Definition->SetFieldName(STRING("TITLE"));
  }
};

} // namespace

TEST_CASE("XMLNORM searches the file itself", "[xmlnorm]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  const std::string Xml = "<?xml version=\"1.0\"?>\n<!DOCTYPE root [<!ENTITY co \"Acme\">]>\n"
    "<root><name lang=\"en\"> Hel&#108;o<br/>World</name>\n"
    "<p>See <a href=\"x>y\">this</a>, &co;</p><!-- <p>no</p> --></root>\n";
  RECORD File = InputFile(Folder, Xml);
  DTREG Registry(&Db);
  PDOCTYPE Type = Registry.GetDocTypePtr(STRING("XMLNORM"));
  Type->ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  CHECK_FALSE(std::filesystem::exists(Db.Stem + ".unpacked"));
  // Without what is before the root, such as names of entities.
  CHECK(Xml.substr(Record.GetRecordStart(), 6) == "<root>");
  CHECK(Record.GetRecordEnd() == Xml.size() - 2);
  const std::string Text = RecordText(Record);
  CHECK(Text == Xml);
  Type->ParseFields(&Record);
  CHECK(FieldValue(Record, Text, "NAME") == "Hel&#108;o<br/>World");
  CHECK(FieldValue(Record, Text, "ROOT.NAME") == "Hel&#108;o<br/>World");
  CHECK(FieldValue(Record, Text, "NAME@LANG") == "en");
  CHECK(FieldValue(Record, Text, "ROOT.NAME@LANG") == "en");
  // The attribute is no text of the paragraph.
  CHECK(FieldValue(Record, Text, "P") == "See|this</a>, &co;");
  CHECK(FieldValue(Record, Text, "A@HREF") == "x>y");

  std::string Root = Xml.substr(Record.GetRecordStart());
  Type->ReplaceWithSpace((PCHR)&Root[0], (INT)Root.size());
  CHECK(Root.substr(0, 43) == std::string(18, ' ') + "en   hel      o     world");
  CHECK(Root.find("no") == std::string::npos);
  CHECK(Root.find("href") == std::string::npos);
  CHECK(Root.find("en") != std::string::npos);

  CHECK(Shown(Type, Record, "F") == Xml);
  CHECK(Shown(Type, Record, "B") == "Hello World");
  CHECK(Shown(Type, Record, "p") == "See this, Acme");
  CHECK(Shown(Type, Record, "S") ==
        "NAME: Hello World\nNAME@LANG: en\nP: See this, Acme\nA@HREF: x>y\n");
}

TEST_CASE("XMLNORM: elements in one another and empty ones", "[xmlnorm]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  const std::string Xml = "<s><s>one</s> <s>two</s><t/><t> </t><t v=\"\">x</t>"
    "<title><i>Lake</i> <i>Constance</i></title></s>";
  RECORD File = InputFile(Folder, Xml);
  XMLNORM Type(&Db);
  Type.ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  Type.ParseFields(&Record);
  // Places of a field must not overlap.
  CHECK(FieldValue(Record, Xml, "S") ==
        "one</s> <s>two</s><t/><t> </t><t v=\"\">x</t>"
        "<title><i>Lake</i> <i>Constance");
  CHECK(FieldValue(Record, Xml, "S.S") == "one|two");
  CHECK(FieldValue(Record, Xml, "T") == "x");
  CHECK(FieldValue(Record, Xml, "T@V") == "");
  CHECK(Shown(&Type, Record, "B") == "Lake Constance");
  CHECK(Shown(&Type, Record, "S.S") == "one|two");
}

TEST_CASE("XMLNORM: tags and attributes in the text of an entity", "[xmlnorm]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  const std::string Xml = "<!DOCTYPE r [<!ENTITY e \"<b k='v'>bold</b>\">]>"
    "<r><a>left &e; right</a><c d=\"1\">end</c></r>";
  RECORD File = InputFile(Folder, Xml);
  XMLNORM Type(&Db);
  Type.ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  Type.ParseFields(&Record);
  CHECK(FieldValue(Record, Xml, "A") == "left &e; right");
  CHECK(FieldValue(Record, Xml, "B") == "");
  CHECK(FieldValue(Record, Xml, "B@K") == "");
  CHECK(FieldValue(Record, Xml, "C@D") == "1");
  CHECK(Shown(&Type, Record, "A") == "left bold right");
}

TEST_CASE("XMLNORM gives subclasses expanded namespace names", "[xmlnorm]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  RECORD File = InputFile(Folder,
    "<r xmlns:x=\"urn:first\" xmlns:y=\"urn:second\">"
    "<x:name>sun</x:name><y:name>moon</y:name></r>");
  NAMESPACE_XML Type(&Db);
  Type.ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  const std::string Text = RecordText(Record);
  Type.ParseFields(&Record);
  CHECK(FieldValue(Record, Text, "FIRST") == "sun");
  CHECK(FieldValue(Record, Text, "SECOND") == "moon");
}

TEST_CASE("XMLNORM rejects malformed XML and external entities", "[xmlnorm]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  XMLNORM Type(&Db);
  RECORD Broken = InputFile(Folder, "<root><item>broken</root>");
  Type.ParseRecords(Broken);
  CHECK(Db.Records.empty());
  RECORD External = InputFile(Folder,
    "<!DOCTYPE root [<!ENTITY x SYSTEM \"file:///etc/passwd\">]>"
    "<root>&x;</root>");
  Type.ParseRecords(External);
  CHECK(Db.Records.empty());
}

TEST_CASE("XMLNORM reads CDATA and refuses UTF-16", "[xmlnorm]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  const std::string Xml = "<root><title><![CDATA[blue & <gold>]]></title></root>";
  XMLNORM Type(&Db);
  Type.ParseRecords(InputFile(Folder, Xml));
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  Type.ParseFields(&Record);
  CHECK(FieldValue(Record, Xml, "TITLE") == "blue & <gold>");
  CHECK(Shown(&Type, Record, "TITLE") == "blue & <gold>");

  std::string Utf16("\xff\xfe", 2);
  for (char c : Xml) {
    Utf16 += c;
    Utf16 += '\0';
  }
  Type.ParseRecords(InputFile(Folder, Utf16));
  CHECK(Db.Records.size() == 1);
}

TEST_CASE("XMLNORM retains existing fields when the field table is full", "[xmlnorm]") {
  XMLFOLDER Folder;
  FULL_XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  RECORD File = InputFile(Folder,
    "<root><title>harbour</title><newfield>ocean</newfield></root>");
  XMLNORM Type(&Db);
  Type.ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  const std::string Text = RecordText(Record);
  Type.ParseFields(&Record);
  CHECK(FieldValue(Record, Text, "TITLE") == "harbour");
  CHECK(FieldValue(Record, Text, "NEWFIELD").empty());
}
