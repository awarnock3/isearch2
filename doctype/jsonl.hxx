/*@@@
File:		jsonl.hxx
Description:	Class JSONL - JSON Lines, a record on each line
@@@*/

#ifndef JSONL_HXX
#define JSONL_HXX

#include "json.hxx"

// JSON Lines, also called NDJSON: each line is a record in JSON. A line that
// is not correct does not disturb the others.
class JSONL : public JSON {
public:
  /// A document type for files with JSON on each line.
  JSONL(PIDBOBJ DbParent);
  /// Makes a record of each line that is not empty.
  void ParseRecords(const RECORD& FileRecord);
};

typedef JSONL* PJSONL;

#endif
