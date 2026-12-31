// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*

File:        usmarc.hxx
Version:     1
Description: class USMARC - MARC records for library use
Author:      Erik Scott, Scott Technologies, Inc.
*/


#ifndef USMARC_HXX
#define USMARC_HXX

#ifndef DOCTYPE_HXX
#include <string>
#include "defs.hxx"
#include "doctype.hxx"
#endif

typedef struct mde {
  char field[4];
  char subfield[3]; // Zeros if it has no subfields
  char length[5];
  char offset[6];
} marc_dir_entry;

// The current record's raw bytes and parsed MARC directory, shared as
// globals (not USMARC instance members) between ParseFields() -- which
// allocates and populates them via readMarcStructure() -- and the
// ParseWords() call that follows for the same record, which is
// responsible for freeing them. See doctype/usmarc.cxx's BUGFIX #3 for
// why every allocation site frees any prior value first and every free
// site nulls the pointer afterward.
extern CHR *RecBuffer;
extern GPTYPE marcNumDirEntries;
extern GPTYPE marcRecordLength;
extern GPTYPE marcBaseAddr;

extern marc_dir_entry *marcDir;

// A DOCTYPE for USMARC/MARC21 library records: ParseRecords() splits a
// batch file into one record per length-prefixed MARC record;
// ParseFields() reads the directory (see readMarcStructure()) and
// indexes each field both by its raw MARC tag (e.g. "245") and, via
// ParseData[]'s field/subfield/tag-letter table, under a friendlier
// name (e.g. "title"); ParseWords() then restricts word-position
// extraction to those same field ranges.
class USMARC
  : public DOCTYPE
{
public:
  /// A document type for USMARC records.
  USMARC(PIDBOBJ DbParent);
  void   ParseRecords(const RECORD& FileRecord);   
  /// Takes the leader, the directory, the indicators and the codes of the
  /// subfields out of the text to be indexed.
  void   ReplaceWithSpace(PCHR data, INT length);
  /// Finds the letters with accents in a record that is in MARC-8.
  void   FindEscapes(const CHR* Text, const INT Length,
		     std::vector<TEXTESCAPE>* Escapes);
  /// A text to be shown, in UTF-8 if Record is in MARC-8.
  std::string Readable(const STRING& Record, const STRING& Text);
  /// Makes a field of each field of the record, by its number, and those
  /// with names in ParseData[].
  void   ParseFields(PRECORD NewRecord);
  GPTYPE ParseWords(CHR* DataBuffer, INT DataLength, INT DataOffset, 
		    GPTYPE* GpBuffer, INT GpLength);
  void   Present(const RESULT& ResultRecord, const STRING& ElementSet,
		 STRING* StringBuffer);
  void   Present(const RESULT& ResultRecord, const STRING& ElementSet,
		 const STRING& RecordSyntax, STRING* StringBuffer);
  /// Nothing to free.
  ~USMARC();
private:
  /// Adds a field to pdft.
  void addSearchEntry(PDFT pdft, STRING fieldName, int fieldStart, int fieldEnd);
  /// Reads the record into RecBuffer, which is null if that fails.
  void readFileContents(PRECORD NewRecord);
  /// The length that the leader gives.
  int readRecordLength(void);
  /// Where the text begins, as the leader says.
  int readBaseAddr(void);
  /// Reads the record and its directory. Entries that lie outside the
  /// record are left out.
  void readMarcStructure(PRECORD NewRecord);
  /// Whether to index a field. Always 1.
  int usefulMarcField(const char *fieldStr);
  /// Whether s1 matches the pattern s2, where "*" stands for any character.
  int compareReg(const char *s1, const char *s2);
  /// The code of the next subfield from pos on, or 0 at the end of the
  /// field. Its text begins at tagPos and has tagLength characters.
  char findNextTag(char *RecBuffer, int &pos, int &tagPos, int &tagLength);
};

typedef USMARC* PUSMARC;

#endif
