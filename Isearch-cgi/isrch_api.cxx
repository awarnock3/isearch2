// ISEARCH2-CLEANUP: processed 2026-08-16
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include <stdlib.h>
#include <string.h>

#include "api_config.hxx"
#include "api_endpoints.hxx"
#include "api_request.hxx"
#include "api_response.hxx"
#include "api_search.hxx"
#include "cgi-util.hxx"

/// Whether value contains needle, in upper or lower case. False for an
/// empty needle.
static bool ContainsNoCase(const CHR *value, const CHR *needle)
{
  if (value == nullptr || needle == nullptr || needle[0] == '\0') {
    return false;
  }
  const size_t value_len = strlen(value);
  const size_t needle_len = strlen(needle);
  if (needle_len > value_len) {
    return false;
  }
  for (size_t i = 0; i + needle_len <= value_len; i++) {
    size_t j = 0;
    for (; j < needle_len; j++) {
      CHR a = value[i + j];
      CHR b = needle[j];
      if (a >= 'A' && a <= 'Z') a = (CHR)(a - 'A' + 'a');
      if (b >= 'A' && b <= 'Z') b = (CHR)(b - 'A' + 'a');
      if (a != b) break;
    }
    if (j == needle_len) {
      return true;
    }
  }
  return false;
}

/// Whether the client accepts errors as JSON, but no other JSON.
static bool WantsProblemOnly(const CHR *accept_header)
{
  if (accept_header == nullptr || accept_header[0] == '\0') {
    return false;
  }
  const bool wants_problem = ContainsNoCase(accept_header, "application/problem+json");
  const bool wants_json = ContainsNoCase(accept_header, "application/json");
  return wants_problem && !wants_json;
}

/// The part of the URL before "/{database}/search", as the client sent it.
static STRING LinkBase()
{
  const CHR *script = getenv("SCRIPT_NAME");
  const CHR *path = getenv("PATH_INFO");
  STRING base = script != nullptr ? script : "";
  if (path != nullptr) {
    if (strncmp(path, "/v1/api/", 8) == 0) base.Cat("/v1/api");
    if (strncmp(path, "/api/v1/", 8) == 0) base.Cat("/api/v1");
  }
  return base;
}

/// The URL of the same search with another first result.
static STRING BuildSearchLink(const ApiRequest& req, INT start)
{
  // BUGFIX #3 (docs/BUG_CATALOG.md#isearch-cgiisrch_apicxx): the links always
  // began with /v1/api, wherever the server had the API.
  STRING link = LinkBase();
  link.Cat("/");
  link.Cat(UrlEncode(req.database));
  link.Cat("/search");

  bool has_param = false;
  // BUGFIX #1 (docs/BUG_CATALOG.md#isearch-cgiisrch_apicxx): STRING has no
  // Cat(INT) overload, only Cat(UCHR) and Cat(const STRING&) (the latter
  // reachable via STRING's own INT-converting constructor). Passing an INT
  // directly resolves to Cat(UCHR) -- a standard integral conversion beats
  // the user-defined conversion needed to reach Cat(const STRING&) -- so
  // it appended the raw byte value of the number (truncated mod 256)
  // instead of its decimal digits. Confirmed live against the real
  // isrch_api binary: start=65/max_hits=66 produced a raw 0x01 control
  // byte and a literal "B" (byte value 66) in the emitted "prev" link
  // instead of "1" and "66". The 2026-08-17 upstream sync reintroduced
  // this same trap in five more places at once (start, max_hits,
  // start_doc, end_doc, score_scale) via this macro, all funneling INT
  // values through Cat(V) below -- fixed once, here, by wrapping V in an
  // explicit STRING(...) so Cat(const STRING&) is the only viable
  // overload for every call site, present and future, not just the two
  // this file had before.
#define APPEND_PARAM(K, V) \
  do { \
    if (has_param) link.Cat("&"); else { link.Cat("?"); has_param = true; } \
    link.Cat((K)); link.Cat("="); link.Cat(UrlEncode(STRING(V))); \
  } while (0)

  if (req.q.GetLength() > 0) APPEND_PARAM("q", req.q);
  if (req.search_type == SEARCH_ADVANCED) APPEND_PARAM("search_type", "advanced");
  if (req.search_type == SEARCH_BOOLEAN) APPEND_PARAM("search_type", "boolean");
  if (req.op == OP_AND) APPEND_PARAM("operator", "and");
  if (req.op == OP_ANDNOT) APPEND_PARAM("operator", "andnot");
  if (req.op == OP_NEAR) APPEND_PARAM("operator", "near");
  if (req.rpn) APPEND_PARAM("rpn", "true");
  if (req.infix) APPEND_PARAM("infix", "true");
  if (req.and_mode) APPEND_PARAM("and_mode", "true");
  if (req.synonyms) APPEND_PARAM("synonyms", "true");

  for (size_t i = 0; i < req.terms.size(); i++) {
    const ApiTerm& t = req.terms[i];
    // Numbered, so that a term without a field does not get the next one's.
    CHR key[32];
#define APPEND_TERM(K, V) \
    do { \
      snprintf(key, sizeof(key), K "_%d", (int)i + 1); \
      APPEND_PARAM(key, V); \
    } while (0)
    APPEND_TERM("TERM", t.term);
    if (t.field.GetLength() > 0) APPEND_TERM("FIELD", t.field);
    if (t.weight.GetLength() > 0) APPEND_TERM("WEIGHT", t.weight);
    if (t.phrase) APPEND_TERM("PHRASE", "true");
#undef APPEND_TERM
  }

  for (size_t i = 0; i < req.doc_type_options.size(); i++) {
    if (req.doc_type_options[i].GetLength() > 0) {
      CHR key[32];
      snprintf(key, sizeof(key), "doc_type_option_%d", (int)i + 1);
      APPEND_PARAM(key, req.doc_type_options[i]);
    }
  }

  if (req.element_set.GetLength() > 0) APPEND_PARAM("element_set", req.element_set);
  if (req.record_syntax.GetLength() > 0) APPEND_PARAM("record_syntax", req.record_syntax);
  if (req.highlight_prefix.GetLength() > 0) APPEND_PARAM("highlight_prefix", req.highlight_prefix);
  if (req.highlight_suffix.GetLength() > 0) APPEND_PARAM("highlight_suffix", req.highlight_suffix);
  if (req.byte_range) APPEND_PARAM("byte_range", "true");
  if (req.has_start_doc) APPEND_PARAM("start_doc", req.start_doc);
  if (req.has_end_doc) APPEND_PARAM("end_doc", req.end_doc);
  if (req.has_rect) {
    STRING rect;
    CHR rectbuf[256];
    snprintf(rectbuf, sizeof(rectbuf), "%.17g,%.17g,%.17g,%.17g",
             (double)req.rect_north, (double)req.rect_south,
             (double)req.rect_west, (double)req.rect_east);
    rect = rectbuf;
    APPEND_PARAM("rect", rect);
  }
  if (!req.include_url) APPEND_PARAM("include_url", "false");
  if (!req.include_headline) APPEND_PARAM("include_headline", "false");
  if (!req.include_record_key) APPEND_PARAM("include_record_key", "false");
  if (req.score_scale != 100) APPEND_PARAM("score_scale", req.score_scale);
  if (req.request_id.GetLength() > 0) APPEND_PARAM("request_id", req.request_id);

  APPEND_PARAM("start", start);
  APPEND_PARAM("max_hits", req.max_hits);
  #undef APPEND_PARAM
  return link;
}

/// The path of the request without "/api/v1" or "/v1/api".
static STRING NormalizePath(const CHR *raw_path)
{
  STRING path = raw_path != nullptr ? raw_path : "";
  if (path.GetLength() == 0) {
    return "/";
  }
  if (path.Search("/v1/api") == 1) {
    path.EraseBefore(8);
    if (path.GetLength() == 0) {
      return "/";
    }
  }
  if (path.Search("/api/v1") == 1) {
    path.EraseBefore(8);
    if (path.GetLength() == 0) {
      return "/";
    }
  }
  return path;
}

/// Reads the body of a POST request. False if that is not possible; the answer
/// has been written then.
static bool ReadBody(const CHR *method, std::string *body)
{
  STRING error;
  const INT status =
    (StrCaseCmp(method, "POST") == 0) ? ReadRequestBody(body, &error) : 0;
  if (status == 0) {
    return true;
  }
  WriteHttpHeader(status, true);
  WriteProblem(status, "https://isearch.invalid/problems/invalid-request",
               "Invalid request", error);
  return false;
}

/// Answers one request to the search API.
int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;

  const CHR *method = getenv("REQUEST_METHOD");
  if (method == nullptr || method[0] == '\0') {
    WriteHttpHeader(400, true);
    WriteProblem(400, "https://isearch.invalid/problems/invalid-request",
                 "Invalid request", "REQUEST_METHOD is required.");
    return 0;
  }

  const CHR *accept_header = getenv("HTTP_ACCEPT");
  if (accept_header == nullptr || accept_header[0] == '\0') {
    accept_header = getenv("ACCEPT");
  }
  if (WantsProblemOnly(accept_header)) {
    WriteHttpHeader(406, true);
    WriteProblem(406, "https://isearch.invalid/problems/not-acceptable",
                 "Not acceptable",
                 "Accept header must allow application/json.");
    return 0;
  }

  ApiConfig cfg = LoadApiConfig();
  const STRING path = NormalizePath(getenv("PATH_INFO"));

  if (path == "/health") {
    HandleHealth();
    return 0;
  }
  if (path == "/capabilities") {
    HandleCapabilities(cfg);
    return 0;
  }
  if (path == "/databases") {
    HandleDatabases(cfg);
    return 0;
  }
  if (path == "/fetch") {
    if (!(StrCaseCmp(method, "GET") == 0 || StrCaseCmp(method, "POST") == 0)) {
      WriteHttpHeader(400, true);
      WriteProblem(400, "https://isearch.invalid/problems/invalid-request",
                   "Invalid request", "Only GET and POST are supported.");
      return 0;
    }
    if (StrCaseCmp(method, "POST") == 0) {
      const CHR *content_type = getenv("CONTENT_TYPE");
      if (content_type == nullptr || content_type[0] == '\0') {
        content_type = getenv("HTTP_CONTENT_TYPE");
      }
      if (!ContainsNoCase(content_type, "application/json")) {
        WriteHttpHeader(415, true);
        WriteProblem(415, "https://isearch.invalid/problems/unsupported-media-type",
                     "Unsupported media type",
                     "Content-Type must be application/json.");
        return 0;
      }
    }
    std::string body;
    if (!ReadBody(method, &body)) return 0;
    HandleFetch(cfg, method, body.c_str());
    return 0;
  }
  CHR *path_cstr = path.NewCString();
  STRING endpoint = ExtractPathParam(path_cstr, 1);
  STRING database = ExtractPathParam(path_cstr, 0);
  delete [] path_cstr;
  if (!(endpoint.CaseEquals("search") || endpoint.CaseEquals("fetch"))) {
    // Support prefixed forms like /v1/api/{database}/search and /api/v1/{database}/search.
    for (INT i = 2; i <= 5; i++) {
      CHR *prefixed_cstr = path.NewCString();
      endpoint = ExtractPathParam(prefixed_cstr, i);
      database = ExtractPathParam(prefixed_cstr, i - 1);
      delete [] prefixed_cstr;
      if (endpoint.CaseEquals("search") || endpoint.CaseEquals("fetch")) {
        break;
      }
    }
  }
  if (endpoint.CaseEquals("fetch")) {
    if (!(StrCaseCmp(method, "GET") == 0 || StrCaseCmp(method, "POST") == 0)) {
      WriteHttpHeader(400, true);
      WriteProblem(400, "https://isearch.invalid/problems/invalid-request",
                   "Invalid request", "Only GET and POST are supported.");
      return 0;
    }
    if (StrCaseCmp(method, "POST") == 0) {
      const CHR *content_type = getenv("CONTENT_TYPE");
      if (content_type == nullptr || content_type[0] == '\0') {
        content_type = getenv("HTTP_CONTENT_TYPE");
      }
      if (!ContainsNoCase(content_type, "application/json")) {
        WriteHttpHeader(415, true);
        WriteProblem(415, "https://isearch.invalid/problems/unsupported-media-type",
                     "Unsupported media type",
                     "Content-Type must be application/json.");
        return 0;
      }
    }
    if (database.GetLength() > 0 && !(path == "/fetch")) {
      CHR *db_cstr = database.NewCString();
      setenv("ISEARCH_API_DB_FROM_PATH", db_cstr, 1);
      delete [] db_cstr;
    }
    std::string body;
    if (!ReadBody(method, &body)) return 0;
    HandleFetch(cfg, method, body.c_str());
    return 0;
  }
  const bool is_search_path = (path == "/search") || endpoint.CaseEquals("search");
  if (!is_search_path) {
    WriteHttpHeader(404, true);
    WriteProblem(404, "https://isearch.invalid/problems/not-found",
                 "Not found", "Unknown API endpoint.");
    return 0;
  }

  if (!(StrCaseCmp(method, "GET") == 0 || StrCaseCmp(method, "POST") == 0)) {
    WriteHttpHeader(400, true);
    WriteProblem(400, "https://isearch.invalid/problems/invalid-request",
                 "Invalid request", "Only GET and POST are supported.");
    return 0;
  }

  if (StrCaseCmp(method, "POST") == 0) {
    const CHR *content_type = getenv("CONTENT_TYPE");
    if (content_type == nullptr || content_type[0] == '\0') {
      content_type = getenv("HTTP_CONTENT_TYPE");
    }
    if (!ContainsNoCase(content_type, "application/json")) {
      WriteHttpHeader(415, true);
      WriteProblem(415, "https://isearch.invalid/problems/unsupported-media-type",
                   "Unsupported media type",
                   "Content-Type must be application/json.");
      return 0;
    }
  }

  std::string body;
  if (!ReadBody(method, &body)) return 0;
  CGIAPP *cgi = nullptr;
  if (StrCaseCmp(method, "GET") == 0) {
    cgi = new CGIAPP();
  }

  ApiRequest req;
  STRING parse_error;
  if (!ParseRequest(cgi, method, body.c_str(), req, parse_error)) {
    if (cgi != nullptr) delete cgi;
    WriteHttpHeader(400, true);
    WriteProblem(400, "https://isearch.invalid/problems/invalid-request",
                 "Invalid request parameters", parse_error);
    return 0;
  }

  if (!cfg.Allows(req.database)) {
    if (cgi != nullptr) delete cgi;
    WriteHttpHeader(404, true);
    WriteProblem(404, "https://isearch.invalid/problems/not-found",
                 "Not found", "Requested database is not available.");
    return 0;
  }

  if (req.max_hits > cfg.max_hits_ceiling) {
    if (cgi != nullptr) delete cgi;
    WriteHttpHeader(400, true);
    WriteProblem(400, "https://isearch.invalid/problems/invalid-request",
                 "Invalid request parameters",
                 "max_hits exceeds configured API limit.");
    return 0;
  }

  ApiSearchMeta meta;
  std::vector<ApiHit> hits;
  STRING error_detail;
  const int status = ExecuteSearch(req, cfg, meta, hits, error_detail);
  if (cgi != nullptr) delete cgi;

  if (status != 200) {
    WriteHttpHeader(status, true);
    WriteProblem(status, "https://isearch.invalid/problems/search-failed",
                 "Search failed", error_detail);
    return 0;
  }

  WriteHttpHeader(200, false);
  BeginSearchResponse(meta);
  INT response_start = req.start;
  if (req.has_start_doc) response_start = req.start_doc;
  for (size_t i = 0; i < hits.size(); i++) {
    WriteSearchHit((INT)(response_start + (INT)i), hits[i], i == 0);
  }

  ApiLinks links;
  // BUGFIX #2 (docs/BUG_CATALOG.md#isearch-cgiisrch_apicxx): this
  // prev/next math is only correct for plain start/max_hits pagination.
  // When start_doc/end_doc is used instead, ExecuteSearch() applies a
  // *different*, potentially smaller effective page size (see
  // api_search.cxx's present_start/present_limit) that isn't exposed
  // outside that function -- ApiSearchMeta (api_response.hxx, header-
  // frozen) has no field for it, and BuildSearchLink() has no way to
  // express "the next start_doc/end_doc window" in the first place, only
  // a plain start/max_hits step. Confirmed live: start_doc=1&end_doc=2
  // against 5 real matches produced links:{"next":null,...} -- silently
  // missing a real next page -- because req.start(1)+req.max_hits(a
  // default 50, unrelated to the actual 2-record window shown) never
  // satisfies next_start<=matching_record_count for a mere 5 matches.
  // Properly computing a correct link needs either a header change or a
  // BuildSearchLink() redesign, neither of which is a same-turn call to
  // make unattended -- so this suppresses the links in that mode
  // instead of emitting ones that quietly lie about whether more data
  // exists.
  if (!req.has_start_doc && !req.has_end_doc) {
    if (req.start > 1) {
      INT prev_start = req.start - req.max_hits;
      if (prev_start < 1) prev_start = 1;
      links.prev = BuildSearchLink(req, prev_start);
    }
    // BUGFIX #4 (docs/BUG_CATALOG.md#isearch-cgiisrch_apicxx): for the largest
    // start, the sum was a negative number.
    if (req.start <= meta.matching_record_count - req.max_hits) {
      links.next = BuildSearchLink(req, req.start + req.max_hits);
    }
  }
  EndSearchResponse(links);
  return 0;
}
