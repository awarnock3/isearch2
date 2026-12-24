#ifndef NUMERICFLDMGR_HXX
#define NUMERICFLDMGR_HXX
/*
#include "numericlist.hxx"
#include "irset.hxx"
*/

// ISEARCH2-CLEANUP: processed 2026-08-08
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// Loads and looks up per-attribute NUMERICLIST field tables for a
// database, from "<dbName>.fdf". See src/nfldmgr.cxx for the format
// and for a note on this class's current callers (there are none).
class NUMERICFLDMGR{
private:
	PNUMERICLIST fields;
	INT NumFields;
	INT MaxEntries;
public:
	/// A manager without fields. Nothing uses this class any more.
	NUMERICFLDMGR();
	/// Frees the fields.
	~NUMERICFLDMGR();
	/// Reads the list of number fields from the .fdf file of a
	/// database, which Isearch does not write any more. Returns how
	/// many there are.
	INT LoadFields(PCHR dbName);
	/// Adds the documents that a field has found to s.
	void GetResult(INT use, PIRSET s,PIDBOBJ p);
	/// The number of the field with this use attribute, from 0, or -1.
	INT LocateFieldByAttribute(INT Attribute);  // return index for field
				// list for this attribute - a search will
	/// Does nothing but check that there is a field with this
	/// attribute.
	INT Find(INT Attribute, INT4 Relation, FLOAT Key);

};
typedef NUMERICFLDMGR* PNUMERICFLDMGR;
	
#endif
