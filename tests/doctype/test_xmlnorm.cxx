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
      FC Place;
      Places.GetEntry(1, &Place);
      return Text.substr(Place.GetFieldStart(),
                         Place.GetFieldEnd() - Place.GetFieldStart() + 1);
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

TEST_CASE("XMLNORM indexes decoded mixed content and attributes", "[xmlnorm]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  const std::string Xml =
    "<root><name lang=\"en\">Hel&#108;o<br/>World</name></root>";
  RECORD File = InputFile(Folder, Xml);
  DTREG Registry(&Db);
  PDOCTYPE Type = Registry.GetDocTypePtr(STRING("XMLNORM"));
  Type->ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  const std::string Text = RecordText(Record);
  Type->ParseFields(&Record);
  CHECK(FieldValue(Record, Text, "NAME") == "Hello World");
  CHECK(FieldValue(Record, Text, "NAME@LANG") == "en");
  CHECK(FieldValue(Record, Text, "ROOT.NAME") == "Hello World");

  RESULT Result;
  STRING Path, Name, Shown;
  Record.GetPathName(&Path);
  Record.GetFileName(&Name);
  Result.SetPathName(Path);
  Result.SetFileName(Name);
  Result.SetRecordStart(Record.GetRecordStart());
  Result.SetRecordEnd(Record.GetRecordEnd());
  Type->Present(Result, STRING("F"), &Shown);
  CHECK(std::string((const CHR*)Shown) == Xml);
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

TEST_CASE("XMLNORM decodes UTF-16 and CDATA into searchable fields", "[xmlnorm]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  const std::string Xml = "<root><title><![CDATA[blue & gold]]></title></root>";
  std::string Utf16("\xff\xfe", 2);
  for (char c : Xml) {
    Utf16 += c;
    Utf16 += '\0';
  }
  RECORD File = InputFile(Folder, Utf16);
  XMLNORM Type(&Db);
  Type.ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  const std::string Text = RecordText(Record);
  Type.ParseFields(&Record);
  CHECK(FieldValue(Record, Text, "TITLE") == "blue & gold");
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
