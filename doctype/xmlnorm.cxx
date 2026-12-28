#include <expat.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "isearch.hxx"
#include "common.hxx"
#include "xmlnorm.hxx"

namespace {

const char NamespaceSeparator = '\x1f';

struct FIELD {
  std::vector<XMLNORM::NAME> Path;
  size_t Start;
  size_t Length;
  bool Attribute;
};

struct ATTRIBUTE {
  std::vector<XMLNORM::NAME> Path;
  std::string Value;
};

struct DOCUMENT {
  std::string Text;
  std::vector<FIELD> Fields;
  std::vector<ATTRIBUTE> Attributes;
  std::vector<XMLNORM::NAME> Path;
  std::vector<size_t> Starts;
};

XMLNORM::NAME ExpandedName(const char* Name) {
  const std::string Value(Name);
  const size_t Separator = Value.find(NamespaceSeparator);
  if (Separator == std::string::npos) return { "", Value };
  return { Value.substr(0, Separator), Value.substr(Separator + 1) };
}

void XMLCALL StartElement(void* User, const XML_Char* Name,
                          const XML_Char** Attributes) {
  DOCUMENT& Doc = *static_cast<DOCUMENT*>(User);
  Doc.Path.push_back(ExpandedName(Name));
  Doc.Starts.push_back(Doc.Text.size());
  for (const XML_Char** Attribute = Attributes; *Attribute; Attribute += 2) {
    ATTRIBUTE Value = { Doc.Path, Attribute[1] };
    Value.Path.push_back(ExpandedName(Attribute[0]));
    Doc.Attributes.push_back(Value);
  }
}

void XMLCALL EndElement(void* User, const XML_Char*) {
  DOCUMENT& Doc = *static_cast<DOCUMENT*>(User);
  const size_t Start = Doc.Starts.back();
  size_t First = Start, End = Doc.Text.size();
  while (First < End && std::isspace((unsigned char)Doc.Text[First])) ++First;
  while (End > First && std::isspace((unsigned char)Doc.Text[End - 1])) --End;
  if (End > First)
    Doc.Fields.push_back({ Doc.Path, First, End - First, false });
  if (Doc.Path.back().Local == "br" && Doc.Text.size() == Start)
    Doc.Text += ' ';
  Doc.Starts.pop_back();
  Doc.Path.pop_back();
}

void XMLCALL Text(void* User, const XML_Char* Value, int Length) {
  static_cast<DOCUMENT*>(User)->Text.append(Value, (size_t)Length);
}

int XMLCALL ExternalEntity(XML_Parser, const XML_Char*, const XML_Char*,
                           const XML_Char*, const XML_Char*) {
  return XML_STATUS_ERROR;
}

bool Parse(const std::string& Input, DOCUMENT* Doc, std::string* Error) {
  XML_Parser Parser = XML_ParserCreateNS(nullptr, NamespaceSeparator);
  if (!Parser) {
    *Error = "cannot create XML parser";
    return false;
  }
  XML_SetUserData(Parser, Doc);
  XML_SetElementHandler(Parser, StartElement, EndElement);
  XML_SetCharacterDataHandler(Parser, Text);
  XML_SetExternalEntityRefHandler(Parser, ExternalEntity);
  XML_SetParamEntityParsing(Parser, XML_PARAM_ENTITY_PARSING_NEVER);
  size_t At = 0;
  bool Good = true;
  do {
    const size_t Length = std::min<size_t>(Input.size() - At, 65536);
    const bool Final = At + Length == Input.size();
    if (XML_Parse(Parser, Input.data() + At, (int)Length, Final) == XML_STATUS_ERROR) {
      *Error = std::string(XML_ErrorString(XML_GetErrorCode(Parser))) +
        " at line " + std::to_string(XML_GetCurrentLineNumber(Parser));
      Good = false;
      break;
    }
    At += Length;
  } while (At < Input.size());
  XML_ParserFree(Parser);
  if (!Good) return false;

  // Give each field its own text: adjacent elements can otherwise join two
  // words, and nested elements can begin or end inside an enclosing word.
  const std::string Body = Doc->Text;
  for (FIELD& Field : Doc->Fields) {
    Doc->Text += '\n';
    const size_t Start = Doc->Text.size();
    Doc->Text.append(Body, Field.Start, Field.Length);
    Field.Start = Start;
  }
  for (const ATTRIBUTE& Attribute : Doc->Attributes) {
    if (Attribute.Value.empty()) continue;
    Doc->Text += '\n';
    const size_t Start = Doc->Text.size();
    Doc->Text += Attribute.Value;
    Doc->Fields.push_back({ Attribute.Path, Start, Attribute.Value.size(), true });
  }
  if (Doc->Text.empty()) Doc->Text = " ";
  return true;
}

bool Read(const STRING& Name, std::string* Text) {
  std::ifstream Input((const CHR*)Name, std::ios::binary);
  if (!Input) return false;
  Text->assign(std::istreambuf_iterator<char>(Input),
               std::istreambuf_iterator<char>());
  return !Input.bad();
}

} // namespace

XMLNORM::XMLNORM(PIDBOBJ DbParent) : TEXTDOC(DbParent) {}

std::string
XMLNORM::MapField(const std::vector<NAME>& Path, bool Attribute,
                  bool FullPath) const {
  std::string Name;
  const size_t Count = Path.size() - (Attribute ? 1 : 0);
  for (size_t i = FullPath ? 0 : Count - 1; i < Count; ++i) {
    if (!Name.empty()) Name += '.';
    Name += FIELDDOC::FieldName(Path[i].Local);
  }
  if (Attribute) Name += '@' + FIELDDOC::FieldName(Path.back().Local);
  return Name;
}

void
XMLNORM::ParseRecords(const RECORD& FileRecord) {
  STRING Name;
  FileRecord.GetFullFileName(&Name);
  std::string Input, Error;
  DOCUMENT Doc;
  if (!Read(Name, &Input)) {
    std::cerr << "Not indexed: cannot read '" << Name << "'.\n";
    return;
  }
  if (!Parse(Input, &Doc, &Error)) {
    std::cerr << "Not indexed: '" << Name << "': " << Error << ".\n";
    return;
  }
  RECORD TextRecord;
  PFILE Output = CreateText(FileRecord, &TextRecord);
  if (!Output) return;
  const bool Good = fwrite(Doc.Text.data(), 1, Doc.Text.size(), Output) == Doc.Text.size();
  const int Closed = fclose(Output);
  if (!Good || Closed != 0) {
    std::cerr << "Not indexed: cannot write normalized XML for '" << Name << "'.\n";
    return;
  }
  AddRecord(TextRecord, 0, (GPTYPE)Doc.Text.size());
}

void
XMLNORM::ParseFields(PRECORD NewRecord) {
  STRING Path, Name;
  NewRecord->GetPathName(&Path);
  NewRecord->GetFileName(&Name);
  if (!OriginalFile(&Path, &Name)) return;
  Path.Cat(Name);
  std::string Input, Error, Stored;
  DOCUMENT Doc;
  STRING Sidecar;
  NewRecord->GetFullFileName(&Sidecar);
  if (!Read(Path, &Input) || !Parse(Input, &Doc, &Error) ||
      !Read(Sidecar, &Stored) || Stored != Doc.Text) {
    std::cerr << "Cannot parse XML fields for '" << Path
              << "'; reindex the original file.\n";
    return;
  }
  DFT Fields;
  std::set<std::string> Known;
  std::set<std::string> Rejected;
  bool TooMany = false;
  for (const FIELD& Value : Doc.Fields) {
    const std::string Short = MapField(Value.Path, Value.Attribute, false);
    const std::string Full = MapField(Value.Path, Value.Attribute, true);
    const std::string Names[] = { Short, Full };
    for (int i = 0; i < 2; ++i) {
      if (Names[i].empty() || (i == 1 && Full == Short)) continue;
      const STRING FieldName(Names[i].c_str());
      if (Rejected.count(Names[i])) continue;
      if (!Known.count(Names[i])) {
        DFD Definition;
        if (Db->DfdtGetTotalEntries() >= 999) {
          bool Found = false;
          for (INT n = 1; n <= Db->DfdtGetTotalEntries() && !Found; ++n) {
            STRING Existing;
            Db->DfdtGetEntry(n, &Definition);
            Definition.GetFieldName(&Existing);
            Found = Existing.Equals(FieldName);
          }
          if (!Found) {
            if (!TooMany)
              std::cerr << "Warning: more than 999 fields; XML text in fields such as "
                        << FieldName << " is only searchable without a field name.\n";
            TooMany = true;
            Rejected.insert(Names[i]);
            continue;
          }
        }
        Definition.SetFieldName(FieldName);
        Db->DfdtAddEntry(Definition);
        Known.insert(Names[i]);
      }
      FC Place;
      Place.SetFieldStart((GPTYPE)Value.Start);
      Place.SetFieldEnd((GPTYPE)(Value.Start + Value.Length - 1));
      FCT Places;
      Places.AddEntry(Place);
      DF Field;
      Field.SetFieldName(FieldName);
      Field.SetFct(Places);
      Fields.AddEntry(Field);
    }
  }
  NewRecord->SetDft(Fields);
}

void
XMLNORM::ReplaceWithSpace(PCHR Data, INT Length) {
  DOCTYPE::ReplaceWithSpace(Data, Length);
}

void
XMLNORM::Present(const RESULT& ResultRecord, const STRING& ElementSet,
                 PSTRING StringBuffer) {
  if (ElementSet.Equals("F")) {
    STRING Path, Name;
    ResultRecord.GetPathName(&Path);
    ResultRecord.GetFileName(&Name);
    if (OriginalFile(&Path, &Name)) {
      Path.Cat(Name);
      StringBuffer->ReadFile(Path);
      return;
    }
  }
  DOCTYPE::Present(ResultRecord, ElementSet, StringBuffer);
}

void
XMLNORM::Present(const RESULT& ResultRecord, const STRING& ElementSet,
                 const STRING&, PSTRING StringBuffer) {
  Present(ResultRecord, ElementSet, StringBuffer);
}
