// ISEARCH2-CLEANUP: processed 2026-08-10
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef API_SEARCH_HXX
#define API_SEARCH_HXX

#include <vector>

#include "api_config.hxx"
#include "api_request.hxx"
#include "api_response.hxx"

/// Searches the database, and gets the results of the page asked for.
/// Returns the HTTP status, and error_detail says what is wrong if it is
/// not 200.
int ExecuteSearch(const ApiRequest& req, const ApiConfig& cfg,
                  ApiSearchMeta& meta, std::vector<ApiHit>& hits,
                  STRING& error_detail);

#endif
