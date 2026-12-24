// Convert a database's document table between the flat (.mdt/.mdk/.mdg)
// and SQLite (.mdb) implementations. The inverted index is not touched:
// it refers to documents by global offset, and the record order is kept.
#ifndef MDTCONVERT_HXX
#define MDTCONVERT_HXX

#include "defs.hxx"
#include "string.hxx"

enum MdtKind { MdtKindNone, MdtKindFlat, MdtKindSqlite };

/// What document table does the database with this file stem have?
MdtKind MdtDetectKind(const STRING& DbFileStem);

/// Convert to Target. The new table is built beside the old one and checked
/// record by record; only then are the old files renamed to
/// `"<name>.pre`-convert" and the new ones moved into place. Nothing is
/// deleted. Returns true on success (or if already of that kind); on failure
/// the database is left unchanged and *Message says why. On success *Message
/// is a one-line summary.
bool MdtConvert(const STRING& DbFileStem, MdtKind Target, STRING* Message);

#endif
