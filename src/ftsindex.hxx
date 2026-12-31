/*@@@
File:		ftsindex.hxx
Description:	Class FTSINDEX - the word index kept in SQLite FTS5 (<stem>.fts)
@@@*/

#ifndef FTSINDEX_HXX
#define FTSINDEX_HXX

#include <string>
#include <vector>
#include "index.hxx"

struct sqlite3;
struct sqlite3_stmt;

// The second search engine. It takes the place of the sorted word index
// (.inx) of INDEX and leaves everything else to it: the document table, the
// document types, presentation, and searches in fields with numbers, dates and
// places work as before.
//
// The text of a record is one row of the FTS5 table "words", with the
// record's first global position as its row number, which is also how the
// document table finds the record again. FTS5 keeps no copy of the text. The
// table "extent" has the places of the text fields in each record, counted in
// words, since that is how FTS5 gives the place of a match.
//
// Words are ranked with BM25.
class FTSINDEX : public INDEX {
public:
  /// Fold says what accented letters are compared as.
  /// StemLanguages has the languages in which words are found in their other
  /// forms, such as "de,fr", or nothing. Both have to be what the index was made
  /// with.
  FTSINDEX(const PIDBOBJ DbParent, const STRING& NewFileName,
	   const LETTERFOLD Fold, const STRING& StemLanguages);
  /// Closes the file.
  ~FTSINDEX() override;

  /// Finds a word or a phrase, and gives each document its BM25 score. An
  /// unknown field is reported.
  PIRSET      TermSearch(const STRING& SearchTerm, const STRING& FieldName,
			 INT4 Relation) override;
  /// Turns each "near" of the query into one term that FTS5 can search for.
  /// False, with a message, if a side of it is not a word or a phrase.
  GDT_BOOLEAN PrepareQuery(OPSTACK* Stack, STRING* Error) const override;
  /// Multiplies the BM25 scores by the weight of the term.
  void        ScoreTerm(PIRSET Set, const INT TermWeight) const override;
  /// Marks a word whose other forms will do too, if the index was made for
  /// that.
  void        MarkForms(STRING* Term, const ATTRLIST& Attributes) const override;
  /// Keeps the text of the record, for AddText(). FTS5 gets it as it is in
  /// the file.
  void        KeepText(const RECORD& Record, const CHR* Text,
		       const INT Length) override;
  /// Adds a record to the index, with spaces in place of what the document
  /// type does not want to be indexed. Returns 0, as nothing has to stay in
  /// the list in memory.
  INT         AddText(const RECORD& Record, const GPTYPE Start,
		      const CHR* Text, const INT Length, const GPTYPE* Words,
		      const INT WordCount, const GPTYPE Offset) override;
  /// True: the records are found by their global positions.
  GDT_BOOLEAN KeepsPositions() const override { return GDT_TRUE; }
  /// Removes the records that begin at these positions.
  void        RemoveRecords(const std::vector<GPTYPE>& Starts) override;
  /// Prints each word with the number of records and how often it occurs.
  /// DebugSkip is how many words to leave out at the start.
  void        DumpIndex(INT DebugSkip) override;

private:
  /// Writes to the file what was added since the last time. FTS5 has no
  /// parts.
  void        FlushIndexFiles(CHR *MemoryData, INT MemoryDataLength,
			      GPTYPE *MemoryIndex, INT MemoryIndexLength,
			      GPTYPE GlobalStart) override;
  /// Lets FTS5 merge its own index, and closes the file.
  void        MergeIndexFiles(INT MemMB) override;
  /// Does nothing: there are no parts.
  void        CollapseIndexFiles(INT) override { }
  /// Writes each word and how often it occurs, for WriteCentroid().
  void        WriteWords(FILE* fp) override;

  /// Opens the file to add or remove records, and makes the tables if it is
  /// new.
  void        OpenWrite();
  /// Opens the file to search it. False, with a message, if that fails.
  GDT_BOOLEAN OpenRead();
  /// Saves what was added, and closes the file.
  void        Close();
  /// Runs SQL that has no result, and ends the program if it fails.
  void        Exec(const char* Sql);
  /// Prepares SQL that has a result or values, and ends the program if it
  /// fails. The caller frees it.
  sqlite3_stmt* Prepare(const char* Sql);
  /// The same for a search, which fails if the SQL does. Null then.
  sqlite3_stmt* PrepareRead(const char* Sql);
  /// Goes to the next row. False if there is none, or if the file is damaged; the
  /// search then fails.
  bool        ReadRow(sqlite3_stmt* Stmt);
  /// Says what is wrong with the file. The search then fails.
  void        ReadFailed() const;
  /// Writes where the fields of a record are, counted in words. Shift is
  /// from MakeUtf8(), and Removed from PutEscapes().
  void        AddExtents(const RECORD& Record, const GPTYPE Start,
			 const std::vector<int>& Shift,
			 const std::vector<int>& Removed);
  /// The number of a field in the file, or 0 if it has none. With Create,
  /// the field gets one.
  INT8        FieldNumber(const STRING& FieldName, const GDT_BOOLEAN Create);
  /// The SQL function that gives the BM25 score of a row, and checks
  /// whether the words are in the field that was asked for.
  static void RowFunction(const struct Fts5ExtensionApi* Api,
			  struct Fts5Context* Fts, struct sqlite3_context* Out,
			  int Count, struct sqlite3_value** Values);

  // What RowFunction() reports about the current row of a search.
  struct ROW {
    INT8   Rows;		// in the table
    double AverageLength;	// in words
    int    Length;
    std::vector<int> PhraseLength;
    struct MATCH { int Phrase, Word; };
    std::vector<MATCH> Matches;
  };

  sqlite3*      Db;
  GDT_BOOLEAN   Writing;
  const LETTERFOLD Letters;	// what they are compared as
  const std::string Stemming;	// languages
  const char*   TokenizerArguments[4];
  sqlite3_stmt *StmtText, *StmtExtent;
  std::string   Raw;		// the text of the record that is being added
  std::vector<TEXTESCAPE> Escapes;	// in Raw
  ROW           Row;
};

#endif
