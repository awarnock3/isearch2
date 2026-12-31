/*@@@
File:           fgdc.cxx
Description:    FGDC geospatial metadata
@@@*/

#include <expat.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>

#include "isearch.hxx"
#include "fgdc.hxx"

// FGDC-STD-001-1998 schema, with ERDDAP extensions and inline markup.
// The standard names and kinds come from the FGDC XML schema:
// https://github.com/ckan/ckanext-spatial/tree/master/ckanext/spatial/validation/xml/fgdc
static const SCHEMADOC::SCHEMA Schema = {
  // GROUP
  "albers altsys arcsys attr attracc attrdomv "
  "attrvai availabl azimequi bounding browse citation "
  "citeinfo cntaddr cntinfo cntorgp cntperp codesetd "
  "computer coordrep crossref dataqual depthsys descript "
  "detailed dialinst digform digtinfo digtopt distbrep "
  "distinfo distrib dsgpoly dsgpolyo dsgpolyx eainfo "
  "edom enttyp equicon equirect geodetic geograph "
  "gnomonic gridsys grngpoin gvnsp horizpa horizsys "
  "idinfo keywords lamberta lambertc lineage local "
  "localp lworkcit mapproj mapprojp mdattim mercator "
  "metadata metainfo metc metextns metsi miller "
  "modsak networka obqlazim obqlpt obqmerc offoptn "
  "onlinopt orthogr overview place planar planci "
  "polarst polycon posacc proccont procstep ptcontac "
  "ptvctinf pubinfo qattracc qhorizpa qvertpa rastinfo "
  "rdom reccap rngdates robinson sdtsterm secinfo "
  "serinfo sinusoid sngdate spaceobq spcs spdoinfo "
  "spdom spref srccite srcinfo srctime status "
  "stdorder stereo stratum temporal theme timeinfo "
  "timeperd transmer ups utm vdgrin vertacc "
  "vertdef vpfinfo vpfterm CI_OnlineResource origin_cntinfo plainsid "
  "publish_cntinfo sdtstrm "
  ,
  // TEXT
  "absres abstract accconst accinstr address addrtype "
  "altdatum altenc altres altunits arczone attracce "
  "attraccr attraccv attrdef attrdefs attrlabl attrmfrq "
  "attrmres attrunit attrva attrvae azimangl azimptl "
  "bearrefd bearrefm bearres bearunit begdate begdatea "
  "begtime browsed browsen browset caldate city "
  "cloud cntemail cntfax cntinst cntorg cntper "
  "cntpos cnttdd cntvoice codesetn codesets colcount "
  "compat complete compress country current custom "
  "datacred denflat depthdn depthdu depthem depthres "
  "dialfile dialtel direct distliab distres eadetcit "
  "eaover eastbc edition edomv edomvd edomvds "
  "ellips enddate enddatea endtime enttypd enttypds "
  "enttypl feast fees filedec fnorth formcont "
  "formname formspec formverd formvern geoform geogunit "
  "gridsysn gring gringlat gringlon heightpt highbps "
  "horizdn horizpae horizpar horizpav hours indspref "
  "issue landsat latprjc latprjo latres localdes "
  "localgeo localpd localpgi logic longcm longpc "
  "longres lowbps mapprojn metac metd metfrd "
  "metprof metrd metsc metscs metshd metstdn "
  "metstdv mettc metuc native networkr nondig "
  "northbc numdata numstop obqllat obqllong offmedia "
  "oncomp onlink ordering ordres origin othercit "
  "othergrd otherprj parity pathnum placekey placekt "
  "plance plandu postal procdate procdesc proctime "
  "progress ptvctcnt pubdate publish pubplace pubtime "
  "purpose rasttype rdommax rdommin recden recdenu "
  "recfmt resdesc rowcount sdtstype secclass sechandl "
  "secsys semiaxis sername sfctrlin sfctrmer sfequat "
  "sfprjorg southbc spcszone srccitea srccontr srccurr "
  "srcprod srcscale srcused state stdparll stratkey "
  "stratkt supplinf svlong techpreq tempkey tempkt "
  "themekey themekt time title transize turnarnd "
  "typesrc udom update upszone useconst utmzone "
  "vertacce vertaccr vertaccv vpflevel vpftype vrtcount "
  "westbc cvaltype datsetid description function instflnm "
  "instshnm linkage missname name platflnm platfsnm "
  "sdtstyp "
  ,
  // INLINE
  "b div em i p small "
  "span strong sub sup u "
  ,
  // VALUE
  ""
  ,
  // EMPTY
  "br "
  ,
  "", // attributes
  "", // numeric fields are defined below
  ""  // dates are indexed as text
};


FGDC::FGDC(PIDBOBJ DbParent)
  : SCHEMADOC(DbParent, "FGDC", Schema, { "metadata" }) {
}

namespace {

const std::set<std::string> NumericFields = {
  "ABSRES", "ALTRES", "ATTRACCV", "ATTRMRES", "AZIMANGL", "AZIMPTL",
  "BEARREFD", "BEARRES", "COLCOUNT", "DENFLAT", "DEPTHRES", "EASTBC",
  "FEAST", "FNORTH", "GRINGLAT", "GRINGLON", "HEIGHTPT", "HORIZPAV",
  "LATPRJC", "LATPRJO", "LATRES", "LONGCM", "LONGPC", "LONGRES",
  "NORTHBC", "OBQLLAT", "OBQLLONG", "PATHNUM", "PTVCTCNT", "RDOMMAX",
  "RDOMMIN", "RECDEN", "ROWCOUNT", "SEMIAXIS", "SFCTRLIN", "SFCTRMER",
  "SFEQUAT", "SFPRJORG", "SOUTHBC", "SRCSCALE", "STDPARLL", "SVLONG",
  "TRANSIZE", "VERTACCV", "VRTCOUNT", "WESTBC"
};

bool NumericValue(const std::string& Text) {
  char* End = nullptr;
  errno = 0;
  const double Value = std::strtod(Text.c_str(), &End);
  return End != Text.c_str() && *End == '\0' &&
    errno != ERANGE && std::isfinite(Value);
}

struct FGDC_FIELD {
  std::vector<XMLNORM::NAME> Path;
  size_t Start;
  size_t End;
};

struct FGDC_ENTRY {
  size_t Start;
  size_t End;
  std::vector<FGDC_FIELD> Fields;
};

} // namespace

struct FGDC_FILE {
  std::string Name;
  std::string Xml;
  std::vector<FGDC_ENTRY> Entries;	// in their order in the file
};

namespace {

struct READER {
  XML_Parser Parser;
  std::vector<XMLNORM::NAME> Path;
  std::vector<size_t> Starts;
  std::vector<FGDC_ENTRY> Entries;
  bool InRecord = false;
  size_t RecordDepth = 0;
  FGDC_ENTRY Record;
};

void XMLCALL StartElement(void* User, const XML_Char* Name, const XML_Char**) {
  READER& Reader = *static_cast<READER*>(User);
  const std::string Expanded(Name);
  const size_t Separator = Expanded.find('\x1f');
  Reader.Path.push_back(Separator == std::string::npos
    ? XMLNORM::NAME{"", Expanded}
    : XMLNORM::NAME{Expanded.substr(0, Separator), Expanded.substr(Separator + 1)});
  const size_t Start = (size_t)XML_GetCurrentByteIndex(Reader.Parser);
  Reader.Starts.push_back(Start + (size_t)XML_GetCurrentByteCount(Reader.Parser));
  if (!Reader.InRecord && Reader.Path.back().Local == "metadata") {
    Reader.InRecord = true;
    Reader.RecordDepth = Reader.Path.size();
    Reader.Record = FGDC_ENTRY();
    Reader.Record.Start = Start;
  }
}

void XMLCALL EndElement(void* User, const XML_Char*) {
  READER& Reader = *static_cast<READER*>(User);
  const size_t End = (size_t)XML_GetCurrentByteIndex(Reader.Parser);
  const size_t Length = (size_t)XML_GetCurrentByteCount(Reader.Parser);
  if (Reader.InRecord) {
    if (End > Reader.Starts.back())
      Reader.Record.Fields.push_back({Reader.Path, Reader.Starts.back(), End});
    if (Reader.Path.size() == Reader.RecordDepth) {
      Reader.Record.End = End + Length;
      Reader.Entries.push_back(Reader.Record);
      Reader.InRecord = false;
    }
  }
  Reader.Starts.pop_back();
  Reader.Path.pop_back();
}

int XMLCALL ExternalEntity(XML_Parser, const XML_Char*, const XML_Char*,
                           const XML_Char*, const XML_Char*) {
  return XML_STATUS_ERROR;
}

bool ReadFgdcXml(const STRING& FileName, std::string* Xml,
             std::vector<FGDC_ENTRY>* Entries, std::string* Error) {
  std::ifstream Input((const CHR*)FileName, std::ios::binary);
  if (!Input) {
    *Error = "cannot read file";
    return false;
  }
  Xml->assign(std::istreambuf_iterator<char>(Input), std::istreambuf_iterator<char>());
  if (Input.bad()) {
    *Error = "cannot read file";
    return false;
  }
  READER Reader;
  Reader.Parser = XML_ParserCreateNS(nullptr, '\x1f');
  if (!Reader.Parser) {
    *Error = "cannot create XML parser";
    return false;
  }
  XML_SetUserData(Reader.Parser, &Reader);
  XML_SetElementHandler(Reader.Parser, StartElement, EndElement);
  XML_SetExternalEntityRefHandler(Reader.Parser, ExternalEntity);
  XML_SetParamEntityParsing(Reader.Parser, XML_PARAM_ENTITY_PARSING_NEVER);
  size_t At = 0;
  bool Good = true;
  do {
    const size_t Length = std::min<size_t>(Xml->size() - At, 65536);
    if (XML_Parse(Reader.Parser, Xml->data() + At, (int)Length,
                  At + Length == Xml->size()) == XML_STATUS_ERROR) {
      *Error = std::string(XML_ErrorString(XML_GetErrorCode(Reader.Parser))) +
        " at line " + std::to_string(XML_GetCurrentLineNumber(Reader.Parser));
      Good = false;
      break;
    }
    At += Length;
  } while (At < Xml->size());
  XML_ParserFree(Reader.Parser);
  if (Good) *Entries = std::move(Reader.Entries);
  return Good;
}

} // namespace

void
FGDC::AddFieldDefs() {
  if (NumericTypesReady) return;
  for (const std::string& Name : NumericFields) {
    STRING Existing;
    Db->FieldTypes.GetValue(STRING(Name.c_str()), &Existing);
    if (Existing.GetLength() && !Existing.CaseEquals("num")) {
      std::cerr << "Cannot index FGDC: field " << Name
                << " already has a nonnumeric type; rebuild the index.\n";
      std::exit(1);
    }
    Db->FieldTypes.AddEntry(STRING((Name + "=num").c_str()));
  }
  STRING Existing;
  Db->FieldTypes.GetValue(STRING("BOUNDING"), &Existing);
  if (Existing.GetLength() && !Existing.CaseEquals("gpoly")) {
    std::cerr << "Cannot index FGDC: field BOUNDING already has a different type; rebuild the index.\n";
    std::exit(1);
  }
  Db->FieldTypes.AddEntry(STRING("BOUNDING=gpoly"));
  NumericTypesReady = true;
}

const FGDC_FILE*
FGDC::ReadFile(const std::string& Name, std::string* Error) {
  Last.reset();
  const std::shared_ptr<FGDC_FILE> File = std::make_shared<FGDC_FILE>();
  File->Name = Name;
  if (!ReadFgdcXml(Name.c_str(), &File->Xml, &File->Entries, Error))
    return nullptr;
  Last = File;
  return Last.get();
}

void
FGDC::ParseRecords(const RECORD& FileRecord) {
  STRING Name;
  FileRecord.GetFullFileName(&Name);
  std::string Error;
  const FGDC_FILE* File = ReadFile((const CHR*)Name, &Error);
  if (!File || File->Entries.empty()) {
    if (Error.empty()) Error = "there is no <metadata> in it";
    std::cerr << "Not indexed: '" << Name << "': " << Error << ".\n";
    return;
  }
  for (const FGDC_ENTRY& Entry : File->Entries) {
    RECORD Record = FileRecord;
    Record.SetRecordStart((GPTYPE)Entry.Start);
    Record.SetRecordEnd((GPTYPE)(Entry.End - 1));
    Db->DocTypeAddRecord(Record);
  }
}

void
FGDC::ParseFields(PRECORD NewRecord) {
  STRING Name;
  NewRecord->GetFullFileName(&Name);
  std::string Error;
  // BUGFIX #7 (docs/BUG_CATALOG.md#doctypefgdccxx): the whole file was read again
  // for each record in it. IDB::Index() checks that it has not changed.
  const FGDC_FILE* File = Last.get();
  if (!File || File->Name != (const CHR*)Name)
    File = ReadFile((const CHR*)Name, &Error);
  if (!File) {
    std::cerr << "Cannot parse XML fields for '" << Name << "': " << Error << ".\n";
    return;
  }
  const std::string& Xml = File->Xml;
  const auto Found = std::lower_bound(
    File->Entries.begin(), File->Entries.end(), NewRecord->GetRecordStart(),
    [](const FGDC_ENTRY& Entry, const GPTYPE Start) {
      return Entry.Start < Start;
    });
  if (Found == File->Entries.end() ||
      Found->Start != NewRecord->GetRecordStart() ||
      Found->End != NewRecord->GetRecordEnd() + 1) {
    std::cerr << "Cannot find XML record in '" << Name << "'.\n";
    return;
  }
  std::map<std::string, FCT> Places;
  for (const FGDC_FIELD& Value : Found->Fields) {
    const std::string FieldName = MapField(Value.Path, false, false);
    if (FieldName.empty()) continue;
    size_t Start = Value.Start, End = Value.End;
    while (Start < End && std::isspace((unsigned char)Xml[Start])) ++Start;
    while (End > Start && std::isspace((unsigned char)Xml[End - 1])) --End;
    if (Start == End) continue;
    if (NumericFields.count(FieldName) &&
        !NumericValue(Xml.substr(Start, End - Start))) continue;
    FC Place;
    Place.SetFieldStart((GPTYPE)(Start - Found->Start));
    Place.SetFieldEnd((GPTYPE)(End - Found->Start - 1));
    Places[FieldName].AddEntry(Place);
  }
  DFT Fields;
  for (const auto& Value : Places) {
    if (NumericFields.count(Value.first) || Value.first == "BOUNDING") {
      if (!NumericDefined.count(Value.first)) {
        DFD Definition;
        Definition.SetFieldName(Value.first.c_str());
        Definition.SetFieldType(Value.first == "BOUNDING" ? "gpoly" : "num");
        Db->DfdtAddEntry(Definition);
        NumericDefined.insert(Value.first);
      }
    } else if (!DefineField(Value.first)) continue;
    DF Field;
    Field.SetFieldName(Value.first.c_str());
    Field.SetFct(Value.second);
    Fields.AddEntry(Field);
  }
  NewRecord->SetDft(Fields);
}

DOUBLE
FGDC::ParseNumeric(const CHR* Buffer) {
  return std::strtod(Buffer, nullptr);
}

INT
FGDC::ParseGPoly(const CHR* Buffer, DOUBLE Vertices[]) {
  const std::string Xml(Buffer);
  const char* Edges[] = {"westbc", "northbc", "eastbc", "southbc"};
  for (INT i = 0; i < 4; ++i) {
    std::string Text;
    if (!FindElement(Xml, Edges[i], &Text, nullptr) ||
        !SCHEMADOC::ReadValue("NUM", Text, Vertices + i))
      return 0;
  }
  return Vertices[3] <= Vertices[1] ? 2 : 0;
}

void
FGDC::ReplaceWithSpace(PCHR Data, INT Length) {
  const std::string Xml(Data, (size_t)Length);
  size_t At = 0;
  while (At < Xml.size()) {
    if (Xml[At] != '<') {
      ++At;
      continue;
    }
    if (Xml.compare(At, 9, "<![CDATA[") == 0) {
      const size_t End = Xml.find("]]>", At + 9);
      if (End == std::string::npos) break;
      std::fill(Data + At, Data + At + 9, ' ');
      std::fill(Data + End, Data + End + 3, ' ');
      At = End + 3;
      continue;
    }
    size_t End;
    if (Xml.compare(At, 4, "<!--") == 0) {
      End = Xml.find("-->", At + 4);
      End = End == std::string::npos ? Xml.size() : End + 3;
    } else if (Xml.compare(At, 2, "<?") == 0) {
      End = Xml.find("?>", At + 2);
      End = End == std::string::npos ? Xml.size() : End + 2;
    } else {
      End = At + 1;
      char Quote = 0;
      while (End < Xml.size()) {
        const char C = Xml[End++];
        if (Quote) {
          if (C == Quote) Quote = 0;
        } else if (C == '\'' || C == '"') {
          Quote = C;
        } else if (C == '>') {
          break;
        }
      }
    }
    std::fill(Data + At, Data + End, ' ');
    At = End;
  }
  DOCTYPE::ReplaceWithSpace(Data, Length);
}

void
FGDC::FindEscapes(const CHR* Text, INT Length,
                  std::vector<TEXTESCAPE>* Escapes) {
  std::vector<TEXTESCAPE> Found;
  XMLNORM::FindEscapes(Text, Length, &Found);
  const std::vector<PART> Parts = Split(std::string(Text, (size_t)Length));
  size_t PartIndex = 0;
  for (const TEXTESCAPE& Escape : Found) {
    while (PartIndex < Parts.size() &&
           Parts[PartIndex].Range.first < (size_t)Escape.Start)
      ++PartIndex;
    if (PartIndex == Parts.size() ||
        Parts[PartIndex].Range.first != (size_t)Escape.Start ||
        !Parts[PartIndex].InAttribute)
      Escapes->push_back(Escape);
  }
}

std::string
FGDC::MapField(const std::vector<NAME>& Path, bool Attribute,
               bool FullPath) const {
  if (Attribute) return "";
  const std::string& Name = Path.back().Local;
  static const std::set<std::string> Formatting = {
    "b", "br", "div", "em", "i", "p", "small", "span", "strong",
    "sub", "sup", "u"
  };
  if (Formatting.count(Name)) return "";
  return SCHEMADOC::MapField(Path, false, FullPath);
}

std::string
FGDC::GetTitle(const RESULT& ResultRecord) {
  const std::vector<std::string> Titles = GetValues(ResultRecord, "TITLE");
  return Titles.empty() ? SCHEMADOC::GetTitle(ResultRecord) : Titles.front();
}
