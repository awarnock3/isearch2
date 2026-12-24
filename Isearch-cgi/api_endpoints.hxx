// ISEARCH2-CLEANUP: processed 2026-08-16
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef API_ENDPOINTS_HXX
#define API_ENDPOINTS_HXX

#include "api_config.hxx"

/// Answers /health: that the API works, and its version.
void HandleHealth();
/// Answers /capabilities: the kinds of search, the operators, the formats
/// and the defaults.
void HandleCapabilities(const ApiConfig& cfg);
/// Answers /databases: the databases in ISEARCH_DB_PATH that the settings
/// allow, with the operators of each.
void HandleDatabases(const ApiConfig& cfg);
/// Answers /fetch: shows one record.
void HandleFetch(const ApiConfig& cfg, const CHR* method, const CHR* body);

#endif
