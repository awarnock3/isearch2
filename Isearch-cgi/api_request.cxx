// ISEARCH2-CLEANUP: processed 2026-08-16
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include "api_request.hxx"

#include <climits>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <string>

#include "api_config.hxx"
#include "common.hxx"

ApiTerm::ApiTerm()
  : phrase(false)
{
}

ApiRequest::ApiRequest()
  // Member-init order below must match declaration order in
  // api_request.hxx (rpn/infix/and_mode/synonyms sit between op and
  // element_set there) -- upstream's 2026-08-17 sync inserted those
  // fields into the header without reordering this list, which
  // compiled but triggered -Wreorder (member init always follows
  // declaration order regardless of list order; harmless here since no
  // initializer references another member, but not warning-clean).
  : search_type(SEARCH_SIMPLE), op(OP_OR), rpn(false), infix(false),
    and_mode(false), synonyms(false), element_set("B"), record_syntax("HTML"),
    byte_range(false), start(1), max_hits(API_DEFAULT_MAX_HITS),
    start_doc(1), end_doc(1), has_start_doc(false), has_end_doc(false), has_rect(false),
    rect_north(0.0), rect_south(0.0), rect_west(0.0), rect_east(0.0), include_url(true),
    include_headline(true), include_record_key(true), score_scale(100)
{
}

static LONG g_request_counter = 0;

/// Whether two HTTP methods are the same, in upper or lower case.
static bool IsMethod(const CHR *method, const CHR *target)
{
  if (method == nullptr || target == nullptr) {
    return false;
  }
  return StrCaseCmp(method, target) == 0;
}

/// Turns the name or the number of a format into its name here, such as
/// SUTRS for TEXT. False if there is no such format.
static bool ParseRecordSyntax(const CHR *raw, STRING *out)
{
  if (raw == nullptr || out == nullptr) {
    return true;
  }
  if (StrCaseCmp(raw, "TEXT") == 0 || StrCaseCmp(raw, "SUTRS") == 0 ||
      StrCaseCmp(raw, "1.2.840.10003.5.101") == 0 ||
      StrCaseCmp(raw, "1.2.840.10003.5.109") == 0) {
    *out = "SUTRS";
    return true;
  }
  if (StrCaseCmp(raw, "USMARC") == 0 || StrCaseCmp(raw, "1.2.840.10003.5.10") == 0) {
    *out = "USMARC";
    return true;
  }
  if (StrCaseCmp(raw, "HTML") == 0) {
    *out = "HTML";
    return true;
  }
  if (StrCaseCmp(raw, "1.2.840.10003.5.109.3") == 0 ||
      StrCaseCmp(raw, "1.2.840.10003.5.108") == 0 ||
      StrCaseCmp(raw, "1.2.840.10003.5.1000.34.1") == 0) {
    *out = "HTML";
    return true;
  }
  if (StrCaseCmp(raw, "SGML") == 0 ||
      StrCaseCmp(raw, "1.2.840.10003.5.109.9") == 0 ||
      StrCaseCmp(raw, "1.2.840.10003.5.1000.34.2") == 0) {
    *out = "SGML";
    return true;
  }
  if (StrCaseCmp(raw, "XML") == 0 ||
      StrCaseCmp(raw, "1.2.840.10003.5.109.10") == 0) {
    *out = "XML";
    return true;
  }
  if (StrCaseCmp(raw, "GRS-1") == 0 ||
      StrCaseCmp(raw, "1.2.840.10003.5.105") == 0) {
    *out = "GRS-1";
    return true;
  }
  return false;
}

/// Sets the message for an error.
static void SetError(STRING& error_detail, const CHR *message)
{
  error_detail = (message != nullptr) ? message : "Invalid request.";
}

/// Reads a number of 1 or more. False if it is not one.
static bool ParsePositiveInt(const CHR *raw, INT *value_out)
{
  if (raw == nullptr || raw[0] == '\0' || value_out == nullptr) {
    return false;
  }
  CHR *endptr = nullptr;
  const long parsed = strtol(raw, &endptr, 10);
  if (endptr == raw || *endptr != '\0' || parsed < 1) {
    return false;
  }
  // BUGFIX #1 (docs/BUG_CATALOG.md#isearch-cgiapi_requesthxx): the same
  // defect as Isearch-cgi/api_config.cxx's own BUGFIX #1, but more
  // severely reachable here -- this parses start/max_hits/score_scale
  // directly from untrusted GET query parameters or POST JSON body,
  // not just server-side environment variables. Confirmed via a live
  // repro through the public ParseRequest() API: max_hits=4294967297
  // (2^32+1) truncated to max_hits=1 and passed ValidateRequest()'s
  // range checks completely unnoticed -- an attacker-supplied
  // out-of-range value silently aliased to a "valid-looking" one
  // instead of being rejected. Fixed by rejecting values that don't
  // fit in INT instead of truncating them.
  if (parsed > INT_MAX) {
    return false;
  }
  *value_out = (INT)parsed;
  return true;
}

/// Reads true, false, 1, 0, yes, no, on or off. False if it is none of
/// them.
static bool ParseBoolean(const CHR *raw, bool *value_out)
{
  if (raw == nullptr || value_out == nullptr) {
    return false;
  }

  STRING value = raw;
  value.Trim();
  if (value.CaseEquals("true") || value.CaseEquals("1") ||
      value.CaseEquals("yes") || value.CaseEquals("on")) {
    *value_out = true;
    return true;
  }
  if (value.CaseEquals("false") || value.CaseEquals("0") ||
      value.CaseEquals("no") || value.CaseEquals("off")) {
    *value_out = false;
    return true;
  }
  return false;
}

/// Reads a number with a decimal point. False if it is not one.
static bool ParseDouble(const CHR *raw, DOUBLE *value_out)
{
  if (raw == nullptr || raw[0] == '\0' || value_out == nullptr) {
    return false;
  }
  CHR *endptr = nullptr;
  const double parsed = strtod(raw, &endptr);
  if (endptr == raw || *endptr != '\0') {
    return false;
  }
  *value_out = (DOUBLE)parsed;
  return true;
}

/// A parameter by its name, or by its older name if that is missing. Null
/// without either.
static const CHR *GetValue(CGIAPP *cgi, const CHR *primary, const CHR *alias)
{
  if (cgi == nullptr) {
    return nullptr;
  }

  PCHR value = nullptr;
  if (primary != nullptr && primary[0] != '\0') {
    value = cgi->GetValueByName(primary);
    if (value != nullptr && value[0] != '\0') {
      return value;
    }
  }
  if (alias != nullptr && alias[0] != '\0') {
    value = cgi->GetValueByName(alias);
    if (value != nullptr && value[0] != '\0') {
      return value;
    }
  }
  return nullptr;
}

/// Makes an identifier for a request that has none.
static void GenerateRequestId(STRING *request_id)
{
  if (request_id == nullptr || request_id->GetLength() > 0) {
    return;
  }
  CHR idbuf[64];
  ++g_request_counter;
  snprintf(idbuf, sizeof(idbuf), "req-%ld-%ld",
           (LONG)time(nullptr), g_request_counter);
  *request_id = idbuf;
}

/// Reads the kind of search. False if there is no such kind.
static bool ParseSearchType(const CHR *raw, SearchType *out)
{
  if (raw == nullptr || out == nullptr) {
    return true;
  }
  if (StrCaseCmp(raw, "simple") == 0) {
    *out = SEARCH_SIMPLE;
    return true;
  }
  if (StrCaseCmp(raw, "advanced") == 0) {
    *out = SEARCH_ADVANCED;
    return true;
  }
  if (StrCaseCmp(raw, "boolean") == 0) {
    *out = SEARCH_BOOLEAN;
    return true;
  }
  return false;
}

/// Reads the operator. False if there is no such operator.
static bool ParseOperator(const CHR *raw, BoolOperator *out)
{
  if (raw == nullptr || out == nullptr) {
    return true;
  }
  if (StrCaseCmp(raw, "or") == 0) {
    *out = OP_OR;
    return true;
  }
  if (StrCaseCmp(raw, "and") == 0) {
    *out = OP_AND;
    return true;
  }
  if (StrCaseCmp(raw, "andnot") == 0) {
    *out = OP_ANDNOT;
    return true;
  }
  if (StrCaseCmp(raw, "near") == 0) {
    *out = OP_NEAR;
    return true;
  }
  return false;
}

/// Reads the parameters term, field, weight and phrase, each of which can
/// come several times.
static void AddGetTerms(CGIAPP *cgi, std::vector<ApiTerm> *terms_out)
{
  if (cgi == nullptr || terms_out == nullptr) {
    return;
  }

  // BUGFIX #5 (docs/BUG_CATALOG.md#isearch-cgiapi_requesthxx-isearch-cgiapi_requestcxx):
  // only the first term= was read, and the others were dropped without a
  // word: "dust AND storm" answered "dust". The n'th field=, weight= and
  // phrase= belong to the n'th term=. An empty one ("field=") keeps the place.
  enum { TERM, FIELD, WEIGHT, PHRASE, KEYS };
  static const CHR *const keys[KEYS] = { "term", "field", "weight", "phrase" };
  std::vector<const CHR *> given[KEYS];
  for (INT4 i = 0; cgi->GetName(i) != nullptr; i++) {
    const CHR *name = cgi->GetName(i);
    const CHR *value = cgi->GetValue(i);
    if (name[0] == '\0') {  // no value: CGIAPP has the name in its place
      name = value;
      value = "";
    }
    for (INT k = 0; k < KEYS; k++) {
      if (strcmp(name, keys[k]) == 0) given[k].push_back(value);
    }
  }
  for (size_t i = 0; i < given[TERM].size(); i++) {
    if (given[TERM][i][0] == '\0') continue;
    ApiTerm term;
    term.term = given[TERM][i];
    if (i < given[FIELD].size()) term.field = given[FIELD][i];
    if (i < given[WEIGHT].size()) term.weight = given[WEIGHT][i];
    if (i < given[PHRASE].size()) ParseBoolean(given[PHRASE][i], &term.phrase);
    terms_out->push_back(term);
  }

  for (INT i = 1; i <= 64; i++) {
    CHR key[32];
    snprintf(key, sizeof(key), "TERM_%d", i);
    const CHR *term_value = cgi->GetValueByName(key);
    if (term_value == nullptr || term_value[0] == '\0') {
      continue;
    }

    ApiTerm term;
    term.term = term_value;

    snprintf(key, sizeof(key), "FIELD_%d", i);
    const CHR *field_value = cgi->GetValueByName(key);
    if (field_value != nullptr) {
      term.field = field_value;
    }

    snprintf(key, sizeof(key), "WEIGHT_%d", i);
    const CHR *weight_value = cgi->GetValueByName(key);
    if (weight_value != nullptr) {
      term.weight = weight_value;
    }

    snprintf(key, sizeof(key), "PHRASE_%d", i);
    const CHR *phrase_value = cgi->GetValueByName(key);
    if (phrase_value != nullptr) {
      bool phrase = false;
      if (ParseBoolean(phrase_value, &phrase) ||
          StrCaseCmp(phrase_value, "YES") == 0) {
        term.phrase = phrase;
      }
    }
    terms_out->push_back(term);
  }
}

/// Checks that the request has all it needs, and that the numbers are in
/// their limits.
static bool ValidateRequest(const ApiRequest& req, STRING& error_detail)
{
  if (req.database.GetLength() == 0) {
    SetError(error_detail, "Missing required parameter: database");
    return false;
  }
  if (req.q.GetLength() == 0 && req.terms.empty()) {
    SetError(error_detail, "Either q or at least one term is required.");
    return false;
  }
  if (req.start < 1) {
    SetError(error_detail, "start must be >= 1.");
    return false;
  }
  if (req.max_hits < 1) {
    SetError(error_detail, "max_hits must be >= 1.");
    return false;
  }
  if (req.max_hits > API_HARD_MAX_HITS) {
    SetError(error_detail, "max_hits exceeds configured hard limit.");
    return false;
  }
  if (req.rpn && req.infix) {
    SetError(error_detail, "rpn and infix cannot both be true.");
    return false;
  }
  if (req.rpn && req.and_mode) {
    SetError(error_detail, "rpn and and_mode cannot both be true.");
    return false;
  }
  if (req.infix && req.and_mode) {
    SetError(error_detail, "infix and and_mode cannot both be true.");
    return false;
  }
  if (req.has_start_doc && req.start_doc < 1) {
    SetError(error_detail, "start_doc must be >= 1.");
    return false;
  }
  if (req.has_end_doc && req.end_doc < 1) {
    SetError(error_detail, "end_doc must be >= 1.");
    return false;
  }
  if (req.has_start_doc && req.has_end_doc && req.end_doc < req.start_doc) {
    SetError(error_detail, "end_doc must be >= start_doc.");
    return false;
  }
  if (req.score_scale < 1) {
    SetError(error_detail, "score_scale must be >= 1.");
    return false;
  }
  for (size_t i = 0; i < req.terms.size(); i++) {
    if (req.terms[i].term.GetLength() == 0) {
      SetError(error_detail, "Each term entry must include a non-empty term.");
      return false;
    }
  }
  return true;
}

class JsonReader {
public:
  /// A reader for a JSON text, which has to stay in memory.
  explicit JsonReader(const CHR *text)
    : p(text != nullptr ? text : ""), pos(0), len(strlen(p))
  {
  }

  /// Goes past spaces and line ends.
  void SkipWs()
  {
    while (pos < len && isspace((unsigned char)p[pos])) {
      pos++;
    }
  }

  /// Goes past c if it comes next. False if it does not.
  bool Consume(CHR c)
  {
    SkipWs();
    if (pos < len && p[pos] == c) {
      pos++;
      return true;
    }
    return false;
  }

  /// Whether c comes next.
  bool Peek(CHR c)
  {
    SkipWs();
    return pos < len && p[pos] == c;
  }

  /// Reads a string with its escapes. False if there is none here.
  bool ParseString(STRING *out)
  {
    if (out == nullptr) return false;
    SkipWs();
    if (pos >= len || p[pos] != '"') return false;
    pos++;

    std::string result;
    while (pos < len) {
      CHR c = p[pos++];
      if (c == '"') {
        *out = result.c_str();
        return true;
      }
      if (c == '\\') {
        if (pos >= len) return false;
        CHR e = p[pos++];
        switch (e) {
          case '"': result.push_back('"'); break;
          case '\\': result.push_back('\\'); break;
          case '/': result.push_back('/'); break;
          case 'b': result.push_back('\b'); break;
          case 'f': result.push_back('\f'); break;
          case 'n': result.push_back('\n'); break;
          case 'r': result.push_back('\r'); break;
          case 't': result.push_back('\t'); break;
          // BUGFIX #2 and #7 (docs/BUG_CATALOG.md#isearch-cgiapi_requesthxx-isearch-cgiapi_requestcxx):
          // this put a '?' for every one of these, and later refused those
          // that are not in ISO 8859-1.
          case 'u': {
            const INT read = ReadJsonEscape(p + pos, len - pos, &result);
            if (read == 0) return false;
            pos += read;
            break;
          }
          default:
            return false;
        }
      } else {
        result.push_back(c);
      }
    }
    return false;
  }

  /// Reads true or false. False if neither is here.
  bool ParseBool(bool *out)
  {
    if (out == nullptr) return false;
    SkipWs();
    if (pos + 4 <= len && strncmp(p + pos, "true", 4) == 0) {
      pos += 4;
      *out = true;
      return true;
    }
    if (pos + 5 <= len && strncmp(p + pos, "false", 5) == 0) {
      pos += 5;
      *out = false;
      return true;
    }
    return false;
  }

  /// Reads a number as text. False if there is none here.
  bool ParseNumberToken(STRING *out)
  {
    if (out == nullptr) return false;
    SkipWs();
    size_t start = pos;
    if (pos < len && (p[pos] == '-' || p[pos] == '+')) pos++;
    bool have_digits = false;
    while (pos < len && isdigit((unsigned char)p[pos])) {
      have_digits = true;
      pos++;
    }
    if (pos < len && p[pos] == '.') {
      pos++;
      while (pos < len && isdigit((unsigned char)p[pos])) {
        have_digits = true;
        pos++;
      }
    }
    if (!have_digits) return false;
    if (pos < len && (p[pos] == 'e' || p[pos] == 'E')) {
      pos++;
      if (pos < len && (p[pos] == '+' || p[pos] == '-')) pos++;
      bool exp_digits = false;
      while (pos < len && isdigit((unsigned char)p[pos])) {
        exp_digits = true;
        pos++;
      }
      if (!exp_digits) return false;
    }
    *out = STRING(p + start, pos - start);
    return true;
  }

  /// Whether nothing is left but spaces.
  bool AtEnd()
  {
    SkipWs();
    return pos >= len;
  }

private:
  const CHR *p;
  size_t pos;
  size_t len;
};

/// Reads the array "terms" of a JSON request.
static bool ParseJsonTerms(JsonReader *jr, std::vector<ApiTerm> *terms_out,
                           STRING& error_detail)
{
  if (!jr->Consume('[')) {
    SetError(error_detail, "terms must be a JSON array.");
    return false;
  }
  if (jr->Consume(']')) {
    return true;
  }

  while (true) {
    if (!jr->Consume('{')) {
      SetError(error_detail, "Each terms entry must be a JSON object.");
      return false;
    }

    ApiTerm term;
    if (!jr->Consume('}')) {
      while (true) {
        STRING key;
        if (!jr->ParseString(&key)) {
          SetError(error_detail, "Invalid terms object key.");
          return false;
        }
        if (!jr->Consume(':')) {
          SetError(error_detail, "Invalid terms object syntax.");
          return false;
        }

        if (key.CaseEquals("term")) {
          if (!jr->ParseString(&term.term)) {
            SetError(error_detail, "terms[].term must be a string.");
            return false;
          }
        } else if (key.CaseEquals("field")) {
          if (!jr->ParseString(&term.field)) {
            SetError(error_detail, "terms[].field must be a string.");
            return false;
          }
        } else if (key.CaseEquals("weight")) {
          if (jr->Peek('"')) {
            if (!jr->ParseString(&term.weight)) {
              SetError(error_detail, "terms[].weight must be string or number.");
              return false;
            }
          } else {
            STRING token;
            if (!jr->ParseNumberToken(&token)) {
              SetError(error_detail, "terms[].weight must be string or number.");
              return false;
            }
            term.weight = token;
          }
        } else if (key.CaseEquals("phrase")) {
          bool phrase = false;
          if (!jr->ParseBool(&phrase)) {
            SetError(error_detail, "terms[].phrase must be boolean.");
            return false;
          }
          term.phrase = phrase;
        } else {
          SetError(error_detail, "Unknown field in terms[] entry.");
          return false;
        }

        if (jr->Consume('}')) break;
        if (!jr->Consume(',')) {
          SetError(error_detail, "Invalid terms object delimiter.");
          return false;
        }
      }
    }

    if (term.term.GetLength() == 0) {
      SetError(error_detail, "Each terms entry must include term.");
      return false;
    }
    terms_out->push_back(term);

    if (jr->Consume(']')) break;
    if (!jr->Consume(',')) {
      SetError(error_detail, "Invalid terms array delimiter.");
      return false;
    }
  }
  return true;
}

/// Reads a JSON request. A field that it does not know is an error.
static bool ParsePostJson(const CHR *body, ApiRequest& out, STRING& error_detail)
{
  JsonReader jr(body);
  if (!jr.Consume('{')) {
    SetError(error_detail, "JSON body must be an object.");
    return false;
  }

  if (!jr.Consume('}')) {
    while (true) {
      STRING key;
      if (!jr.ParseString(&key)) {
        SetError(error_detail, "Invalid JSON object key.");
        return false;
      }
      if (!jr.Consume(':')) {
        SetError(error_detail, "Invalid JSON object syntax.");
        return false;
      }

      if (key.CaseEquals("database")) {
        if (!jr.ParseString(&out.database)) {
          SetError(error_detail, "database must be a string.");
          return false;
        }
      } else if (key.CaseEquals("q")) {
        if (!jr.ParseString(&out.q)) {
          SetError(error_detail, "q must be a string.");
          return false;
        }
      } else if (key.CaseEquals("search_type")) {
        STRING value;
        if (!jr.ParseString(&value) || !ParseSearchType(value, &out.search_type)) {
          SetError(error_detail, "search_type must be simple, advanced, or boolean.");
          return false;
        }
      } else if (key.CaseEquals("operator")) {
        STRING value;
        if (!jr.ParseString(&value) || !ParseOperator(value, &out.op)) {
          SetError(error_detail, "operator must be and, or, andnot, or near.");
          return false;
        }
      } else if (key.CaseEquals("rpn")) {
        bool value = false;
        if (!jr.ParseBool(&value)) {
          SetError(error_detail, "rpn must be boolean.");
          return false;
        }
        out.rpn = value;
      } else if (key.CaseEquals("infix")) {
        bool value = false;
        if (!jr.ParseBool(&value)) {
          SetError(error_detail, "infix must be boolean.");
          return false;
        }
        out.infix = value;
      } else if (key.CaseEquals("and_mode")) {
        bool value = false;
        if (!jr.ParseBool(&value)) {
          SetError(error_detail, "and_mode must be boolean.");
          return false;
        }
        out.and_mode = value;
      } else if (key.CaseEquals("synonyms")) {
        bool value = false;
        if (!jr.ParseBool(&value)) {
          SetError(error_detail, "synonyms must be boolean.");
          return false;
        }
        out.synonyms = value;
      } else if (key.CaseEquals("terms")) {
        if (!ParseJsonTerms(&jr, &out.terms, error_detail)) {
          return false;
        }
      } else if (key.CaseEquals("element_set")) {
        if (!jr.ParseString(&out.element_set)) {
          SetError(error_detail, "element_set must be a string.");
          return false;
        }
      } else if (key.CaseEquals("record_syntax") || key.CaseEquals("RecordSyntax")) {
        STRING value;
        if (!jr.ParseString(&value) ||
            !ParseRecordSyntax(value, &value)) {
          SetError(error_detail, "record_syntax must be SUTRS or HTML.");
          return false;
        }
        out.record_syntax = value;
      } else if (key.CaseEquals("doc_type_options")) {
        if (!jr.Consume('[')) {
          SetError(error_detail, "doc_type_options must be an array.");
          return false;
        }
        if (!jr.Consume(']')) {
          while (true) {
            STRING opt;
            if (!jr.ParseString(&opt)) {
              SetError(error_detail, "doc_type_options entries must be strings.");
              return false;
            }
            out.doc_type_options.push_back(opt);
            if (jr.Consume(']')) break;
            if (!jr.Consume(',')) {
              SetError(error_detail, "Invalid doc_type_options delimiter.");
              return false;
            }
          }
        }
      } else if (key.CaseEquals("highlight_prefix")) {
        if (!jr.ParseString(&out.highlight_prefix)) {
          SetError(error_detail, "highlight_prefix must be a string.");
          return false;
        }
      } else if (key.CaseEquals("highlight_suffix")) {
        if (!jr.ParseString(&out.highlight_suffix)) {
          SetError(error_detail, "highlight_suffix must be a string.");
          return false;
        }
      } else if (key.CaseEquals("byte_range")) {
        bool value = false;
        if (!jr.ParseBool(&value)) {
          SetError(error_detail, "byte_range must be boolean.");
          return false;
        }
        out.byte_range = value;
      } else if (key.CaseEquals("start")) {
        STRING token;
        if (!jr.ParseNumberToken(&token) || !ParsePositiveInt(token, &out.start)) {
          SetError(error_detail, "start must be a positive integer.");
          return false;
        }
      } else if (key.CaseEquals("max_hits")) {
        STRING token;
        if (!jr.ParseNumberToken(&token) || !ParsePositiveInt(token, &out.max_hits)) {
          SetError(error_detail, "max_hits must be a positive integer.");
          return false;
        }
      } else if (key.CaseEquals("start_doc")) {
        STRING token;
        if (!jr.ParseNumberToken(&token) || !ParsePositiveInt(token, &out.start_doc)) {
          SetError(error_detail, "start_doc must be a positive integer.");
          return false;
        }
        out.has_start_doc = true;
      } else if (key.CaseEquals("end_doc")) {
        STRING token;
        if (!jr.ParseNumberToken(&token) || !ParsePositiveInt(token, &out.end_doc)) {
          SetError(error_detail, "end_doc must be a positive integer.");
          return false;
        }
        out.has_end_doc = true;
      } else if (key.CaseEquals("rect")) {
        STRING token;
        if (!jr.Consume('[')) {
          SetError(error_detail, "rect must be an array of four numbers.");
          return false;
        }
        DOUBLE values[4];
        for (INT i = 0; i < 4; i++) {
          if (!jr.ParseNumberToken(&token) || !ParseDouble(token, &values[i])) {
            SetError(error_detail, "rect must contain four numeric values.");
            return false;
          }
          if (i < 3 && !jr.Consume(',')) {
            SetError(error_detail, "rect must contain four numeric values.");
            return false;
          }
        }
        if (!jr.Consume(']')) {
          SetError(error_detail, "rect must contain exactly four values.");
          return false;
        }
        out.has_rect = true;
        out.rect_north = values[0];
        out.rect_south = values[1];
        out.rect_west = values[2];
        out.rect_east = values[3];
      } else if (key.CaseEquals("include_url")) {
        bool value = false;
        if (!jr.ParseBool(&value)) {
          SetError(error_detail, "include_url must be boolean.");
          return false;
        }
        out.include_url = value;
      } else if (key.CaseEquals("include_headline")) {
        bool value = false;
        if (!jr.ParseBool(&value)) {
          SetError(error_detail, "include_headline must be boolean.");
          return false;
        }
        out.include_headline = value;
      } else if (key.CaseEquals("include_record_key")) {
        bool value = false;
        if (!jr.ParseBool(&value)) {
          SetError(error_detail, "include_record_key must be boolean.");
          return false;
        }
        out.include_record_key = value;
      } else if (key.CaseEquals("score_scale")) {
        STRING token;
        if (!jr.ParseNumberToken(&token) ||
            !ParsePositiveInt(token, &out.score_scale)) {
          SetError(error_detail, "score_scale must be a positive integer.");
          return false;
        }
      } else if (key.CaseEquals("request_id")) {
        if (!jr.ParseString(&out.request_id)) {
          SetError(error_detail, "request_id must be a string.");
          return false;
        }
      } else {
        SetError(error_detail, "Unsupported JSON field in request body.");
        return false;
      }

      if (jr.Consume('}')) break;
      if (!jr.Consume(',')) {
        SetError(error_detail, "Invalid JSON delimiter.");
        return false;
      }
    }
  }

  if (!jr.AtEnd()) {
    SetError(error_detail, "Unexpected trailing content in JSON body.");
    return false;
  }
  return true;
}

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
      CHR a = (CHR)tolower((unsigned char)value[i + j]);
      CHR b = (CHR)tolower((unsigned char)needle[j]);
      if (a != b) break;
    }
    if (j == needle_len) return true;
  }
  return false;
}

/// Whether the path of the URL has a database in it, as in "/MAIL/search".
/// Gets its name.
static bool PathProvidesDatabase(STRING *database_out)
{
  if (database_out == nullptr) {
    return false;
  }

  const CHR *path_info = getenv("PATH_INFO");
  if (path_info == nullptr || path_info[0] == '\0') {
    return false;
  }
  // BUGFIX #6 (docs/BUG_CATALOG.md#isearch-cgiapi_requesthxx-isearch-cgiapi_requestcxx):
  // without a database, /api/v1/search was a search in a database named "v1".
  if ((strncmp(path_info, "/api/v1", 7) == 0 ||
       strncmp(path_info, "/v1/api", 7) == 0) &&
      (path_info[7] == '/' || path_info[7] == '\0')) {
    path_info += 7;
  }

  STRING endpoint = ExtractPathParam(path_info, 1);
  STRING database = ExtractPathParam(path_info, 0);

  if (!(endpoint.CaseEquals("search") || endpoint.CaseEquals("fetch"))) {
    // Support prefixed forms like /v1/api/{database}/search and /api/v1/{database}/search.
    for (INT i = 2; i <= 5; i++) {
      endpoint = ExtractPathParam(path_info, i);
      if (endpoint.CaseEquals("search") || endpoint.CaseEquals("fetch")) {
        database = ExtractPathParam(path_info, i - 1);
        break;
      }
    }
  }

  if (!(endpoint.CaseEquals("search") || endpoint.CaseEquals("fetch")) ||
      database.GetLength() == 0) {
    return false;
  }

  *database_out = database;
  return true;
}

/// Reads a request from the parameters of the URL. One that it does not
/// know is an error.
static bool ParseGetRequest(CGIAPP *cgi, ApiRequest& out, STRING& error_detail)
{
  if (cgi == nullptr) {
    SetError(error_detail, "GET request requires CGI parameter parser.");
    return false;
  }

  // Reject unknown parameter names so typos (e.g. max_hist) are caught.
  static const CHR *const known_params[] = {
    "database", "DATABASE",
    "q", "ISEARCH_TERM",
    "search_type", "SEARCH_TYPE",
    "operator", "OPERATOR",
    "term", "field", "weight", "phrase",
    "element_set", "ELEMENT_SET",
    "record_syntax", "RecordSyntax",
    "start", "START",
    "max_hits", "MAXHITS",
    "include_url",
    "include_headline",
    "include_record_key",
    "score_scale",
    "request_id",
    // Merge-conflict fix (2026-08-17 sync from upstream): the allowlist
    // below was missing every one of the parameter names this same
    // upstream commit's own ParseGetRequest() body parses a few lines
    // down (rpn/infix/and_mode/synonyms/highlight_prefix/
    // highlight_suffix/byte_range/start_doc/end_doc/rect) -- without
    // these, the loop below would reject any GET request using upstream's
    // own new features with "Unknown parameter" before ever reaching the
    // code that handles them. doc_type_option_N/OPTION_N are indexed like
    // term_N/field_N/weight_N/phrase_N above, so they get the same
    // prefix-skip treatment instead of a fixed-name entry here.
    "rpn", "RPN",
    "infix", "INFIX",
    "and_mode", "AND",
    "synonyms", "SYN",
    "highlight_prefix", "PREFIX",
    "highlight_suffix", "SUFFIX",
    "byte_range", "BYTERANGE",
    "start_doc", "STARTDOC",
    "end_doc", "ENDDOC",
    "rect",
    nullptr
  };

  for (INT4 i = 0; ; i++) {
    const CHR *name = cgi->GetName(i);
    if (name == nullptr) break;
    if (name[0] == '\0') continue;

    // Skip indexed term/field/weight/phrase (term_0, field_1, …) and
    // doc_type_option/OPTION (doc_type_option_1, OPTION_2, …).
    if (strncasecmp(name, "term",   4) == 0 ||
        strncasecmp(name, "field",  5) == 0 ||
        strncasecmp(name, "weight", 6) == 0 ||
        strncasecmp(name, "phrase", 6) == 0 ||
        strncasecmp(name, "doc_type_option", 15) == 0 ||
        strncasecmp(name, "option", 6) == 0) {
      continue;
    }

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
      SetError(error_detail, msg_cstr);
      delete [] msg_cstr;
      return false;
    }
  }

  const CHR *value = nullptr;

  value = GetValue(cgi, "database", "DATABASE");
  if (value != nullptr) out.database = value;

  value = GetValue(cgi, "q", "ISEARCH_TERM");
  if (value != nullptr) out.q = value;

  value = GetValue(cgi, "search_type", "SEARCH_TYPE");
  if (!ParseSearchType(value, &out.search_type)) {
    SetError(error_detail, "search_type must be simple, advanced, or boolean.");
    return false;
  }

  value = GetValue(cgi, "operator", "OPERATOR");
  if (!ParseOperator(value, &out.op)) {
    SetError(error_detail, "operator must be and, or, andnot, or near.");
    return false;
  }
  value = GetValue(cgi, "rpn", "RPN");
  if (value != nullptr && value[0] != '\0' && !ParseBoolean(value, &out.rpn)) {
    SetError(error_detail, "rpn must be boolean.");
    return false;
  }
  value = GetValue(cgi, "infix", "INFIX");
  if (value != nullptr && value[0] != '\0' && !ParseBoolean(value, &out.infix)) {
    SetError(error_detail, "infix must be boolean.");
    return false;
  }
  value = GetValue(cgi, "and_mode", "AND");
  if (value != nullptr && value[0] != '\0' && !ParseBoolean(value, &out.and_mode)) {
    SetError(error_detail, "and_mode must be boolean.");
    return false;
  }
  value = GetValue(cgi, "synonyms", "SYN");
  if (value != nullptr && value[0] != '\0' && !ParseBoolean(value, &out.synonyms)) {
    SetError(error_detail, "synonyms must be boolean.");
    return false;
  }

  AddGetTerms(cgi, &out.terms);

  value = GetValue(cgi, "element_set", "ELEMENT_SET");
  if (value != nullptr && value[0] != '\0') out.element_set = value;

  value = GetValue(cgi, "record_syntax", "RecordSyntax");
  if (value != nullptr && value[0] != '\0') {
    if (!ParseRecordSyntax(value, &out.record_syntax)) {
      SetError(error_detail, "record_syntax must be SUTRS or HTML.");
      return false;
    }
  }
  // Repeated, as the OpenAPI file has it, or numbered.
  for (INT4 i = 0; cgi->GetName(i) != nullptr; i++) {
    if (strcmp(cgi->GetName(i), "doc_type_option") == 0) {
      out.doc_type_options.push_back(STRING(cgi->GetValue(i)));
    }
  }
  for (INT i = 1; i <= 32; i++) {
    CHR key[32];
    snprintf(key, sizeof(key), "doc_type_option_%d", i);
    value = cgi->GetValueByName(key);
    if (value != nullptr && value[0] != '\0') {
      out.doc_type_options.push_back(STRING(value));
    }
    snprintf(key, sizeof(key), "OPTION_%d", i);
    value = cgi->GetValueByName(key);
    if (value != nullptr && value[0] != '\0') {
      out.doc_type_options.push_back(STRING(value));
    }
  }
  value = GetValue(cgi, "highlight_prefix", "PREFIX");
  if (value != nullptr && value[0] != '\0') out.highlight_prefix = value;
  value = GetValue(cgi, "highlight_suffix", "SUFFIX");
  if (value != nullptr && value[0] != '\0') out.highlight_suffix = value;
  value = GetValue(cgi, "byte_range", "BYTERANGE");
  if (value != nullptr && value[0] != '\0' && !ParseBoolean(value, &out.byte_range)) {
    SetError(error_detail, "byte_range must be boolean.");
    return false;
  }

  value = GetValue(cgi, "start", "START");
  if (value != nullptr && value[0] != '\0') {
    if (!ParsePositiveInt(value, &out.start)) {
      SetError(error_detail, "start must be a positive integer.");
      return false;
    }
  }

  value = GetValue(cgi, "max_hits", "MAXHITS");
  if (value != nullptr && value[0] != '\0') {
    if (!ParsePositiveInt(value, &out.max_hits)) {
      SetError(error_detail, "max_hits must be a positive integer.");
      return false;
    }
  }
  value = GetValue(cgi, "start_doc", "STARTDOC");
  if (value != nullptr && value[0] != '\0') {
    if (!ParsePositiveInt(value, &out.start_doc)) {
      SetError(error_detail, "start_doc must be a positive integer.");
      return false;
    }
    out.has_start_doc = true;
  }
  value = GetValue(cgi, "end_doc", "ENDDOC");
  if (value != nullptr && value[0] != '\0') {
    if (!ParsePositiveInt(value, &out.end_doc)) {
      SetError(error_detail, "end_doc must be a positive integer.");
      return false;
    }
    out.has_end_doc = true;
  }
  value = cgi->GetValueByName("rect");
  if (value != nullptr && value[0] != '\0') {
    CHR *buf = strdup(value);
    if (buf == nullptr) {
      SetError(error_detail, "Failed to parse rect.");
      return false;
    }
    CHR *save = nullptr;
    CHR *tok = strtok_r(buf, ",", &save);
    DOUBLE vals[4];
    INT idx = 0;
    while (tok != nullptr && idx < 4) {
      STRING t = tok;
      t.Trim();
      if (!ParseDouble(t, &vals[idx])) {
        free(buf);
        SetError(error_detail, "rect must contain four numeric values.");
        return false;
      }
      idx++;
      tok = strtok_r(nullptr, ",", &save);
    }
    if (idx != 4 || tok != nullptr) {
      free(buf);
      SetError(error_detail, "rect must contain exactly four values.");
      return false;
    }
    free(buf);
    out.has_rect = true;
    out.rect_north = vals[0];
    out.rect_south = vals[1];
    out.rect_west = vals[2];
    out.rect_east = vals[3];
  }

  value = cgi->GetValueByName("include_url");
  if (value != nullptr && value[0] != '\0') {
    if (!ParseBoolean(value, &out.include_url)) {
      SetError(error_detail, "include_url must be boolean.");
      return false;
    }
  }

  value = cgi->GetValueByName("include_headline");
  if (value != nullptr && value[0] != '\0') {
    if (!ParseBoolean(value, &out.include_headline)) {
      SetError(error_detail, "include_headline must be boolean.");
      return false;
    }
  }

  value = cgi->GetValueByName("include_record_key");
  if (value != nullptr && value[0] != '\0') {
    if (!ParseBoolean(value, &out.include_record_key)) {
      SetError(error_detail, "include_record_key must be boolean.");
      return false;
    }
  }

  value = cgi->GetValueByName("score_scale");
  if (value != nullptr && value[0] != '\0') {
    if (!ParsePositiveInt(value, &out.score_scale)) {
      SetError(error_detail, "score_scale must be a positive integer.");
      return false;
    }
  }

  value = cgi->GetValueByName("request_id");
  if (value != nullptr && value[0] != '\0') out.request_id = value;

  if (out.database.GetLength() == 0) {
    PathProvidesDatabase(&out.database);
  }

  return ValidateRequest(out, error_detail);
}

/// Reads a request from a JSON body, which it takes from the standard input
/// if body is null.
static bool ParsePostRequest(const CHR *body, ApiRequest& out, STRING& error_detail)
{
  const CHR *content_type = getenv("CONTENT_TYPE");
  if ((content_type == nullptr || content_type[0] == '\0')) {
    content_type = getenv("HTTP_CONTENT_TYPE");
  }
  if (!ContainsNoCase(content_type, "application/json")) {
    SetError(error_detail, "Unsupported Content-Type; expected application/json.");
    return false;
  }

  std::string stdin_body;
  if (body == nullptr) {
    // BUGFIX #4 (docs/BUG_CATALOG.md#isearch-cgiapi_requesthxx-isearch-cgiapi_requestcxx):
    // this used to read until end of file. A web server need not close stdin
    // after the body (RFC 3875 section 4.2), and then the request never ended.
    stdin_body = ReadRequestBody();
    body = stdin_body.c_str();
  }

  if (body == nullptr || body[0] == '\0') {
    SetError(error_detail, "POST body is required.");
    return false;
  }

  if (!ParsePostJson(body, out, error_detail)) {
    return false;
  }

  if (out.database.GetLength() == 0) {
    PathProvidesDatabase(&out.database);
  }

  return ValidateRequest(out, error_detail);
}

bool ParseRequest(CGIAPP* cgi, const CHR* method, const CHR* body,
                  ApiRequest& out, STRING& error_detail)
{
  error_detail = "";
  out = ApiRequest();

  const CHR *effective_method = method;
  if (effective_method == nullptr || effective_method[0] == '\0') {
    effective_method = getenv("REQUEST_METHOD");
  }
  if (effective_method == nullptr || effective_method[0] == '\0') {
    SetError(error_detail, "REQUEST_METHOD is required.");
    return false;
  }

  bool ok = false;
  if (IsMethod(effective_method, "GET")) {
    ok = ParseGetRequest(cgi, out, error_detail);
  } else if (IsMethod(effective_method, "POST")) {
    ok = ParsePostRequest(body, out, error_detail);
  } else {
    SetError(error_detail, "Unsupported method. Expected GET or POST.");
    return false;
  }

  if (!ok) {
    return false;
  }

  GenerateRequestId(&out.request_id);
  return true;
}
