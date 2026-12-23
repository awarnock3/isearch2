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
	~MdtSqlite() override;
private:
	void Exec(const char* Sql);
	void Prepare(sqlite3_stmt** Stmt, const char* Sql);
	void OpenRead();
	void OpenWrite();
	void Close();
	void PrepareAll();
	void CountEntries();
	void BeginIfNeeded();
	long long PathId(const CHR* Path);
	void Bind(const MDTREC& Rec, sqlite3_stmt* Stmt, int First);

	sqlite3* Db;
	mutable sqlite3_stmt *StmtAdd, *StmtGet, *StmtByKey, *StmtByGp, *StmtSet,
	                     *StmtPathFind, *StmtPathAdd;
	SIZE_T TotalEntries;
	GDT_BOOLEAN Changed;
	GDT_BOOLEAN ReadOnly;  // until the first change
	bool CreatedHere;      // the file did not exist when we opened it
	std::string FilePath;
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
		SIZE_T Id() const { return IdAndDeleted >> 1; }
		bool Deleted() const { return (IdAndDeleted & 1) != 0; }
	};
	const Row* FindRow(const GPTYPE Gp);
	void LoadAllRows();
	// Reading one row of the whole table takes about 1/25 of the time of a
	// single lookup.
	SIZE_T BulkAfter() const { return TotalEntries / 25 + 100; }
	static Row GetRow(sqlite3_stmt* Stmt);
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
