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
File:		record.hxx
Version:	1.00
Description:	Class RECORD - Database Record
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/
// ISEARCH2-CLEANUP: processed 2026-08-05
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef RECORD_HXX
#define RECORD_HXX

#include "defs.hxx"  // BUGFIX #1: was commented out; GPTYPE/PFILE below need it.
#include "string.hxx" // BUGFIX #1: was commented out; STRING/PSTRING below need it.
#include "dft.hxx"    // BUGFIX #1: was commented out; DFT/PDFT below need it.

// One indexed document's metadata: its key, source path/filename, byte
// range within the merged database, document type, and the DFT (Data
// Field Table) of fields found while parsing it.
class RECORD {
public:
	/// A record for no document yet.
	RECORD();
	/// A record for a whole file.
	RECORD(STRING& NewPathName, STRING& NewFileName);
	/// Copies another record. The document type gets capital letters.
	RECORD& operator=(const RECORD& OtherRecord);
	/// Sets the key of the document.
	void SetKey(const STRING& NewKey);
	/// The key of the document. If it is empty, the document gets one
	/// when it is indexed.
	void GetKey(PSTRING StringBuffer) const;
	/// Sets the folder that the file is in, as a full path.
	void SetPathName(const STRING& NewPathName);
	/// The folder that the file is in.
	void GetPathName(PSTRING StringBuffer) const;
	/// Sets the name of the file. A path in front of it is taken off.
	void SetFileName(const STRING& NewFileName);
	/// The name of the file, without its folder.
	void GetFileName(PSTRING StringBuffer) const;
	/// The name of the file with its folder.
	void GetFullFileName(PSTRING StringBuffer) const;
	/// Sets where the document begins in its file, in bytes from 0.
	void SetRecordStart(const GPTYPE NewRecordStart);
	/// Where the document begins in its file, in bytes from 0.
	GPTYPE GetRecordStart() const;
	/// Sets where the document ends in its file: the place of its last
	/// byte. 0 means the whole file.
	void SetRecordEnd(const GPTYPE NewRecordEnd);
	/// The place of the last byte of the document in its file, or 0 for
	/// the whole file.
	GPTYPE GetRecordEnd() const;
	/// Sets the document type, in capital letters.
	void SetDocumentType(const STRING& NewDocumentType);
	/// The document type.
	void GetDocumentType(PSTRING StringBuffer) const;
	/// Sets the fields of the document and where they are.
	void SetDft(const DFT& NewDft);
	/// A copy of the fields of the document and where they are.
	void GetDft(PDFT DftBuffer) const;
	/// The fields of the document without a copy.
	const DFT& DftRef() const { return Dft; }
	/// Takes over NewDft's entries, and leaves the old ones in it.
	void SwapDft(DFT* NewDft) { Dft.Swap(NewDft); }
	/// Writes the record to a file as text, one value on each line, for
	/// Read().
	void Write(PFILE fp) const;
	/// Reads a record that Write() has written.
	void Read(PFILE fp);
	/// Frees the record.
	~RECORD();
private:
	STRING Key;
	STRING PathName, FileName;
	GPTYPE RecordStart;
	GPTYPE RecordEnd;
	STRING DocumentType;
	DFT Dft;
};

typedef RECORD* PRECORD;

#endif
