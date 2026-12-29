// ISEARCH2-CLEANUP: processed 2026-08-16
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef API_FETCH_HXX
#define API_FETCH_HXX

#include "api_config.hxx"
#include "api_request.hxx"
#include "string.hxx"

struct ApiFetchRequest {
  STRING database;
  STRING record_key;
  STRING element_set;
  STRING record_syntax;
  STRING request_id;

  /// An empty request.
  ApiFetchRequest();
};

struct ApiFetchResult {
  STRING record_key;
  STRING database;
  STRING filename;
  STRING content;
  STRING warning;		// that the text is outdated, or ""

  /// An empty result.
  ApiFetchResult();
};

/// Reads a request for a record, from the URL or a JSON body. False if it
/// is not valid, and then error_detail says why.
bool ParseFetchRequest(CGIAPP* cgi, const CHR* method, const CHR* body,
                       ApiFetchRequest& out, STRING& error_detail);

/// Gets the record. Returns the HTTP status, and error_detail says what is
/// wrong if it is not 200.
int ExecuteFetch(const ApiFetchRequest& req, const ApiConfig& cfg,
                 ApiFetchResult& result, STRING& error_detail);

#endif
