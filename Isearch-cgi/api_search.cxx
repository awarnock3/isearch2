// ISEARCH2-CLEANUP: processed 2026-08-16
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include "api_search.hxx"

#include <string.h>
#include <time.h>
#include <stdlib.h>

#include "infix2rpn.hxx"
#include "isearch.hxx"
#include "tokengen.hxx"
#include "vidb.hxx"

/// The name of a kind of search.
static const CHR *SearchTypeName(const SearchType type)
{
  switch (type) {
    case SEARCH_ADVANCED: return "advanced";
    case SEARCH_BOOLEAN: return "boolean";
    case SEARCH_SIMPLE:
    default: return "simple";
  }
}

/// The operator as it stands in a query, with spaces around it.
static const CHR *OperatorToken(const BoolOperator op)
{
  switch (op) {
    case OP_AND: return " and ";
    case OP_ANDNOT: return " andnot ";
    case OP_NEAR: return " near ";
    case OP_OR:
    default: return " or ";
  }
}

// True for one word that would be an operator or a parenthesis in a query.
// BUGFIX #4 (docs/BUG_CATALOG.md#isearch-cgiapi_searchhxx-isearch-cgiapi_searchcxx):
// term=not&term=whale is about two words, whatever they mean elsewhere.
/// Whether a term would be an operator or a parenthesis in a query, so that
/// it needs quotes.
static bool IsSyntax(const STRING& term)
{
  const std::string text = (const char *)term;
  if (text.find_first_of(" \t\r\n\"") != std::string::npos) {
    return false;
  }
  STRING word = term;
  return (word ^= "AND") || (word ^= "OR") || (word ^= "ANDNOT") ||
      (word ^= "NOT") || OPERATOR::IsNear(word) ||
      text.find_first_of("()!") != std::string::npos ||
      text.find("&&") != std::string::npos ||
      text.find("||") != std::string::npos;
}

/// Makes one query of the terms of a request, with the operator between
/// them.
static void BuildQueryFromTerms(const ApiRequest& req, STRING *query)
{
  if (query == nullptr || req.terms.empty()) {
    return;
  }

  *query = "";
  for (size_t i = 0; i < req.terms.size(); i++) {
    const ApiTerm& t = req.terms[i];
    if (t.term.GetLength() == 0) {
      continue;
    }

    if (query->GetLength() > 0) {
      query->Cat(OperatorToken(req.op));
    }

    if (t.field.GetLength() > 0 && !t.field.CaseEquals("FULLTEXT")) {
      query->Cat(t.field);
      query->Cat("/");
    }

    if (t.phrase || IsSyntax(t.term)) {
      query->Cat("\"");
      query->Cat(t.term);
      query->Cat("\"");
    } else {
      query->Cat(t.term);
    }

    if (t.weight.GetLength() > 0) {
      query->Cat(":");
      query->Cat(t.weight);
    }
  }
}

/// Whether there is an operator in the query.
static bool HasBooleanTokens(const STRING& query_text)
{
  TOKENGEN token_gen(query_text);
  STRING token;
  const INT total = token_gen.GetTotalEntries();
  for (INT i = 1; i <= total; i++) {
    token_gen.GetEntry(i, &token);
    if ((token ^= "AND") || (token ^= "OR") || (token ^= "ANDNOT") ||
        (token == "||") || (token == "&&") || (token == "&!") ||
         OPERATOR::IsNear(token)) {
      return true;
    }
  }
  return false;
}

/// Makes the query for the engine from the request. False if it is not
/// valid, and then error_detail says why.
static bool BuildSquery(const ApiRequest& req, SQUERY *search_query,
                        STRING *interpreted_query, STRING& error_detail)
{
  if (search_query == nullptr || interpreted_query == nullptr) {
    error_detail = "Internal error building query.";
    return false;
  }

  STRING query_text = req.q;
  if (query_text.GetLength() == 0) {
    BuildQueryFromTerms(req, &query_text);
  }
  query_text.Trim();

  if (query_text.GetLength() == 0) {
    error_detail = "Empty query.";
    return false;
  }

  *interpreted_query = query_text;

  // BUGFIX #1 (docs/BUG_CATALOG.md#isearch-cgiapi_searchhxx-isearch-cgiapi_searchcxx):
  // req.rpn means query_text is *already* in RPN (postfix) form -- exactly
  // what SQUERY::SetRpnTerm() expects directly (src/squery.cxx: it just
  // pushes tokens onto an operand/operator stack in the order given, no
  // precedence handling). INFIX2RPN::Parse() below does the opposite
  // conversion (infix -> rpn) and was being applied here too, before this
  // fix, confirmed via a live repro: a valid RPN query ("Watersheds
  // Oceanography AND") submitted with rpn=true was rejected outright with
  // a 422 "query was unparseable" -- InputParsedOK()'s already-RPN-shaped
  // token stream doesn't satisfy the infix parser's own well-formedness
  // check. req.rpn/req.infix/req.and_mode are mutually exclusive
  // (enforced by api_request.cxx's ValidateRequest() before this
  // function is ever reached), so handling req.rpn here first and
  // returning is safe.
  if (req.rpn) {
    search_query->SetRpnTerm(query_text);
    return true;
  }

  // BUGFIX #2 (docs/BUG_CATALOG.md#isearch-cgiapi_searchhxx-isearch-cgiapi_searchcxx):
  // the operator was only used for "and" in a simple search, and between
  // terms[] in a boolean one. Everywhere else "andnot" was an OR.
  // A simple "and" is left to AndSearch(), in ExecuteSearch().
  const bool several_terms = req.q.GetLength() == 0 && req.terms.size() > 1;
  const bool use_operator = req.op != OP_OR &&
      !(req.op == OP_AND && req.search_type == SEARCH_SIMPLE);
  const bool force_rpn = req.infix || req.search_type == SEARCH_BOOLEAN ||
      several_terms || use_operator;

  if (!force_rpn && req.search_type == SEARCH_SIMPLE) {
    search_query->SetTerm(query_text);
    return true;
  }

  if (!force_rpn && req.search_type == SEARCH_ADVANCED) {
    if (HasBooleanTokens(query_text)) {
      STRING processed;
      INFIX2RPN parser;
      parser.SetDefaultOp("AND");
      parser.Parse(query_text, &processed);
      if (!parser.InputParsedOK()) {
        parser.GetErrorMessage(&error_detail);
        return false;
      }
      search_query->SetRpnTerm(processed);
      return true;
    }
    search_query->SetTerm(query_text);
    return true;
  }

  STRING processed;
  INFIX2RPN parser;
  // Between words with no operator of their own.
  parser.SetDefaultOp(req.op == OP_ANDNOT ? "ANDNOT" :
                      req.op == OP_NEAR ? "NEAR" : "AND");
  parser.Parse(query_text, &processed);
  if (!parser.InputParsedOK()) {
    parser.GetErrorMessage(&error_detail);
    return false;
  }
  search_query->SetRpnTerm(processed);
  return true;
}

/// The URL of a document below DOCUMENT_ROOT, or an empty string.
static void BuildResultUrl(const STRING& full_name, STRING *url_out)
{
  if (url_out == nullptr) {
    return;
  }
  *url_out = "";

  CHR *name = full_name.NewCString();
  if (name == nullptr) {
    return;
  }

  const CHR *url = UrlOfFile(name);
  if (url != nullptr) {
    *url_out = url;
  }

  delete [] name;
}

int ExecuteSearch(const ApiRequest& req, const ApiConfig& cfg,
                  ApiSearchMeta& meta, std::vector<ApiHit>& hits,
                  STRING& error_detail)
{
  hits.clear();
  error_detail = "";

  meta = ApiSearchMeta();
  meta.request_id = req.request_id;
  meta.database = req.database;
  meta.search_type = SearchTypeName(req.search_type);
  meta.start = req.start;
  meta.max_hits = req.max_hits;

  STRING db_path = cfg.db_path;
  if (db_path.GetLength() == 0) {
    db_path = ".";
  }

  SQUERY query;
  STRING interpreted_query;
  if (!BuildSquery(req, &query, &interpreted_query, error_detail)) {
    return 422;
  }
  meta.interpreted_query = interpreted_query;

  STRLIST options;
  for (size_t i = 0; i < req.doc_type_options.size(); i++) {
    options.AddEntry(req.doc_type_options[i]);
  }
  VIDB *pdb = new VIDB(db_path, req.database, options);
  if (pdb == nullptr) {
    error_detail = "Failed to open database.";
    return 500;
  }

  if (pdb->GetTotalRecords() <= 0) {
    error_detail = "Database does not exist or is corrupted.";
    delete pdb;
    return 404;
  }

  if (req.synonyms) {
    query.OpenThesaurus(db_path, req.database, pdb->GetFolding());
    query.ExpandQuery();
    query.CloseThesaurus();
  }

  if (req.has_rect) {
    CHR rectangle[128];
    snprintf(rectangle, sizeof(rectangle), "RECT{%.17g %.17g %.17g %.17g}",
             req.rect_north, req.rect_south, req.rect_west, req.rect_east);
    // Append to the parsed stack so the original query's grouping is preserved.
    SQUERY spatial;
    spatial.SetTerm(rectangle);
    OPSTACK stack, spatial_stack;
    query.GetOpstack(&stack);
    spatial.GetOpstack(&spatial_stack);
    POPOBJ area = nullptr;
    spatial_stack >> area;
    stack << area;
    OPERATOR conjunction;
    conjunction.SetOperatorType(OperatorAnd);
    stack << conjunction;
    query.SetOpstack(stack);
    STRING combined = "(";
    combined.Cat(meta.interpreted_query);
    combined.Cat(") AND ");
    meta.interpreted_query = combined;
    meta.interpreted_query.Cat(rectangle);
  }

  // BUGFIX #3 (docs/BUG_CATALOG.md#isearch-cgiapi_searchhxx-isearch-cgiapi_searchcxx):
  // NEAR gave an empty list.
  if (!pdb->CheckQuery(query, &error_detail)) {
    delete pdb;
    return 422;
  }

  const time_t start_time = time(nullptr);
  PIRSET pirset = nullptr;
  if ((req.op == OP_AND || req.and_mode) && req.search_type == SEARCH_SIMPLE &&
      !req.rpn && !req.infix) {
    pirset = pdb->AndSearch(query);
  } else {
    pirset = pdb->Search(query);
  }
  const time_t end_time = time(nullptr);

  if (pirset == nullptr) {
    pdb->GetSearchError(&error_detail);
    if (error_detail.GetLength() == 0)
      error_detail = "Search execution failed.";
    delete pdb;
    return 500;
  }

  // BUGFIX #5 (docs/BUG_CATALOG.md#isearch-cgiapi_searchhxx-isearch-cgiapi_searchcxx):
  // a misspelled field looked the same as a word that is in no document.
  meta.warnings = pdb->GetRemarks();
  pirset->SortByScore();

  INT hit_count = pirset->GetTotalEntries();
  INT present_start = req.start;
  INT present_limit = req.max_hits;
  if (req.has_start_doc) present_start = req.start_doc;
  if (req.has_end_doc && req.end_doc >= present_start) {
    const INT ranged = req.end_doc - present_start + 1;
    if (ranged < present_limit) present_limit = ranged;
  }
  INT fetch_count = 0;
  if (present_start <= hit_count) {
    fetch_count = hit_count > (present_start + present_limit - 1)
                  ? present_limit
                  : (hit_count - present_start + 1);
  }
  // Look up only the documents on this page, not every match.
  const INT first = present_start - 1;
  PRSET prset = pirset->GetRset(first, first + fetch_count);
  pirset->Fill(first, first + fetch_count, prset);
  prset->SetScoreRange(pirset->GetMaxScore(), pirset->GetMinScore());

  meta.matching_record_count = hit_count;
  meta.total_retrieved = fetch_count;
  meta.total_database_records = pdb->GetTotalRecords();
  meta.query_time_seconds = (DOUBLE)(end_time - start_time);

  RESULT rs_record;
  STRING full_name;
  STRING file;
  STRING record_key;
  STRING headline;

  for (INT i = present_start; i <= (present_start + fetch_count - 1); i++) {
    prset->GetEntry(i - first, &rs_record);
    pdb->Present(rs_record, req.element_set, req.record_syntax, &headline);
    rs_record.GetPathName(&full_name);
    rs_record.GetFileName(&file);
    const STRING warning = OutdatedText(full_name, file);
    OriginalFile(&full_name, &file);
    full_name.Cat(file);
    pdb->GetRecordKey(rs_record, &record_key);

    ApiHit hit;
    hit.score = prset->GetScaledScore(rs_record.GetScore(), req.score_scale);
    if (req.include_headline) hit.headline = headline;
    if (req.include_record_key) hit.record_key = record_key;
    if (req.include_url) BuildResultUrl(full_name, &hit.url);
    if (req.byte_range) {
      hit.has_byte_range = true;
      hit.record_start = (LONG)rs_record.GetRecordStart();
      hit.record_end = (LONG)rs_record.GetRecordEnd();
    }
    hit.filename = file;
    hit.warning = warning;
    hits.push_back(hit);
  }

  delete prset;
  delete pirset;
  delete pdb;
  return 200;
}
