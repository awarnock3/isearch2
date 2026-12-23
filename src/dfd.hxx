// $Id: dfd.hxx,v 1.4 1998/05/12 16:49:00 cnidr Exp $
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery
and Retrieval, 1994.

Permission to use, copy, modify, distribute, and sell this software and
its documentation, in whole or in part, for any purpose is hereby
granted without fee, provided that

1. The above copyright notice and this permission notice appear in all
copies of the software and related documentation. Notices of copyright
and/or attribution which appear at the beginning of any file included in
this distribution must remain intact.

2. Users of this software agree to make their best efforts (a) to return
to MCNC any improvements or extensions that they make, so that these may
be included in future releases; and (b) to inform MCNC/CNIDR of
noteworthy uses of this software.

3. The names of MCNC and Clearinghouse for Networked Information
Discovery and Retrieval may not be used in any advertising or publicity
relating to the software without the specific, prior written permission
of MCNC/CNIDR.

THE SOFTWARE IS PROVIDED "AS-IS" AND WITHOUT WARRANTY OF ANY KIND,
EXPRESS, IMPLIED OR OTHERWISE, INCLUDING WITHOUT LIMITATION, ANY
WARRANTY OF MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.

IN NO EVENT SHALL MCNC/CNIDR BE LIABLE FOR ANY SPECIAL, INCIDENTAL,
INDIRECT OR CONSEQUENTIAL DAMAGES OF ANY KIND, OR ANY DAMAGES WHATSOEVER
RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER OR NOT ADVISED OF
THE POSSIBILITY OF DAMAGE, AND ON ANY THEORY OF LIABILITY, ARISING OUT
OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
************************************************************************/

/*@@@
File:		dfd.hxx
Version:	1.00
$Revision: 1.4 $
Description:	Class DFD - Data Field Definition
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef DFD_HXX
#define DFD_HXX

#include "defs.hxx"
#include "vlist.hxx"
#include "string.hxx"
#include "attr.hxx"
#include "attrlist.hxx"

// A Data Field Definition: a file number plus an ATTRLIST of
// Z39.50/GILS attributes -- field name and field type (see
// SetFieldName/SetFieldType below) are themselves stored as attributes
// in that list rather than as their own members (the commented-out
// `STRING FieldName;` below is superseded, pre-ATTRLIST-era storage,
// not a bug -- every accessor already goes through Attributes).
class DFD {
public:
  /// A field without a name.
  DFD();
  /// Deep-copies OtherDfd's FileNumber and Attributes; safe under
  /// self-assignment.
  DFD& operator=(const DFD& OtherDfd);
  /// Sets the name of the field, in capital letters.
  void SetFieldName(const STRING& NewFieldName);
  /// The name of the field.
  void GetFieldName(STRING *StringBuffer) const;
  /// Sets the type of the field, such as DATE, in capital letters.
  void SetFieldType(const STRING& NewFieldType);
  /// The type of the field. For a field of text it can be empty.
  void GetFieldType(STRING *StringBuffer) const;
  /// Sets the number that its file ends in, such as 3 for db.003.
  void SetFileNumber(const INT NewFileNumber);
  /// The number that its file ends in.
  INT  GetFileNumber() const;
  /// Sets all attributes of the field, with its name and type.
  void SetAttributes(const ATTRLIST& NewAttributes);
  /// A copy of all attributes of the field.
  void GetAttributes(ATTRLIST *AttributesBuffer) const;
  /// All attributes of the field without a copy.
  const ATTRLIST& AttributesRef() const { return Attributes; }
  /// Does nothing.
  ~DFD();

private:
  //	STRING FieldName;
  INT      FileNumber;
  ATTRLIST Attributes;
};

typedef DFD* PDFD;

#endif
