// ISEARCH2-CLEANUP: processed 2026-08-16
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef API_RESPONSE_HXX
#define API_RESPONSE_HXX

#include <string>
#include <vector>

#include "gdt.h"
#include "string.hxx"

struct ApiSearchMeta {
  STRING request_id;
  STRING database;
  STRING search_type;
  INT matching_record_count;
  INT total_retrieved;
  STRING interpreted_query;
  INT total_database_records;
  DOUBLE query_time_seconds;
  INT start;
  INT max_hits;
  std::vector<std::string> warnings;	// about the query, for the user

  /// No results yet.
  ApiSearchMeta();
};

struct ApiHit {
  DOUBLE score;
  STRING filename;
  STRING headline;
  STRING record_key;
  STRING url;
  STRING warning;		// that the text is outdated, or ""
  bool has_byte_range;
  LONG record_start;
  LONG record_end;

  /// An empty result.
  ApiHit();
};

struct ApiLinks {
  STRING next;
  STRING prev;

  /// No links.
  ApiLinks();
};

/// Writes the HTTP status and the header. With problem_json, it says that
/// an error follows.
void WriteHttpHeader(INT status, bool problem_json);
/// Writes the answer to a search up to its list of results.
void BeginSearchResponse(const ApiSearchMeta& meta);
/// Writes one result. All but the first get a comma before them.
void WriteSearchHit(INT index, const ApiHit& hit, bool first);
/// Ends the list of results and writes the links to the next and the
/// previous page.
void EndSearchResponse(const ApiLinks& links);
/// Writes an error as JSON, in the form of RFC 7807.
void WriteProblem(INT status, const CHR* type, const CHR* title,
                  const CHR* detail);
/// Writes a string as JSON, with its quotes.
void WriteJsonEscaped(const STRING& value);

#endif
