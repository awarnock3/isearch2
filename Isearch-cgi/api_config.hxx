// ISEARCH2-CLEANUP: processed 2026-08-10
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef API_CONFIG_HXX
#define API_CONFIG_HXX

#include "gdt.h"
#include "string.hxx"
#include "strlist.hxx"

extern const CHR *API_VERSION;
extern const INT API_DEFAULT_MAX_HITS;
extern const INT API_HARD_MAX_HITS;

struct ApiConfig {
  STRING db_path;
  INT max_hits_ceiling;
  STRLIST allow_list;

  ApiConfig();

  // Whether the API may use this database: true for any if there is no
  // allow list. Case is ignored. A name with a ".." in its path never may:
  // it would lead outside ISEARCH_DB_PATH.
  bool Allows(const STRING& database) const;
};

ApiConfig LoadApiConfig();

#endif
