// ISEARCH2-CLEANUP: processed 2026-09-10
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include "api_endpoints.hxx"

#include <dirent.h>
#include <string.h>
#include <sys/stat.h>

#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "api_fetch.hxx"
#include "api_response.hxx"
#include "cgi-util.hxx"
#include "common.hxx"
#include "defs.hxx"
#include "dfdt.hxx"
#include "vidb.hxx"

/// Whether a text ends in suffix.
static bool HasSuffix(const CHR *value, const CHR *suffix)
{
  if (value == nullptr || suffix == nullptr) {
    return false;
  }
  const size_t value_len = strlen(value);
  const size_t suffix_len = strlen(suffix);
  if (suffix_len > value_len) {
    return false;
  }
  return strcmp(value + (value_len - suffix_len), suffix) == 0;
}

/// False if the database has a .vdb file that is empty or cannot be read. True if
/// it has none.
static bool CanReadVdb(const STRING& db_path, const STRING& name)
{
  STRING path = db_path;
  AddTrailingSlash(&path);
  path.Cat(name);
  path.Cat(".vdb");
  struct stat status;
  return stat(path, &status) != 0 ||
    std::ifstream((const CHR*)path).peek() != std::ifstream::traits_type::eof();
}

void HandleHealth()
{
  WriteHttpHeader(200, false);
  cout << "{";
  cout << "\"status\":\"ok\",";
  cout << "\"version\":\"" << API_VERSION << "\"";
  cout << "}" << endl;
}

void HandleCapabilities(const ApiConfig& cfg)
{
  WriteHttpHeader(200, false);
  cout << "{";
  cout << "\"api_version\":\"" << API_VERSION << "\",";
  cout << "\"search_types\":[\"simple\",\"advanced\",\"boolean\"],";
  cout << "\"operators\":[\"or\",\"and\",\"andnot\",\"near\"],";
  cout << "\"element_sets\":[\"B\",\"F\",\"S\"],";
  cout << "\"record_syntaxes\":[\"HTML\",\"SUTRS\"],";
  cout << "\"defaults\":{";
  cout << "\"search_type\":\"simple\",";
  cout << "\"operator\":\"or\",";
  cout << "\"element_set\":\"B\",";
  cout << "\"record_syntax\":\"HTML\",";
  cout << "\"start\":1,";
  cout << "\"max_hits\":" << API_DEFAULT_MAX_HITS << ",";
  cout << "\"score_scale\":100";
  cout << "},";
  cout << "\"limits\":{";
  cout << "\"max_hits_ceiling\":" << cfg.max_hits_ceiling;
  cout << "}";
  cout << "}" << endl;
}

void HandleDatabases(const ApiConfig& cfg)
{
  if (cfg.db_path.GetLength() == 0) {
    WriteHttpHeader(501, true);
    WriteProblem(501,
                 "https://isearch.invalid/problems/databases-not-configured",
                 "Databases endpoint unavailable",
                 "ISEARCH_DB_PATH is not configured.");
    return;
  }

  CHR *db_path = cfg.db_path.NewCString();
  DIR *dir = opendir(db_path);
  if (dir == nullptr) {
    delete [] db_path;
    WriteHttpHeader(500, true);
    WriteProblem(500,
                 "https://isearch.invalid/problems/databases-open-failed",
                 "Unable to list databases",
                 "Failed to open configured database path.");
    return;
  }

  // BUGFIX #1 (docs/BUG_CATALOG.md#isearch-cgiapi_endpointshxx-isearch-cgiapi_endpointscxx):
  // a database has either a .mdb (SQLite) or a .mdt document table; only
  // .mdt was looked for, so new databases were not listed. Names left out
  // of the allow list were. A std::set, because a database can have both
  // files, and to give a fixed order.
  // BUGFIX #2: several databases as one, in a .vdb file, were not listed.
  std::set<std::string> found;
  for (dirent *entry = readdir(dir); entry != nullptr; entry = readdir(dir)) {
    if (!HasSuffix(entry->d_name, DbExtMdt) &&
        !HasSuffix(entry->d_name, DbExtMdtSqlite) &&
        !HasSuffix(entry->d_name, ".vdb")) {
      continue;
    }
    const std::string file = entry->d_name;
    if (file.size() > 4) {
      const std::string stem = file.substr(0, file.size() - 4);
      if (cfg.Allows(STRING(stem.c_str()))) {
        found.insert(stem);
      }
    }
  }
  std::vector<STRING> names;
  for (const std::string& stem : found) {
    names.push_back(STRING(stem.c_str()));
  }
  closedir(dir);
  delete [] db_path;

  WriteHttpHeader(200, false);
  cout << "{";
  cout << "\"databases\":[";
  for (size_t i = 0; i < names.size(); i++) {
    if (i > 0) {
      cout << ",";
    }
    // A database that cannot be opened (corrupt, missing files, etc.) is
    // still listed, by name only.
    STRING doctype;
    INT4 records = 0;
    DFDT fields;
    GDT_BOOLEAN has_near = GDT_FALSE;
    GDT_BOOLEAN has_stems = GDT_FALSE;
    VIDB *pdb = nullptr;
    // VIDB ends the program if it cannot read a .vdb file or if it is empty.
    if (CanReadVdb(cfg.db_path, names[i])) {
      pdb = new VIDB(cfg.db_path, names[i]);
    }
    if (pdb != nullptr) {
      // A search fails if one of the databases in a .vdb file is missing.
      if (!pdb->IsDbVirtual() || pdb->IsDbCompatible()) {
        records = pdb->GetTotalRecords();
      }
      if (records > 0) {
        pdb->GetGlobalDocType(&doctype);
        pdb->GetDfdt(&fields);
        SQUERY near_query;
        STRING no_near;
        near_query.SetRpnTerm("a b near");
        has_near = pdb->CheckQuery(near_query, &no_near);
        has_stems = pdb->GetStemming();
      }
      delete pdb;
    }

    cout << "{\"name\":";
    WriteJsonEscaped(names[i]);
    if (doctype.GetLength() > 0) {
      cout << ",\"doctype\":";
      WriteJsonEscaped(doctype);
    }
    if (records > 0) {
      cout << ",\"total_records\":" << records << ",\"fields\":[";
      for (INT f = 1; f <= fields.GetTotalEntries(); f++) {
        DFD field;
        STRING field_name;
        fields.GetEntry(f, &field);
        field.GetFieldName(&field_name);
        if (f > 1) cout << ",";
        WriteJsonEscaped(field_name);
      }
      cout << "],\"field_types\":{";
      for (INT f = 1; f <= fields.GetTotalEntries(); f++) {
        DFD field;
        STRING field_name, field_type;
        fields.GetEntry(f, &field);
        field.GetFieldName(&field_name);
        field.GetFieldType(&field_type);
        if (field_type.GetLength() == 0) field_type = "TEXT";
        field_type.UpperCase();
        if (f > 1) cout << ",";
        WriteJsonEscaped(field_name);
        cout << ":";
        WriteJsonEscaped(field_type);
      }
      cout << "},\"operators\":[\"or\",\"and\",\"andnot\""
	   << (has_near ? ",\"near\"]" : "]")
	   << ",\"stemming\":" << (has_stems ? "true" : "false");
    }
    cout << "}";
  }
  cout << "]";
  cout << "}" << endl;
}

void HandleFetch(const ApiConfig& cfg, const CHR* method, const CHR* body)
{
  CGIAPP *cgi = nullptr;
  if (method != nullptr && StrCaseCmp(method, "GET") == 0) {
    cgi = new CGIAPP();
  }

  ApiFetchRequest req;
  STRING parse_error;
  if (!ParseFetchRequest(cgi, method, body, req, parse_error)) {
    if (cgi != nullptr) delete cgi;
    WriteHttpHeader(400, true);
    WriteProblem(400, "https://isearch.invalid/problems/invalid-request",
                 "Invalid request parameters", parse_error);
    return;
  }

  ApiFetchResult result;
  STRING error_detail;
  const int status = ExecuteFetch(req, cfg, result, error_detail);
  if (cgi != nullptr) delete cgi;

  if (status != 200) {
    const CHR *problem_type = (status == 404)
      ? "https://isearch.invalid/problems/record-not-found"
      : "https://isearch.invalid/problems/fetch-failed";
    WriteHttpHeader(status, true);
    WriteProblem(status, problem_type, "Fetch failed", error_detail);
    return;
  }

  WriteHttpHeader(200, false);
  cout << "{";
  cout << "\"record_key\":";
  WriteJsonEscaped(result.record_key);
  cout << ",\"database\":";
  WriteJsonEscaped(result.database);
  cout << ",\"filename\":";
  WriteJsonEscaped(result.filename);
  cout << ",\"content\":";
  WriteJsonEscaped(result.content);
  if (result.warning.GetLength() > 0) {
    cout << ",\"warning\":";
    WriteJsonEscaped(result.warning);
  }
  cout << "}" << endl;
}
