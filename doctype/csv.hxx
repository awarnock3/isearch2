/*@@@
File:		csv.hxx
Description:	Class CSV - tables with commas, semicolons or tabs
@@@*/

#ifndef CSV_HXX
#define CSV_HXX

#include "fielddoc.hxx"

// Tables in text files, as spreadsheets and databases write them. Each row is a
// record, and the first row has the names of the fields. The columns are
// separated by commas, semicolons, tabs or "|", whichever is most frequent in
// the first row. A value in double quotes can have line ends in it.
//
// Options: delimiter=comma, semicolon, tab, pipe or any character;
// header=no if the first row is a record too. The fields are then COLUMN1,
// COLUMN2 and so on. skip=3 leaves out the first three lines, and
// columns=TITLE,AUTHOR,YEAR gives the names if the file does not; then the first
// row is a record, unless there is header=yes too. Without these options, lines
// before the table are left out if they have none of its delimiters, and a first
// row with the address of a web page in it is a record.
class CSV : public FIELDDOC {
public:
  /// A document type for tables.
  CSV(PIDBOBJ DbParent);
  /// Makes a record of each row.
  void ParseRecords(const RECORD& FileRecord);

protected:
  void FindValues(const STRING& FileName, const std::string& Text,
		  std::vector<VALUE>* Values, std::string* Error);
  /// The whole row, with commas.
  std::string Untitled(const std::vector<VALUE>& Values) const;

private:
  /// Finds out how a file is made, unless it is the same as the last one.
  void ReadLayout(const STRING& FileName);
  /// Goes to the end of a row, but not past its line end. Tells whether a quote
  /// was still open at the end of the file.
  GDT_BOOLEAN SkipRow(FILEREADER* File, const bool LongValues) const;
  /// Finds the values in a row.
  void SplitRow(const std::string& Text, std::vector<VALUE>* Values) const;
  /// Goes past line ends.
  static void SkipLineEnds(FILEREADER* File);

  STRING LayoutFile;		// the file that the rest is about
  CHR    Delimiter;
  GPTYPE FirstRow;		// where the first record is
  size_t Preamble;		// lines before the table
  bool   Unnamed;		// the first row is a record, not names
  std::vector<std::string> Names;	// of the columns
};

typedef CSV* PCSV;

#endif
