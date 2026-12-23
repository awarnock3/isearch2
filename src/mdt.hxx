/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery and
Retrieval, 1994. 

Permission to use, copy, modify, distribute, and sell this software and
its documentation, in whole or in part, for any purpose is hereby granted
without fee, provided that

1. The above copyright notice and this permission notice appear in all
copies of the software and related documentation. Notices of copyright
and/or attribution which appear at the beginning of any file included in
this distribution must remain intact. 

2. Users of this software agree to make their best efforts (a) to return
to MCNC any improvements or extensions that they make, so that these may
be included in future releases; and (b) to inform MCNC/CNIDR of noteworthy
uses of this software. 

3. The names of MCNC and Clearinghouse for Networked Information Discovery
and Retrieval may not be used in any advertising or publicity relating to
the software without the specific, prior written permission of MCNC/CNIDR. 

THE SOFTWARE IS PROVIDED "AS-IS" AND WITHOUT WARRANTY OF ANY KIND,
EXPRESS, IMPLIED OR OTHERWISE, INCLUDING WITHOUT LIMITATION, ANY WARRANTY
OF MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE. 

IN NO EVENT SHALL MCNC/CNIDR BE LIABLE FOR ANY SPECIAL, INCIDENTAL,
INDIRECT OR CONSEQUENTIAL DAMAGES OF ANY KIND, OR ANY DAMAGES WHATSOEVER
RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER OR NOT ADVISED OF THE
POSSIBILITY OF DAMAGE, AND ON ANY THEORY OF LIABILITY, ARISING OUT OF OR
IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE. 
************************************************************************/

/*@@@
File:		mdt.hxx
Version:	1.01
Description:	Class MDT - Multiple Document Table
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

#ifndef MDT_HXX
#define MDT_HXX

#include "defs.hxx"
#include "string.hxx"
#include "mdtrec.hxx"
// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

class GPREC {
public:
	GPTYPE GpStart;
	GPTYPE GpEnd;
	GPTYPE Index;
};

class KEYREC {
public:
	CHR Key[DocumentKeySize];
	GPTYPE Index;
};

// Where a document sits in the global address space: the MDTREC numbers a
// search needs for every hit, without the key, doctype and path strings.
struct MDTSPAN {
	SIZE_T Index;             // 0 when no document holds the pointer
	GPTYPE GlobalFileStart;
	GPTYPE LocalRecordStart;
	GPTYPE LocalRecordEnd;
	GDT_BOOLEAN Deleted;
	// Two documents with the same number, unless 0, are in the same file,
	// and so is every document between them. 0 when that is not known.
	// (GlobalFileStart does not tell: Iutil -c can make it the same for
	// two files.)
	SIZE_T File;
};

// The Multiple Document Table: one entry per indexed document. MDT is the
// interface the rest of the engine uses; implementations are MdtFlat (the
// original fixed-width .mdt record file plus .mdk/.mdg sort indexes) and
// MdtSqlite (one SQLite file, <stem>.mdb). MDT::Open() picks the one that
// matches what is on disk for a database.
class MDT {
public:
	virtual ~MDT() {}
	MDT() {}
	MDT(const MDT&) = delete;
	MDT& operator=(const MDT&) = delete;

	// Open the document table for the database whose files start with
	// DbFileStem. An existing <stem>.mdb is opened as SQLite, otherwise an
	// existing <stem>.mdt as the flat table, so existing databases keep
	// the table they have. A database with neither gets the SQLite table,
	// unless the environment variable ISEARCH_MDT is "flat".
	static MDT* Open(const STRING& DbFileStem, const GDT_BOOLEAN WrongEndian);

	// Whether the database has a document table, of either kind.
	static GDT_BOOLEAN Exists(const STRING& DbFileStem);

	// Delete the database's document table, whichever kind it is. The
	// table must not be open.
	static void DeleteFiles(const STRING& DbFileStem);

	virtual void AddEntry(const MDTREC& MdtRecord) = 0;
	virtual void IndexSortByIndex() = 0;
	virtual SIZE_T RemoveDeleted() = 0;
	virtual void GetEntry(const SIZE_T Index, MDTREC* MdtrecPtr) const = 0;
	virtual void SetEntry(const SIZE_T Index, const MDTREC& MdtRecord) = 0;
	virtual void Resize(const SIZE_T Entries) = 0;
	virtual void SortKeyIndex() = 0;
	virtual SIZE_T LookupByKey(const STRING& Key) = 0;
	virtual void SortGpIndex() = 0;
	virtual SIZE_T LookupByGp(const GPTYPE Gp) = 0;
	virtual SIZE_T GetTotalEntries() const = 0;
	virtual INT GetChanged() const = 0;
	virtual void FlipIndexBytes() = 0;
	virtual void FlushMDTIndexes() = 0;

	// Implemented once, on top of the calls above.
	SIZE_T GetMdtRecord(const STRING& Key, MDTREC* MdtrecPtr);
	SIZE_T GetMdtRecord(const GPTYPE gp, MDTREC* MdtrecPtr);
	// GetMdtRecord(gp) without the strings; all zero when no document
	// holds gp. Searches call it once per hit.
	virtual SIZE_T GetSpan(const GPTYPE Gp, MDTSPAN* Span);
	// A search is about to look up Count pointers; a table that reads
	// records on demand may load them all at once instead.
	virtual void ExpectLookups(const SIZE_T) {}
	GPTYPE GetNextGlobal() const;
	void GetUniqueKey(STRING* StringPtr);
	void Dump() const;
};

// The original document table: a fixed-width record file with in-memory
// key and global-pointer indexes.
class MdtFlat : public MDT {
public:
	MdtFlat(const STRING& DbFileStem, const GDT_BOOLEAN WrongEndian);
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
	~MdtFlat() override;
private:
	STRING FileStem;
	FILE* MdtFp;
	KEYREC* KeyIndex;
	GPREC* GpIndex;
	SIZE_T TotalEntries;
	GDT_BOOLEAN KeyIndexSorted;
	GDT_BOOLEAN GpIndexSorted;
	GDT_BOOLEAN Changed;
	SIZE_T MaxEntries;
	GDT_BOOLEAN MdtWrongEndian;
	GDT_BOOLEAN ReadOnly;
};

typedef MDT* PMDT;

#endif
