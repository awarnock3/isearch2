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
  {
    { "absres", SCHEMADOC::TEXT },
    { "abstract", SCHEMADOC::TEXT },
    { "accconst", SCHEMADOC::TEXT },
    { "accinstr", SCHEMADOC::TEXT },
    { "address", SCHEMADOC::TEXT },
    { "addrtype", SCHEMADOC::TEXT },
    { "albers", SCHEMADOC::GROUP },
    { "altdatum", SCHEMADOC::TEXT },
    { "altenc", SCHEMADOC::TEXT },
    { "altres", SCHEMADOC::TEXT },
    { "altsys", SCHEMADOC::GROUP },
    { "altunits", SCHEMADOC::TEXT },
    { "arcsys", SCHEMADOC::GROUP },
    { "arczone", SCHEMADOC::TEXT },
    { "attr", SCHEMADOC::GROUP },
    { "attracc", SCHEMADOC::GROUP },
    { "attracce", SCHEMADOC::TEXT },
    { "attraccr", SCHEMADOC::TEXT },
    { "attraccv", SCHEMADOC::TEXT },
    { "attrdef", SCHEMADOC::TEXT },
    { "attrdefs", SCHEMADOC::TEXT },
    { "attrdomv", SCHEMADOC::GROUP },
    { "attrlabl", SCHEMADOC::TEXT },
    { "attrmfrq", SCHEMADOC::TEXT },
    { "attrmres", SCHEMADOC::TEXT },
    { "attrunit", SCHEMADOC::TEXT },
    { "attrva", SCHEMADOC::TEXT },
    { "attrvae", SCHEMADOC::TEXT },
    { "attrvai", SCHEMADOC::GROUP },
    { "availabl", SCHEMADOC::GROUP },
    { "azimangl", SCHEMADOC::TEXT },
    { "azimequi", SCHEMADOC::GROUP },
    { "azimptl", SCHEMADOC::TEXT },
    { "bearrefd", SCHEMADOC::TEXT },
    { "bearrefm", SCHEMADOC::TEXT },
    { "bearres", SCHEMADOC::TEXT },
    { "bearunit", SCHEMADOC::TEXT },
    { "begdate", SCHEMADOC::TEXT },
    { "begdatea", SCHEMADOC::TEXT },
    { "begtime", SCHEMADOC::TEXT },
    { "bounding", SCHEMADOC::GROUP },
    { "browse", SCHEMADOC::GROUP },
    { "browsed", SCHEMADOC::TEXT },
    { "browsen", SCHEMADOC::TEXT },
    { "browset", SCHEMADOC::TEXT },
    { "caldate", SCHEMADOC::TEXT },
    { "citation", SCHEMADOC::GROUP },
    { "citeinfo", SCHEMADOC::GROUP },
    { "city", SCHEMADOC::TEXT },
    { "cloud", SCHEMADOC::TEXT },
    { "cntaddr", SCHEMADOC::GROUP },
    { "cntemail", SCHEMADOC::TEXT },
    { "cntfax", SCHEMADOC::TEXT },
    { "cntinfo", SCHEMADOC::GROUP },
    { "cntinst", SCHEMADOC::TEXT },
    { "cntorg", SCHEMADOC::TEXT },
    { "cntorgp", SCHEMADOC::GROUP },
    { "cntper", SCHEMADOC::TEXT },
    { "cntperp", SCHEMADOC::GROUP },
    { "cntpos", SCHEMADOC::TEXT },
    { "cnttdd", SCHEMADOC::TEXT },
    { "cntvoice", SCHEMADOC::TEXT },
    { "codesetd", SCHEMADOC::GROUP },
    { "codesetn", SCHEMADOC::TEXT },
    { "codesets", SCHEMADOC::TEXT },
    { "colcount", SCHEMADOC::TEXT },
    { "compat", SCHEMADOC::TEXT },
    { "complete", SCHEMADOC::TEXT },
    { "compress", SCHEMADOC::TEXT },
    { "computer", SCHEMADOC::GROUP },
    { "coordrep", SCHEMADOC::GROUP },
    { "country", SCHEMADOC::TEXT },
    { "crossref", SCHEMADOC::GROUP },
    { "current", SCHEMADOC::TEXT },
    { "custom", SCHEMADOC::TEXT },
    { "datacred", SCHEMADOC::TEXT },
    { "dataqual", SCHEMADOC::GROUP },
    { "denflat", SCHEMADOC::TEXT },
    { "depthdn", SCHEMADOC::TEXT },
    { "depthdu", SCHEMADOC::TEXT },
    { "depthem", SCHEMADOC::TEXT },
    { "depthres", SCHEMADOC::TEXT },
    { "depthsys", SCHEMADOC::GROUP },
    { "descript", SCHEMADOC::GROUP },
    { "detailed", SCHEMADOC::GROUP },
    { "dialfile", SCHEMADOC::TEXT },
    { "dialinst", SCHEMADOC::GROUP },
    { "dialtel", SCHEMADOC::TEXT },
    { "digform", SCHEMADOC::GROUP },
    { "digtinfo", SCHEMADOC::GROUP },
    { "digtopt", SCHEMADOC::GROUP },
    { "direct", SCHEMADOC::TEXT },
    { "distbrep", SCHEMADOC::GROUP },
    { "distinfo", SCHEMADOC::GROUP },
    { "distliab", SCHEMADOC::TEXT },
    { "distres", SCHEMADOC::TEXT },
    { "distrib", SCHEMADOC::GROUP },
    { "dsgpoly", SCHEMADOC::GROUP },
    { "dsgpolyo", SCHEMADOC::GROUP },
    { "dsgpolyx", SCHEMADOC::GROUP },
    { "eadetcit", SCHEMADOC::TEXT },
    { "eainfo", SCHEMADOC::GROUP },
    { "eaover", SCHEMADOC::TEXT },
    { "eastbc", SCHEMADOC::TEXT },
    { "edition", SCHEMADOC::TEXT },
    { "edom", SCHEMADOC::GROUP },
    { "edomv", SCHEMADOC::TEXT },
    { "edomvd", SCHEMADOC::TEXT },
    { "edomvds", SCHEMADOC::TEXT },
    { "ellips", SCHEMADOC::TEXT },
    { "enddate", SCHEMADOC::TEXT },
    { "enddatea", SCHEMADOC::TEXT },
    { "endtime", SCHEMADOC::TEXT },
    { "enttyp", SCHEMADOC::GROUP },
    { "enttypd", SCHEMADOC::TEXT },
    { "enttypds", SCHEMADOC::TEXT },
    { "enttypl", SCHEMADOC::TEXT },
    { "equicon", SCHEMADOC::GROUP },
    { "equirect", SCHEMADOC::GROUP },
    { "feast", SCHEMADOC::TEXT },
    { "fees", SCHEMADOC::TEXT },
    { "filedec", SCHEMADOC::TEXT },
    { "fnorth", SCHEMADOC::TEXT },
    { "formcont", SCHEMADOC::TEXT },
    { "formname", SCHEMADOC::TEXT },
    { "formspec", SCHEMADOC::TEXT },
    { "formverd", SCHEMADOC::TEXT },
    { "formvern", SCHEMADOC::TEXT },
    { "geodetic", SCHEMADOC::GROUP },
    { "geoform", SCHEMADOC::TEXT },
    { "geograph", SCHEMADOC::GROUP },
    { "geogunit", SCHEMADOC::TEXT },
    { "gnomonic", SCHEMADOC::GROUP },
    { "gridsys", SCHEMADOC::GROUP },
    { "gridsysn", SCHEMADOC::TEXT },
    { "gring", SCHEMADOC::TEXT },
    { "gringlat", SCHEMADOC::TEXT },
    { "gringlon", SCHEMADOC::TEXT },
    { "grngpoin", SCHEMADOC::GROUP },
    { "gvnsp", SCHEMADOC::GROUP },
    { "heightpt", SCHEMADOC::TEXT },
    { "highbps", SCHEMADOC::TEXT },
    { "horizdn", SCHEMADOC::TEXT },
    { "horizpa", SCHEMADOC::GROUP },
    { "horizpae", SCHEMADOC::TEXT },
    { "horizpar", SCHEMADOC::TEXT },
    { "horizpav", SCHEMADOC::TEXT },
    { "horizsys", SCHEMADOC::GROUP },
    { "hours", SCHEMADOC::TEXT },
    { "idinfo", SCHEMADOC::GROUP },
    { "indspref", SCHEMADOC::TEXT },
    { "issue", SCHEMADOC::TEXT },
    { "keywords", SCHEMADOC::GROUP },
    { "lamberta", SCHEMADOC::GROUP },
    { "lambertc", SCHEMADOC::GROUP },
    { "landsat", SCHEMADOC::TEXT },
    { "latprjc", SCHEMADOC::TEXT },
    { "latprjo", SCHEMADOC::TEXT },
    { "latres", SCHEMADOC::TEXT },
    { "lineage", SCHEMADOC::GROUP },
    { "local", SCHEMADOC::GROUP },
    { "localdes", SCHEMADOC::TEXT },
    { "localgeo", SCHEMADOC::TEXT },
    { "localp", SCHEMADOC::GROUP },
    { "localpd", SCHEMADOC::TEXT },
    { "localpgi", SCHEMADOC::TEXT },
    { "logic", SCHEMADOC::TEXT },
    { "longcm", SCHEMADOC::TEXT },
    { "longpc", SCHEMADOC::TEXT },
    { "longres", SCHEMADOC::TEXT },
    { "lowbps", SCHEMADOC::TEXT },
    { "lworkcit", SCHEMADOC::GROUP },
    { "mapproj", SCHEMADOC::GROUP },
    { "mapprojn", SCHEMADOC::TEXT },
    { "mapprojp", SCHEMADOC::GROUP },
    { "mdattim", SCHEMADOC::GROUP },
    { "mercator", SCHEMADOC::GROUP },
    { "metac", SCHEMADOC::TEXT },
    { "metadata", SCHEMADOC::GROUP },
    { "metainfo", SCHEMADOC::GROUP },
    { "metc", SCHEMADOC::GROUP },
    { "metd", SCHEMADOC::TEXT },
    { "metextns", SCHEMADOC::GROUP },
    { "metfrd", SCHEMADOC::TEXT },
    { "metprof", SCHEMADOC::TEXT },
    { "metrd", SCHEMADOC::TEXT },
    { "metsc", SCHEMADOC::TEXT },
    { "metscs", SCHEMADOC::TEXT },
    { "metshd", SCHEMADOC::TEXT },
    { "metsi", SCHEMADOC::GROUP },
    { "metstdn", SCHEMADOC::TEXT },
    { "metstdv", SCHEMADOC::TEXT },
    { "mettc", SCHEMADOC::TEXT },
    { "metuc", SCHEMADOC::TEXT },
    { "miller", SCHEMADOC::GROUP },
    { "modsak", SCHEMADOC::GROUP },
    { "native", SCHEMADOC::TEXT },
    { "networka", SCHEMADOC::GROUP },
    { "networkr", SCHEMADOC::TEXT },
    { "nondig", SCHEMADOC::TEXT },
    { "northbc", SCHEMADOC::TEXT },
    { "numdata", SCHEMADOC::TEXT },
    { "numstop", SCHEMADOC::TEXT },
    { "obqlazim", SCHEMADOC::GROUP },
    { "obqllat", SCHEMADOC::TEXT },
    { "obqllong", SCHEMADOC::TEXT },
    { "obqlpt", SCHEMADOC::GROUP },
    { "obqmerc", SCHEMADOC::GROUP },
    { "offmedia", SCHEMADOC::TEXT },
    { "offoptn", SCHEMADOC::GROUP },
    { "oncomp", SCHEMADOC::TEXT },
    { "onlink", SCHEMADOC::TEXT },
    { "onlinopt", SCHEMADOC::GROUP },
    { "ordering", SCHEMADOC::TEXT },
    { "ordres", SCHEMADOC::TEXT },
    { "origin", SCHEMADOC::TEXT },
    { "orthogr", SCHEMADOC::GROUP },
    { "othercit", SCHEMADOC::TEXT },
    { "othergrd", SCHEMADOC::TEXT },
    { "otherprj", SCHEMADOC::TEXT },
    { "overview", SCHEMADOC::GROUP },
    { "parity", SCHEMADOC::TEXT },
    { "pathnum", SCHEMADOC::TEXT },
    { "place", SCHEMADOC::GROUP },
    { "placekey", SCHEMADOC::TEXT },
    { "placekt", SCHEMADOC::TEXT },
    { "planar", SCHEMADOC::GROUP },
    { "plance", SCHEMADOC::TEXT },
    { "planci", SCHEMADOC::GROUP },
    { "plandu", SCHEMADOC::TEXT },
    { "polarst", SCHEMADOC::GROUP },
    { "polycon", SCHEMADOC::GROUP },
    { "posacc", SCHEMADOC::GROUP },
    { "postal", SCHEMADOC::TEXT },
    { "proccont", SCHEMADOC::GROUP },
    { "procdate", SCHEMADOC::TEXT },
    { "procdesc", SCHEMADOC::TEXT },
    { "procstep", SCHEMADOC::GROUP },
    { "proctime", SCHEMADOC::TEXT },
    { "progress", SCHEMADOC::TEXT },
    { "ptcontac", SCHEMADOC::GROUP },
    { "ptvctcnt", SCHEMADOC::TEXT },
    { "ptvctinf", SCHEMADOC::GROUP },
    { "pubdate", SCHEMADOC::TEXT },
    { "pubinfo", SCHEMADOC::GROUP },
    { "publish", SCHEMADOC::TEXT },
    { "pubplace", SCHEMADOC::TEXT },
    { "pubtime", SCHEMADOC::TEXT },
    { "purpose", SCHEMADOC::TEXT },
    { "qattracc", SCHEMADOC::GROUP },
    { "qhorizpa", SCHEMADOC::GROUP },
    { "qvertpa", SCHEMADOC::GROUP },
    { "rastinfo", SCHEMADOC::GROUP },
    { "rasttype", SCHEMADOC::TEXT },
    { "rdom", SCHEMADOC::GROUP },
    { "rdommax", SCHEMADOC::TEXT },
    { "rdommin", SCHEMADOC::TEXT },
    { "reccap", SCHEMADOC::GROUP },
    { "recden", SCHEMADOC::TEXT },
    { "recdenu", SCHEMADOC::TEXT },
    { "recfmt", SCHEMADOC::TEXT },
    { "resdesc", SCHEMADOC::TEXT },
    { "rngdates", SCHEMADOC::GROUP },
    { "robinson", SCHEMADOC::GROUP },
    { "rowcount", SCHEMADOC::TEXT },
    { "sdtsterm", SCHEMADOC::GROUP },
    { "sdtstype", SCHEMADOC::TEXT },
    { "secclass", SCHEMADOC::TEXT },
    { "sechandl", SCHEMADOC::TEXT },
    { "secinfo", SCHEMADOC::GROUP },
    { "secsys", SCHEMADOC::TEXT },
    { "semiaxis", SCHEMADOC::TEXT },
    { "serinfo", SCHEMADOC::GROUP },
    { "sername", SCHEMADOC::TEXT },
    { "sfctrlin", SCHEMADOC::TEXT },
    { "sfctrmer", SCHEMADOC::TEXT },
    { "sfequat", SCHEMADOC::TEXT },
    { "sfprjorg", SCHEMADOC::TEXT },
    { "sinusoid", SCHEMADOC::GROUP },
    { "sngdate", SCHEMADOC::GROUP },
    { "southbc", SCHEMADOC::TEXT },
    { "spaceobq", SCHEMADOC::GROUP },
    { "spcs", SCHEMADOC::GROUP },
    { "spcszone", SCHEMADOC::TEXT },
    { "spdoinfo", SCHEMADOC::GROUP },
    { "spdom", SCHEMADOC::GROUP },
    { "spref", SCHEMADOC::GROUP },
    { "srccite", SCHEMADOC::GROUP },
    { "srccitea", SCHEMADOC::TEXT },
    { "srccontr", SCHEMADOC::TEXT },
    { "srccurr", SCHEMADOC::TEXT },
    { "srcinfo", SCHEMADOC::GROUP },
    { "srcprod", SCHEMADOC::TEXT },
    { "srcscale", SCHEMADOC::TEXT },
    { "srctime", SCHEMADOC::GROUP },
    { "srcused", SCHEMADOC::TEXT },
    { "state", SCHEMADOC::TEXT },
    { "status", SCHEMADOC::GROUP },
    { "stdorder", SCHEMADOC::GROUP },
    { "stdparll", SCHEMADOC::TEXT },
    { "stereo", SCHEMADOC::GROUP },
    { "stratkey", SCHEMADOC::TEXT },
    { "stratkt", SCHEMADOC::TEXT },
    { "stratum", SCHEMADOC::GROUP },
    { "supplinf", SCHEMADOC::TEXT },
    { "svlong", SCHEMADOC::TEXT },
    { "techpreq", SCHEMADOC::TEXT },
    { "tempkey", SCHEMADOC::TEXT },
    { "tempkt", SCHEMADOC::TEXT },
    { "temporal", SCHEMADOC::GROUP },
    { "theme", SCHEMADOC::GROUP },
    { "themekey", SCHEMADOC::TEXT },
    { "themekt", SCHEMADOC::TEXT },
    { "time", SCHEMADOC::TEXT },
    { "timeinfo", SCHEMADOC::GROUP },
    { "timeperd", SCHEMADOC::GROUP },
    { "title", SCHEMADOC::TEXT },
    { "transize", SCHEMADOC::TEXT },
    { "transmer", SCHEMADOC::GROUP },
    { "turnarnd", SCHEMADOC::TEXT },
    { "typesrc", SCHEMADOC::TEXT },
    { "udom", SCHEMADOC::TEXT },
    { "update", SCHEMADOC::TEXT },
    { "ups", SCHEMADOC::GROUP },
    { "upszone", SCHEMADOC::TEXT },
    { "useconst", SCHEMADOC::TEXT },
    { "utm", SCHEMADOC::GROUP },
    { "utmzone", SCHEMADOC::TEXT },
    { "vdgrin", SCHEMADOC::GROUP },
    { "vertacc", SCHEMADOC::GROUP },
    { "vertacce", SCHEMADOC::TEXT },
    { "vertaccr", SCHEMADOC::TEXT },
    { "vertaccv", SCHEMADOC::TEXT },
    { "vertdef", SCHEMADOC::GROUP },
    { "vpfinfo", SCHEMADOC::GROUP },
    { "vpflevel", SCHEMADOC::TEXT },
    { "vpfterm", SCHEMADOC::GROUP },
    { "vpftype", SCHEMADOC::TEXT },
    { "vrtcount", SCHEMADOC::TEXT },
    { "westbc", SCHEMADOC::TEXT },
    { "CI_OnlineResource", SCHEMADOC::GROUP },
    { "origin_cntinfo", SCHEMADOC::GROUP },
    { "plainsid", SCHEMADOC::GROUP },
    { "publish_cntinfo", SCHEMADOC::GROUP },
    { "sdtstrm", SCHEMADOC::GROUP },
    { "cvaltype", SCHEMADOC::TEXT },
    { "datsetid", SCHEMADOC::TEXT },
    { "description", SCHEMADOC::TEXT },
    { "function", SCHEMADOC::TEXT },
    { "instflnm", SCHEMADOC::TEXT },
    { "instshnm", SCHEMADOC::TEXT },
    { "linkage", SCHEMADOC::TEXT },
    { "missname", SCHEMADOC::TEXT },
    { "name", SCHEMADOC::TEXT },
    { "platflnm", SCHEMADOC::TEXT },
    { "platfsnm", SCHEMADOC::TEXT },
    { "sdtstyp", SCHEMADOC::TEXT },
    { "b", SCHEMADOC::INLINE },
    { "div", SCHEMADOC::INLINE },
    { "em", SCHEMADOC::INLINE },
    { "i", SCHEMADOC::INLINE },
    { "p", SCHEMADOC::INLINE },
    { "small", SCHEMADOC::INLINE },
    { "span", SCHEMADOC::INLINE },
    { "strong", SCHEMADOC::INLINE },
    { "sub", SCHEMADOC::INLINE },
    { "sup", SCHEMADOC::INLINE },
    { "u", SCHEMADOC::INLINE },
    { "br", SCHEMADOC::EMPTY },
  },
  {
  }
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

bool ReadXml(const STRING& FileName, std::string* Xml,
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
  NumericTypesReady = true;
}

void
FGDC::ParseRecords(const RECORD& FileRecord) {
  STRING Name;
  FileRecord.GetFullFileName(&Name);
  std::string Xml, Error;
  std::vector<FGDC_ENTRY> Entries;
  if (!ReadXml(Name, &Xml, &Entries, &Error) || Entries.empty()) {
    if (Error.empty()) Error = "there is no <metadata> in it";
    std::cerr << "Not indexed: '" << Name << "': " << Error << ".\n";
    return;
  }
  for (const FGDC_ENTRY& Entry : Entries) {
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
  std::string Xml, Error;
  std::vector<FGDC_ENTRY> Entries;
  if (!ReadXml(Name, &Xml, &Entries, &Error)) {
    std::cerr << "Cannot parse XML fields for '" << Name << "': " << Error << ".\n";
    return;
  }
  const auto Found = std::find_if(Entries.begin(), Entries.end(), [&](const FGDC_ENTRY& Entry) {
    return Entry.Start == NewRecord->GetRecordStart() &&
      Entry.End == NewRecord->GetRecordEnd() + 1;
  });
  if (Found == Entries.end()) {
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
    if (NumericFields.count(Value.first)) {
      if (!NumericDefined.count(Value.first)) {
        DFD Definition;
        Definition.SetFieldName(Value.first.c_str());
        Definition.SetFieldType("num");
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
FGDC::Present(const RESULT& ResultRecord, const STRING& ElementSet,
              PSTRING StringBuffer) {
  DOCTYPE::Present(ResultRecord, ElementSet, StringBuffer);
}

void
FGDC::Present(const RESULT& ResultRecord, const STRING& ElementSet,
              const STRING& RecordSyntax, PSTRING StringBuffer) {
  DOCTYPE::Present(ResultRecord, ElementSet, RecordSyntax, StringBuffer);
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
  const std::string Title = GetField(ResultRecord, "TITLE");
  return Title.empty() ? SCHEMADOC::GetTitle(ResultRecord) : Title;
}
