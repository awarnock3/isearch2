// ISEARCH2-CLEANUP: processed 2026-08-16
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include "api_fetch.hxx"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include <string>

#include "api_json.hxx"
#include "api_response.hxx"
#include "cgi-util.hxx"
#include "common.hxx"
#include "defs.hxx"
#include "vidb.hxx"
#include "result.hxx"

ApiFetchRequest::ApiFetchRequest()
  : element_set("F"), record_syntax("SUTRS") {}

ApiFetchResult::ApiFetchResult() {}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

/// A parameter of the request, or an empty string.
static STRING GetParam(CGIAPP* cgi, const CHR* name)
{
  if (cgi == nullptr || name == nullptr) {
    return "";
  }
  const CHR *raw = cgi->GetValueByName(name);
  return (raw != nullptr) ? raw : "";
}

// BUGFIX #5 (docs/BUG_CATALOG.md#isearch-cgiapi_fetchhxx-isearch-cgiapi_fetchcxx):
// this looked for the first "database" anywhere in the body, so that a value
// with that text hid the field, and it took any text for JSON.
/// Reads the JSON body of a request. A field that it does not know is an
/// error, as in the parameters of a GET request.
static bool ParseJsonBody(const CHR* body, ApiFetchRequest& out,
                          STRING& error_detail)
{
  struct { const CHR *name; STRING *value; } fields[] = {
    { "database", &out.database },
    { "record_key", &out.record_key },
    { "element_set", &out.element_set },
    { "record_syntax", &out.record_syntax },
    { "request_id", &out.request_id }
  };
  JsonReader jr(body);
  if (!jr.Consume('{')) {
    error_detail = "JSON body must be an object.";
    return false;
  }
  if (!jr.Consume('}')) {
    do {
      STRING key;
      if (!jr.ParseString(&key)) {
        error_detail = "Invalid JSON object key.";
        return false;
      }
      if (!jr.Consume(':')) {
        error_detail = "Invalid JSON object syntax.";
        return false;
      }
      STRING *value = nullptr;
      for (auto& field : fields) {
        if (key.CaseEquals(field.name)) value = field.value;
      }
      if (value == nullptr) {
        error_detail = "Unsupported JSON field in request body.";
        return false;
      }
      if (!jr.ParseString(value)) {
        error_detail = key;
        error_detail.Cat(" must be a string.");
        return false;
      }
    } while (jr.Consume(','));
    if (!jr.Consume('}')) {
      error_detail = "Invalid JSON delimiter.";
      return false;
    }
  }
  if (!jr.AtEnd()) {
    error_detail = "Unexpected trailing content in JSON body.";
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Request parsing
// ---------------------------------------------------------------------------

bool ParseFetchRequest(CGIAPP* cgi, const CHR* method, const CHR* body,
                       ApiFetchRequest& out, STRING& error_detail)
{
  out = ApiFetchRequest();

  const bool is_post = (method != nullptr && StrCaseCmp(method, "POST") == 0);

  if (!is_post) {
    // Reject unknown GET parameters so typos are caught.
    static const CHR *const known_params[] = {
      "database", "record_key", "element_set", "record_syntax", "request_id",
      nullptr
    };
    if (cgi != nullptr) {
      for (INT4 i = 0; ; i++) {
        const CHR *name = cgi->GetName(i);
        if (name == nullptr) break;
        if (name[0] == '\0') continue;
        bool found = false;
        for (int k = 0; known_params[k] != nullptr; k++) {
          if (StrCaseCmp(name, known_params[k]) == 0) {
            found = true;
            break;
          }
        }
        if (!found) {
          STRING msg = "Unknown parameter: ";
          msg.Cat(name);
          CHR *msg_cstr = msg.NewCString();
          error_detail = msg_cstr;
          delete [] msg_cstr;
          return false;
        }
      }
    }
  }

  if (is_post) {
    if (body == nullptr || body[0] == '\0') {
      error_detail = "Request body is empty.";
      return false;
    }
    if (!ParseJsonBody(body, out, error_detail)) {
      return false;
    }
  } else {
    out.database      = GetParam(cgi, "database");
    out.record_key    = GetParam(cgi, "record_key");
    out.element_set   = GetParam(cgi, "element_set");
    out.record_syntax = GetParam(cgi, "record_syntax");
    out.request_id    = GetParam(cgi, "request_id");
  }

  // BUGFIX #2 and #6 (docs/BUG_CATALOG.md#isearch-cgiapi_fetchhxx-isearch-cgiapi_fetchcxx):
  // the database in the path was ignored for POST, and one in the request that
  // was not the same was ignored for GET.
  const CHR *path_database = getenv("ISEARCH_API_DB_FROM_PATH");
  if (!ChooseDatabase(path_database != nullptr ? path_database : "",
                      &out.database, error_detail)) {
    return false;
  }

  if (out.database.GetLength() == 0) {
    error_detail = "Missing required parameter: database";
    return false;
  }
  if (out.record_key.GetLength() == 0) {
    error_detail = "Missing required parameter: record_key";
    return false;
  }

  if (out.element_set.GetLength() == 0) {
    out.element_set = "F";
  }
  if (out.record_syntax.GetLength() == 0) {
    out.record_syntax = "SUTRS";
  }

  if (!out.record_syntax.CaseEquals("HTML") &&
      !out.record_syntax.CaseEquals("SUTRS")) {
    error_detail = "record_syntax must be SUTRS or HTML.";
    return false;
  }

  return true;
}

// ---------------------------------------------------------------------------
// Fetch execution
// ---------------------------------------------------------------------------

int ExecuteFetch(const ApiFetchRequest& req, const ApiConfig& cfg,
                 ApiFetchResult& result, STRING& error_detail)
{
  result = ApiFetchResult();

  // BUGFIX #3 (docs/BUG_CATALOG.md#isearch-cgiapi_fetchhxx-isearch-cgiapi_fetchcxx):
  // only /search checked the allow list, so records could be fetched from
  // any database.
  if (!cfg.Allows(req.database)) {
    error_detail = "Requested database is not available.";
    return 404;
  }

  STRING db_path = cfg.db_path;
  if (db_path.GetLength() == 0) {
    db_path = ".";
  }

  VIDB *pdb = new VIDB(db_path, req.database);
  if (pdb == nullptr) {
    error_detail = "Failed to open database.";
    return 500;
  }

  if (pdb->GetTotalRecords() <= 0) {
    error_detail = "Database does not exist or is corrupted.";
    delete pdb;
    return 404;
  }

  RESULT rs_record;
  pdb->KeyLookup(req.record_key, &rs_record);

  STRING path, filename;
  rs_record.GetPathName(&path);
  rs_record.GetFileName(&filename);
  const STRING warning = OutdatedText(path, filename);
  OriginalFile(&path, &filename);
  if (filename.GetLength() == 0) {
    error_detail = "Record not found for the supplied record_key.";
    delete pdb;
    return 404;
  }

  // BUGFIX #7 (docs/BUG_CATALOG.md#isearch-cgiapi_fetchhxx-isearch-cgiapi_fetchcxx):
  // there was no answer at all.
  if (!rs_record.HasFile()) {
    error_detail = "The file of this record is not there any more, or cannot be read.";
    delete pdb;
    return 404;
  }

  STRING record_syntax_str = req.record_syntax;
  if (record_syntax_str.CaseEquals("SUTRS")) {
    record_syntax_str = SutrsRecordSyntax;
  } else {
    record_syntax_str = HtmlRecordSyntax;
  }

  STRING content;
  pdb->Present(rs_record, req.element_set, record_syntax_str, &content);

  result.record_key = req.record_key;
  result.database   = req.database;
  result.filename   = filename;
  result.content    = content;
  result.warning    = warning;

  delete pdb;
  return 200;
}
