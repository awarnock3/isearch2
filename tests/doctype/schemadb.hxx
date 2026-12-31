#ifndef SCHEMADB_HXX
#define SCHEMADB_HXX

// What the tests of document types for one schema of XML have in common.

#include "catch_amalgamated.hpp"

#include "isearch.hxx"
#include "dtreg.hxx"
#include "idbobj.hxx"
#include "schemadoc.hxx"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <unistd.h>


/// A database that keeps the records it gets, with a folder for its files.
class SCHEMADB : public IDBOBJ {
public:
  std::string Folder;
  std::vector<RECORD> Records;
  std::vector<std::string> Fields;

  SCHEMADB() {
    char Name[] = "/tmp/isearch2_test_schema_XXXXXX";
    REQUIRE(mkdtemp(Name) != nullptr);
    Folder = Name;
  }
  ~SCHEMADB() { std::filesystem::remove_all(Folder); }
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

  /// Makes the records of a file with this XML, and finds their fields.
  void ReadFile(DOCTYPE* Type, const std::string& Xml) {
    std::ofstream(Folder + "/a.xml", std::ios::binary) << Xml;
    RECORD File;
    File.SetPathName(STRING((Folder + "/").c_str()));
    File.SetFileName(STRING("a.xml"));
    File.SetDocumentType(STRING("SCHEMADOC"));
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
	Result += (Result.empty() ? "" : "|") + All.substr(Start, End - Start + 1);
      }
    }
    return Result;
  }
  /// A record as Isearch shows it.
  std::string Present(DOCTYPE* Type, const size_t Number, const char* ElementSet,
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

#endif
