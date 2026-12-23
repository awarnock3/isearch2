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
File:		mdtrec.hxx
Version:	1.00
Description:	Class MDTREC - Multiple Document Table Record
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef MDTREC_HXX
#define MDTREC_HXX

#include "defs.hxx"
#include "string.hxx"
#include "common.hxx"
#include "vlist.hxx"
#include "attr.hxx"
#include "attrlist.hxx"
#include "dfd.hxx"
#include "dfdt.hxx"
#include "fc.hxx"
#include "fct.hxx"
//#include "result.hxx"
#include "strlist.hxx"
#include "df.hxx"
#include "dft.hxx"
#include "record.hxx"

// A Multiple Document Table record: one indexed document's key,
// doctype, path/file name, and its [GlobalFileStart,GlobalFileEnd) /
// [LocalRecordStart,LocalRecordEnd) byte-offset spans within the
// corpus. All string fields are fixed-size CHR buffers (not STRING),
// matching this record's on-disk, fixed-length layout (see
// MDT::GetEntry/AddEntry, src/mdt.cxx, which fread()/fwrite() it as a
// raw block) -- Set* accessors always null-terminate within bounds
// (via STRING::GetCString); Get* accessors never assume the buffer
// already is, since a corrupt or truncated on-disk record can leave
// one that isn't (see BUGFIX #1/#2 in source).
class MDTREC {
public:
  /// A record for no document yet.
  MDTREC();
  /// Deep-copies every field; safe under self-assignment. Bounded even
  /// if OtherMdtRec's buffers aren't null-terminated.
  MDTREC& operator=(const MDTREC& OtherMdtRec);
  /// Sets the key. One that is too long is cut off.
  void SetKey(const STRING& NewKey);
  /// The key of the document.
  void GetKey(STRING* StringBuffer) const;
  /// Sets the document type. One that is too long is cut off.
  void SetDocumentType(const STRING& NewDocumentType);
  /// The document type.
  void GetDocumentType(STRING* StringBuffer) const;
  /// Sets the folder that the file is in. One that is too long is cut off.
  void SetPathName(const STRING& NewPathName);
  /// The folder that the file is in.
  void GetPathName(STRING* StringBuffer) const;
  /// Sets the name of the file. One that is too long is cut off.
  void SetFileName(const STRING& NewFileName);
  /// The name of the file, without its folder.
  void GetFileName(STRING* StringBuffer) const;
  /// PathName immediately followed by FileName, concatenated.
  void GetFullFileName(STRING* StringBuffer) const;
  /// Sets the global position of the first byte of the file.
  void SetGlobalFileStart(const GPTYPE NewGlobalFileStart);
  /// The global position of the first byte of the file.
  GPTYPE GetGlobalFileStart() const;
  /// Sets the global position of the last byte of the file.
  void SetGlobalFileEnd(const GPTYPE NewGlobalFileEnd);
  /// The global position of the last byte of the file.
  GPTYPE GetGlobalFileEnd() const;
  /// Sets where the document begins in its file, in bytes from 0.
  void SetLocalRecordStart(const GPTYPE NewLocalRecordStart);
  /// Where the document begins in its file, in bytes from 0.
  GPTYPE GetLocalRecordStart() const;
  /// Sets where the document ends in its file: the place of its last byte.
  void SetLocalRecordEnd(const GPTYPE NewLocalRecordEnd);
  /// The place of the last byte of the document in its file.
  GPTYPE GetLocalRecordEnd() const;
  /// Marks the document as deleted, or takes the mark off.
  void SetDeleted(const GDT_BOOLEAN Flag);
  /// Whether the document is marked as deleted.
  GDT_BOOLEAN GetDeleted() const;
  /// Byte-swaps the four GPTYPE offset fields in place, for cross-endian
  /// file I/O.
  void FlipBytes();
  /// Does nothing.
  ~MDTREC();

private:
  CHR Key[DocumentKeySize];
  CHR DocumentType[DocumentTypeSize];
  CHR PathName[DocPathNameSize];
  CHR FileName[DocFileNameSize];
  GPTYPE GlobalFileStart;
  GPTYPE GlobalFileEnd;
  GPTYPE LocalRecordStart;
  GPTYPE LocalRecordEnd;
  CHR Deleted;
};

typedef MDTREC* PMDTREC;

#endif
