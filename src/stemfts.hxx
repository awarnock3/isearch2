/*@@@
File:		stemfts.hxx
Description:	The FTS5 tokenizer that adds stems, for Iindex -stem
@@@*/

#ifndef STEMFTS_HXX
#define STEMFTS_HXX

#include "../vendor/sqlite/sqlite3.h"

// With Iindex -stem, FTS5 gets its words from this tokenizer, which gets them
// from FTS5's own. A word is indexed as it is and, in the same place, with its
// stem in each language, unless that is the word itself: "lois" as "lois" and
// "=fr:loi", and "loi" only as "loi". No word begins with a "=".
//
// A query that begins with a "=" asks for all words with the same stem, which
// are those with "=fr:loi" and, as it is its own stem, "loi". Any other query
// asks for the word itself.
//
// In CREATE VIRTUAL TABLE, the languages, such as 'de,fr', come first, and then
// the arguments for FTS5's own tokenizer, unicode61.
#define STEM_TOKENIZER "isearch_stem"

// What stems begin with in the index, and queries for them.
static const char StemMark = '=';

/// Every connection to a database with stems needs this before it uses the table,
/// also only to search. Returns an SQLite error code. The Rust port in rust/ calls
/// it too.
extern "C" int AddStemTokenizer(fts5_api* Api);

#endif
