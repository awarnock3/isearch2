/*@@@
File:		jsonl.cxx
Description:	Class JSONL - JSON Lines, a record on each line
@@@*/

#include "isearch.hxx"
#include "jsonl.hxx"

JSONL::JSONL(PIDBOBJ DbParent) : JSON(DbParent) {
}


void
JSONL::ParseRecords(const RECORD& FileRecord) {
  STRING FileName;
  FileRecord.GetFullFileName(&FileName);
  if (IsUtf16(FileName)) return;
  FILEREADER File(FileName);
  if (!File.IsOpen()) return;
  while (File.Peek() != EOF) {
    // From the first to the last byte that is not a blank.
    GPTYPE Start = 0, End = 0;
    INT c;
    while ((c = File.Get()) != EOF && c != '\n') {
      if (c == ' ' || c == '\t' || c == '\r') continue;
      if (End == 0) Start = File.GetPosition() - 1;
      End = File.GetPosition();
    }
    if (End > 0) AddRecord(FileRecord, Start, End);
  }
}
