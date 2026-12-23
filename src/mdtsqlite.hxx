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
#include <string>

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
};

#endif
