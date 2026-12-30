/*@@@
File:		mdtsqlite.hxx
Description:	Class MdtSqlite - the MDT stored in one SQLite file (<stem>.mdb)
@@@*/

#ifndef MDTSQLITE_HXX
#define MDTSQLITE_HXX

#include "defs.hxx"
#include "string.hxx"
#include "mdtrec.hxx"
#include "mdt.hxx"
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

// Document table kept in SQLite. Record numbers are 1..N and stay dense, as
// in MdtFlat. Directory paths are stored once, in a separate table, and
// lookups by key and by global pointer go through B-tree indexes, so opening
// a database does not read the table into memory. A table is opened read-only
// until something is changed, so a search needs no write permission.
class MdtSqlite : public MDT {
public:
	/// Opens the .mdb file of a database for reading. If there is none,
	/// it makes one.
	explicit MdtSqlite(const STRING& DbFileStem);
	void AddEntry(const MDTREC& MdtRecord) override;
	void IndexSortByIndex() override;
	SIZE_T RemoveDeleted() override;
	void GetEntry(const SIZE_T Index, MDTREC* MdtrecPtr) const override;
	void SetEntry(const SIZE_T Index, const MDTREC& MdtRecord) override;
	void Resize(const SIZE_T Entries) override;
	void SortKeyIndex() override;
	SIZE_T LookupByKey(const STRING& Key) override;
	void SortGpIndex() override;
	SIZE_T LookupByGp(const GPTYPE Gp) override;
	SIZE_T GetSpan(const GPTYPE Gp, MDTSPAN* Span) override;
	void ExpectLookups(const SIZE_T Count) override;
	SIZE_T GetTotalEntries() const override;
	INT GetChanged() const override;
	void FlipIndexBytes() override;
	void FlushMDTIndexes() override;
	GDT_BOOLEAN GetFiles(INDEXEDFILES* Files) override;
	void GetFilesOfType(const STRING& DocType,
			    std::set<std::string>* Names) override;
	void SetFiles(const INDEXEDFILES& Files) override;
	void ForgetFiles(const std::set<std::string>& Names) override;
	/// Saves what has changed and closes the file. A file made here in
	/// which there is nothing is removed again.
	~MdtSqlite() override;
private:
	/// Runs SQL that has no result, and ends the program if it fails.
	void Exec(const char* Sql);
	/// Prepares SQL, and ends the program if it fails.
	void Prepare(sqlite3_stmt** Stmt, const char* Sql);
	/// Opens the file for reading only.
	void OpenRead();
	/// Opens the file for reading and writing, and makes its tables if
	/// necessary. Ends the program if it cannot.
	void OpenWrite();
	/// Whether the file has a table with this name.
	bool HaveTable(const char* Name);
	/// Calls Action(Stmt, Name) for each row of a query. Its first columns
	/// are the number of a path, the path and a file name. Name is that
	/// of the original file, with its path.
	template <class ACTION>
	void ForEachFile(const char* Sql, ACTION Action);
	/// Closes the file and frees what PrepareAll() has made.
	void Close();
	/// Prepares all SQL that is used again and again.
	void PrepareAll();
	/// Counts the documents in the file.
	void CountEntries();
	/// Starts a transaction before the first change, and opens the file
	/// for writing if it is not.
	void BeginIfNeeded();
	/// The number of a folder in the table of paths. If it is not
	/// there, it is added.
	long long PathId(const CHR* Path);
	/// Puts the values of a record into prepared SQL, from parameter
	/// number First.
	void Bind(const MDTREC& Rec, sqlite3_stmt* Stmt, int First);

	sqlite3* Db;
	mutable sqlite3_stmt *StmtAdd, *StmtGet, *StmtByKey, *StmtByGp, *StmtSet,
	                     *StmtPathFind, *StmtPathAdd;
	SIZE_T TotalEntries;
	GDT_BOOLEAN Changed;
	GDT_BOOLEAN ReadOnly;  // until the first change
	bool CreatedHere;      // the file did not exist when we opened it
	std::string FilePath;
	STRING DbStem;
	bool InTransaction;
	long long LastPathId;
	STRING LastPath;

	// Read cache. A search looks up the document of every hit, and one
	// SQLite query per hit (each taking and dropping the file locks) cost
	// more than the rest of the search. Rows are cached as they are read;
	// after BulkAfter() single lookups, or when a search expects that many,
	// the whole table is read once and searched in memory. Any change to
	// the table drops the cache.
	struct Row {
		GPTYPE GStart, GEnd, Gfs;
		SIZE_T IdAndDeleted;                 // the id times 2, plus 1 if deleted
		SIZE_T File;                         // see MDTSPAN; only in AllRows
		/// The number of the document, from 1.
		SIZE_T Id() const { return IdAndDeleted >> 1; }
		/// Whether the document is marked as deleted.
		bool Deleted() const { return (IdAndDeleted & 1) != 0; }
	};
	/// The document whose text a global position is in, from memory or
	/// from the file.
	const Row* FindRow(const GPTYPE Gp);
	/// Reads the places of all documents into memory, for many lookups.
	void LoadAllRows();
	/// After how many lookups it is quicker to read the whole table.
	/// Reading one row of it takes about 1/25 of the time of a single
	/// lookup.
	SIZE_T BulkAfter() const { return TotalEntries / 25 + 100; }
	/// Reads the row that the SQL has come to.
	static Row GetRow(sqlite3_stmt* Stmt);
	/// Forgets what was read into memory, as the table has changed.
	void DropCache();
	std::map<GPTYPE, Row> SeenRows;            // by gstart
	std::vector<Row> AllRows;                  // by (gstart, id)
	bool AllLoaded;
	SIZE_T LastRow;                            // in AllRows: where FindRow() was
	SIZE_T Lookups;
	SIZE_T LastFile;                           // the last file number given
	sqlite3_stmt* StmtRowByGp;
	sqlite3_stmt* StmtAllRows;
	mutable std::unordered_map<SIZE_T, MDTREC> EntryCache;
};

#endif
