#include "catch_amalgamated.hpp"

#include "isearch.hxx"
#include "dtreg.hxx"
#include "idbobj.hxx"
#include "idb.hxx"
#include "vidb.hxx"
#include "api_search.hxx"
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
  std::vector<DFD> Definitions;
  void DfdtAddEntry(const DFD& Definition) override { Definitions.push_back(Definition); }
  INT DfdtGetTotalEntries() const override { return (INT)Definitions.size(); }
  void DfdtGetEntry(INT Index, DFD* Definition) const override {
    *Definition = Definitions.at((size_t)Index - 1);
  }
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

TEST_CASE("FGDC indexes the original XML without an unpacked copy", "[fgdc]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><title>Ocean</title></idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  DTREG Registry(&Db);
  Registry.GetDocTypePtr(STRING("FGDC"))->ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  STRING Name;
  Db.Records[0].GetFullFileName(&Name);
  CHECK(std::string((const CHR*)Name) == Folder.Path + "/a.xml");
  CHECK_FALSE(std::filesystem::exists(Db.Stem + ".unpacked"));
}

TEST_CASE("FGDC rejects malformed XML rather than repairing tags", "[fgdc]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><title>broken</idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  DTREG Registry(&Db);
  Registry.GetDocTypePtr(STRING("FGDC"))->ParseRecords(File);
  CHECK(Db.Records.empty());
}

TEST_CASE("FGDC masks XML markup without joining words", "[fgdc]") {
  XMLDB Db;
  DTREG Registry(&Db);
  PDOCTYPE Type = Registry.GetDocTypePtr(STRING("FGDC"));
  std::string Text =
    "<metadata><title private=\"secret > hidden\">co<em>ast</em>"
    "<![CDATA[ ocean ]]><!-- comment --><br/>bird</title></metadata>";
  const size_t Length = Text.size();
  Text.push_back('\0');
  Type->ReplaceWithSpace(&Text[0], (INT)Length);
  CHECK(Text.size() == Length + 1);
  CHECK(Text.find("co") != std::string::npos);
  CHECK(Text.find("ast") != std::string::npos);
  CHECK(Text.find("ocean") != std::string::npos);
  CHECK(Text.find("bird") != std::string::npos);
  CHECK(Text.find("coast") == std::string::npos);
  CHECK(Text.find("metadata") == std::string::npos);
  CHECK(Text.find("secret") == std::string::npos);
  CHECK(Text.find("comment") == std::string::npos);
  CHECK(Text.find("cdata") == std::string::npos);
}

TEST_CASE("FGDC registers numeric fields and omits unknown values", "[fgdc]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><spdom><bounding><westbc>-120.5</westbc>"
    "<eastbc>45</eastbc><northbc>30</northbc><southbc>-10</southbc>"
    "</bounding></spdom><depthres>Unknown</depthres></idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  DTREG Registry(&Db);
  PDOCTYPE Type = Registry.GetDocTypePtr(STRING("FGDC"));
  Type->AddFieldDefs();
  Type->ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  Type->ParseFields(&Record);
  STRING FieldType;
  Db.FieldTypes.GetValue(STRING("WESTBC"), &FieldType);
  CHECK(FieldType.CaseEquals("num"));
  bool NumericDefinition = false;
  for (const DFD& Definition : Db.Definitions) {
    STRING Name, Kind;
    Definition.GetFieldName(&Name);
    Definition.GetFieldType(&Kind);
    if (Name == "WESTBC") NumericDefinition = Kind.CaseEquals("num");
  }
  CHECK(NumericDefinition);
  CHECK(FieldValue(Record, RecordText(Record), "WESTBC") == "-120.5");
  CHECK(FieldValue(Record, RecordText(Record), "DEPTHRES").empty());
}

TEST_CASE("FGDC numeric values survive reopening the database", "[fgdc]") {
  XMLFOLDER Folder;
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><spdom><bounding><westbc>-120.5</westbc>"
    "<eastbc>45</eastbc><northbc>30</northbc><southbc>-10</southbc>"
    "</bounding></spdom><depthres>Unknown</depthres></idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  {
    IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
    Db.KillAll();
    Db.SetGlobalDocType(STRING("FGDC"));
    Db.AddRecord(File);
    Db.Index();
    CHECK(Db.GetTotalRecords() == 1);
    STRING Kind;
    Db.FieldTypes.GetValue(STRING("WESTBC"), &Kind);
    CHECK(Kind.CaseEquals("num"));
    bool Persistable = false;
    for (INT i = 1; i <= Db.DfdtGetTotalEntries(); ++i) {
      DFD Definition;
      STRING Name;
      Db.DfdtGetEntry(i, &Definition);
      Definition.GetFieldName(&Name);
      if (Name == "WESTBC") {
        Definition.GetFieldType(&Kind);
        Persistable = Kind.CaseEquals("num");
      }
    }
    CHECK(Persistable);
    Db.FlushFiles();
  }
  IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
  CHECK(Db.GetTotalRecords() == 1);
  STRING StoredType;
  Db.FieldTypes.GetValue(STRING("WESTBC"), &StoredType);
  CHECK(StoredType.CaseEquals("num"));
  PIRSET NumericHits = Db.MainIndex->NumericSearch(-120.5, -120.5, STRING("WESTBC"), 3);
  REQUIRE(NumericHits != nullptr);
  CHECK(NumericHits->GetTotalEntries() == 1);
  delete NumericHits;
  SQUERY Query;
  Query.SetTerm(STRING("WESTBC/-120.5"));
  PIRSET Hits = Db.Search(Query);
  REQUIRE(Hits != nullptr);
  CHECK(Hits->GetTotalEntries() == 1);
  delete Hits;
  Query.SetTerm(STRING("WESTBC/10"));
  Hits = Db.Search(Query);
  REQUIRE(Hits != nullptr);
  CHECK(Hits->GetTotalEntries() == 0);
  delete Hits;
}

TEST_CASE("FGDC bounding boxes crossing the date line overlap both sides", "[fgdc]") {
  XMLFOLDER Folder;
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><spdom><bounding><westbc>170</westbc>"
    "<eastbc>-170</eastbc><northbc>20</northbc><southbc>-20</southbc>"
    "</bounding></spdom></idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
  Db.KillAll();
  const char* Engine = GENERATE("isearch", "fts5");
  REQUIRE(Db.SetEngine(STRING(Engine), GDT_TRUE, GDT_FALSE));
  Db.SetGlobalDocType(STRING("FGDC"));
  Db.AddRecord(File);
  Db.Index();
  PIRSET East = Db.MainIndex->BoundingRectangle(10, -10, 175, 179);
  REQUIRE(East != nullptr);
  CHECK(East->GetTotalEntries() == 1);
  delete East;
  PIRSET West = Db.MainIndex->BoundingRectangle(10, -10, -179, -175);
  REQUIRE(West != nullptr);
  CHECK(West->GetTotalEntries() == 1);
  delete West;
  PIRSET Middle = Db.MainIndex->BoundingRectangle(10, -10, -5, 5);
  REQUIRE(Middle != nullptr);
  CHECK(Middle->GetTotalEntries() == 0);
  delete Middle;
  PIRSET Across = Db.MainIndex->BoundingRectangle(10, -10, 175, -175);
  REQUIRE(Across != nullptr);
  CHECK(Across->GetTotalEntries() == 1);
  delete Across;
  Db.FlushFiles();
  SQUERY Query;
  Query.SetTerm(STRING("BOUNDING/10,-10,175,179"));
  PIRSET Queried = Db.Search(Query);
  REQUIRE(Queried != nullptr);
  CHECK(Queried->GetTotalEntries() == 1);
  delete Queried;
}

TEST_CASE("FGDC incomplete bounding boxes do not combine coordinates", "[fgdc]") {
  XMLFOLDER Folder;
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><spdom>"
    "<bounding><westbc>-130</westbc><northbc>40</northbc>"
    "<eastbc>-120</eastbc></bounding>"
    "<bounding><westbc>170</westbc><northbc>20</northbc>"
    "<eastbc>-170</eastbc><southbc>-20</southbc></bounding>"
    "</spdom></idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
  Db.KillAll();
  const char* Engine = GENERATE("isearch", "fts5");
  REQUIRE(Db.SetEngine(STRING(Engine), GDT_TRUE, GDT_FALSE));
  Db.SetGlobalDocType(STRING("FGDC"));
  Db.AddRecord(File);
  Db.Index();
  PIRSET FalseBox = Db.MainIndex->BoundingRectangle(10, -10, -129, -121);
  REQUIRE(FalseBox != nullptr);
  CHECK(FalseBox->GetTotalEntries() == 0);
  delete FalseBox;
  PIRSET RealBox = Db.MainIndex->BoundingRectangle(10, -10, 175, 179);
  REQUIRE(RealBox != nullptr);
  CHECK(RealBox->GetTotalEntries() == 1);
  delete RealBox;
  Db.FlushFiles();
}

TEST_CASE("FGDC coordinates outside bounding do not form a box", "[fgdc]") {
  XMLFOLDER Folder;
  RECORD File = InputFile(Folder,
    "<metadata><westbc>-130</westbc><northbc>40</northbc>"
    "<eastbc>-120</eastbc><southbc>30</southbc></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
  Db.KillAll();
  Db.SetGlobalDocType(STRING("FGDC"));
  Db.AddRecord(File);
  Db.Index();
  PIRSET Hits = Db.MainIndex->BoundingRectangle(39, 31, -129, -121);
  REQUIRE(Hits != nullptr);
  CHECK(Hits->GetTotalEntries() == 0);
  delete Hits;
  Db.FlushFiles();
}

TEST_CASE("FGDC numeric values remain searchable after appending a file", "[fgdc]") {
  XMLFOLDER Folder;
  RECORD First = InputFile(Folder,
    "<metadata><idinfo><spdom><bounding><westbc>-120</westbc>"
    "</bounding></spdom></idinfo></metadata>");
  First.SetDocumentType(STRING("FGDC"));
  {
    IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
    Db.KillAll();
    Db.SetGlobalDocType(STRING("FGDC"));
    Db.AddRecord(First);
    Db.Index();
    Db.FlushFiles();
  }
  std::ofstream SecondFile(Folder.Path + "/b.xml");
  SecondFile << "<metadata><idinfo><spdom><bounding><westbc>-90</westbc>"
                "</bounding></spdom></idinfo></metadata>";
  SecondFile.close();
  RECORD Second = First;
  Second.SetFileName(STRING("b.xml"));
  {
    IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
    Db.AddRecord(Second);
    Db.Index();
    Db.FlushFiles();
  }
  IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
  PIRSET Old = Db.MainIndex->NumericSearch(-120, -120, STRING("WESTBC"), 3);
  REQUIRE(Old != nullptr);
  CHECK(Old->GetTotalEntries() == 1);
  delete Old;
  PIRSET New = Db.MainIndex->NumericSearch(-90, -90, STRING("WESTBC"), 3);
  REQUIRE(New != nullptr);
  CHECK(New->GetTotalEntries() == 1);
  delete New;
  const struct { double Key; INT Relation; int Count; } Cases[] = {
    {-120, ZRelLT, 0}, {-120, ZRelLE, 1}, {-120, ZRelGT, 1},
    {-90, ZRelGE, 1}, {-90, ZRelGT, 0}, {-100, ZRelLT, 1},
    {-100, ZRelGT, 1}, {-100, ZRelEQ, 0}
  };
  for (const auto& Case : Cases) {
    INFO("key " << Case.Key << " relation " << Case.Relation);
    PIRSET Hits = Db.MainIndex->NumericSearch(Case.Key, Case.Key, STRING("WESTBC"), Case.Relation);
    REQUIRE(Hits != nullptr);
    CHECK(Hits->GetTotalEntries() == Case.Count);
    delete Hits;
  }
}

TEST_CASE("FGDC numeric search finds repeated boundary values", "[fgdc]") {
  XMLFOLDER Folder;
  RECORD File = InputFile(Folder,
    "<records><metadata><westbc>-120</westbc></metadata>"
    "<metadata><westbc>-120</westbc></metadata>"
    "<metadata><westbc>-90</westbc></metadata></records>");
  File.SetDocumentType(STRING("FGDC"));
  IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
  Db.KillAll();
  Db.SetGlobalDocType(STRING("FGDC"));
  Db.AddRecord(File);
  Db.Index();
  PIRSET Equal = Db.MainIndex->NumericSearch(-120, -120, STRING("WESTBC"), ZRelEQ);
  REQUIRE(Equal != nullptr);
  CHECK(Equal->GetTotalEntries() == 2);
  delete Equal;
  PIRSET Above = Db.MainIndex->NumericSearch(-120, -120, STRING("WESTBC"), ZRelGT);
  REQUIRE(Above != nullptr);
  CHECK(Above->GetTotalEntries() == 1);
  delete Above;
  Db.FlushFiles();
}

TEST_CASE("FGDC searches fail when any indexed source changes", "[fgdc]") {
  XMLFOLDER Folder;
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><title>Ocean</title></idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  {
    IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
    Db.KillAll();
    Db.SetGlobalDocType(STRING("FGDC"));
    Db.AddRecord(File);
    Db.Index();
    Db.FlushFiles();
  }
  IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
  SQUERY Query;
  Query.SetTerm(STRING("Ocean"));
  PIRSET Before = Db.Search(Query);
  REQUIRE(Before != nullptr);
  CHECK(Before->GetTotalEntries() == 1);
  delete Before;
  {
    std::ofstream Out(Folder.Path + "/a.xml", std::ios::app);
    Out << " ";
  }
  PIRSET After = Db.Search(Query);
  CHECK(After == nullptr);
  delete After;
  ApiConfig Config;
  Config.db_path = Folder.Path.c_str();
  ApiRequest Request;
  Request.database = "db";
  Request.q = "Ocean";
  ApiSearchMeta Meta;
  std::vector<ApiHit> ApiHits;
  STRING Detail;
  CHECK(ExecuteSearch(Request, Config, Meta, ApiHits, Detail) == 500);
  CHECK(Detail.Search("rebuild") != 0);
  CHECK(ApiHits.empty());
}

TEST_CASE("FGDC virtual search rejects stale nonmatching sources", "[fgdc]") {
  XMLFOLDER Folder;
  RECORD First = InputFile(Folder,
    "<metadata><idinfo><title>Ocean</title></idinfo></metadata>");
  First.SetDocumentType(STRING("FGDC"));
  std::ofstream SecondFile(Folder.Path + "/b.xml");
  SecondFile << "<metadata><idinfo><title>Desert</title></idinfo></metadata>";
  SecondFile.close();
  RECORD Second = First;
  Second.SetFileName(STRING("b.xml"));
  {
    IDB Db(STRING(Folder.Path.c_str()), STRING("first"));
    Db.KillAll();
    Db.SetGlobalDocType(STRING("FGDC"));
    Db.AddRecord(First);
    Db.Index();
    Db.FlushFiles();
  }
  {
    IDB Db(STRING(Folder.Path.c_str()), STRING("second"));
    Db.KillAll();
    Db.SetGlobalDocType(STRING("FGDC"));
    Db.AddRecord(Second);
    Db.Index();
    Db.FlushFiles();
  }
  std::ofstream Virtual(Folder.Path + "/all.vdb");
  Virtual << "first\nsecond\n";
  Virtual.close();
  VIDB Db(STRING(Folder.Path.c_str()), STRING("all"));
  SQUERY Query;
  Query.SetTerm(STRING("Ocean"));
  PIRSET Before = Db.Search(Query);
  REQUIRE(Before != nullptr);
  CHECK(Before->GetTotalEntries() == 1);
  delete Before;
  {
    std::ofstream Out(Folder.Path + "/b.xml", std::ios::app);
    Out << " ";
  }
  PIRSET Or = Db.Search(Query);
  CHECK(Or == nullptr);
  delete Or;
  PIRSET And = Db.AndSearch(Query);
  CHECK(And == nullptr);
  delete And;
}

TEST_CASE("FGDC searches fail when source or snapshot metadata is missing", "[fgdc]") {
  XMLFOLDER Folder;
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><title>Ocean</title></idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  {
    IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
    Db.KillAll();
    Db.SetGlobalDocType(STRING("FGDC"));
    Db.AddRecord(File);
    Db.Index();
    Db.FlushFiles();
  }
  SECTION("source deleted") {
    REQUIRE(std::filesystem::remove(Folder.Path + "/a.xml"));
  }
  SECTION("snapshot missing") {
    REQUIRE(std::filesystem::remove(Folder.Path + "/db.fgdc-sources"));
  }
  SECTION("snapshot corrupted") {
    std::ofstream Out(Folder.Path + "/db.fgdc-sources", std::ios::trunc);
    Out << "broken";
  }
  SECTION("snapshot from the old numeric index format") {
    std::fstream Out(Folder.Path + "/db.fgdc-sources",
                     std::ios::in | std::ios::out | std::ios::binary);
    REQUIRE(Out.good());
    Out.write("FGDCSRC1", 8);
  }
  SECTION("indexing interrupted") {
    std::ofstream Out(Folder.Path + "/db.fgdc-pending");
  }
  IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
  SQUERY Query;
  Query.SetTerm(STRING("Ocean"));
  PIRSET Hits = Db.AndSearch(Query);
  CHECK(Hits == nullptr);
  delete Hits;
}

TEST_CASE("FGDC both engines index words but not markup", "[fgdc]") {
  XMLFOLDER Folder;
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><title private=\"secrettoken &#x68;&#x69;&#x64;&#x64;&#x65;&#x6e;\">"
    "mar<em>itime</em> shore</title></idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  const char* Engine = GENERATE("isearch", "fts5");
  {
    IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
    Db.KillAll();
    REQUIRE(Db.SetEngine(STRING(Engine), GDT_TRUE, GDT_FALSE));
    Db.SetGlobalDocType(STRING("FGDC"));
    Db.AddRecord(File);
    Db.Index();
    Db.FlushFiles();
  }
  IDB Db(STRING(Folder.Path.c_str()), STRING("db"));
  const std::pair<const char*, int> Cases[] = {
    {"TITLE/mar", 1}, {"TITLE/itime", 1}, {"TITLE/maritime", 0},
    {"secrettoken", 0}, {"hidden", 0}, {"metadata", 0}, {"em", 0}
  };
  for (const auto& Case : Cases) {
    INFO("engine " << Engine << ", query " << Case.first);
    SQUERY Query;
    Query.SetTerm(STRING(Case.first));
    PIRSET Hits = Db.Search(Query);
    REQUIRE(Hits != nullptr);
    CHECK(Hits->GetTotalEntries() == Case.second);
    delete Hits;
  }
}

TEST_CASE("FGDC keeps source offsets for multiple metadata records", "[fgdc]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  const std::string Xml =
    "<records><metadata/><metadata><title>Ocean</title></metadata></records>";
  RECORD File = InputFile(Folder, Xml);
  File.SetDocumentType(STRING("FGDC"));
  DTREG Registry(&Db);
  PDOCTYPE Type = Registry.GetDocTypePtr(STRING("FGDC"));
  Type->ParseRecords(File);
  REQUIRE(Db.Records.size() == 2);
  CHECK(Xml.substr(Db.Records[0].GetRecordStart(),
                   Db.Records[0].GetRecordEnd() - Db.Records[0].GetRecordStart() + 1)
        == "<metadata/>");
  CHECK(Xml.substr(Db.Records[1].GetRecordStart(),
                   Db.Records[1].GetRecordEnd() - Db.Records[1].GetRecordStart() + 1)
        == "<metadata><title>Ocean</title></metadata>");
  RECORD Record = Db.Records[1];
  Type->ParseFields(&Record);
  CHECK(FieldValue(Record, Xml, "TITLE") == "Ocean");
}

TEST_CASE("FGDC indexes element fields without formatting or attributes", "[fgdc]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><citation><citeinfo><title>Sea <em>bird</em>"
    "<br/>survey</title></citeinfo></citation><ptcontac><cntinfo>"
    "<cntper id=\"private\">Sarah Ann Thompson</cntper>"
    "</cntinfo></ptcontac></idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  DTREG Registry(&Db);
  PDOCTYPE Type = Registry.GetDocTypePtr(STRING("FGDC"));
  REQUIRE(Type != nullptr);
  Type->ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  const std::string Text = RecordText(Record);
  Type->ParseFields(&Record);
  CHECK(FieldValue(Record, Text, "CNTPER") == "Sarah Ann Thompson");
  CHECK(FieldValue(Record, Text, "TITLE") == "Sea <em>bird</em><br/>survey");
  CHECK(FieldValue(Record, Text, "EM").empty());
  CHECK(FieldValue(Record, Text, "BR").empty());
  CHECK(FieldValue(Record, Text, "@ID").empty());
  CHECK(FieldValue(Record, Text, "CNTPER@ID").empty());
}

TEST_CASE("FGDC shows readable text, and the XML only for F", "[fgdc]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  const std::string Xml = "<metadata><idinfo><citation><citeinfo><origin>USGS</origin>"
    "<title>Water &amp; Power of &#233;t&#233; <b>bold</b></title></citeinfo>"
    "</citation><keywords><theme><themekey>a</themekey><themekey>b &lt; c</themekey>"
    "</theme></keywords></idinfo></metadata>";
  RECORD File = InputFile(Folder, Xml);
  File.SetDocumentType(STRING("FGDC"));
  DTREG Registry(&Db);
  PDOCTYPE Type = Registry.GetDocTypePtr(STRING("FGDC"));
  Type->ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  const RECORD Record = Db.Records[0];
  const std::string Title = "Water & Power of \xC3\xA9t\xC3\xA9 bold";
  CHECK(Shown(Type, Record, "TITLE") == Title);
  CHECK(Shown(Type, Record, "THEMEKEY") == "a|b < c");
  CHECK(Shown(Type, Record, "S") == "ORIGIN: USGS\nTITLE: " + Title +
	"\nTHEMEKEY: a\nTHEMEKEY: b < c\n");
  CHECK(Shown(Type, Record, "F") == Xml);
}

TEST_CASE("FGDC handles an unrecognized attribute on the root element", "[fgdc]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  RECORD File = InputFile(Folder,
    "<metadata unexpected=\"value\"><idinfo><title>Ocean</title>"
    "</idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  DTREG Registry(&Db);
  PDOCTYPE Type = Registry.GetDocTypePtr(STRING("FGDC"));
  Type->ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  const std::string Text = RecordText(Record);
  Type->ParseFields(&Record);
  CHECK(FieldValue(Record, Text, "TITLE") == "Ocean");
  CHECK(FieldValue(Record, Text, "@UNEXPECTED").empty());
}

TEST_CASE("FGDC indexes ERDDAP extension elements", "[fgdc]") {
  XMLFOLDER Folder;
  XMLDB Db;
  Db.Stem = Folder.Path + "/db";
  RECORD File = InputFile(Folder,
    "<metadata><idinfo><datsetid>ocean123</datsetid>"
    "<CI_OnlineResource><linkage>https://example.test/data</linkage>"
    "</CI_OnlineResource></idinfo></metadata>");
  File.SetDocumentType(STRING("FGDC"));
  DTREG Registry(&Db);
  PDOCTYPE Type = Registry.GetDocTypePtr(STRING("FGDC"));
  Type->ParseRecords(File);
  REQUIRE(Db.Records.size() == 1);
  RECORD Record = Db.Records[0];
  const std::string Text = RecordText(Record);
  Type->ParseFields(&Record);
  CHECK(FieldValue(Record, Text, "DATSETID") == "ocean123");
  CHECK(FieldValue(Record, Text, "LINKAGE") == "https://example.test/data");
}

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
