// $Id: dfdt.hxx,v 1.4 1998/05/12 16:49:01 cnidr Exp $
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery and
Retrieval, 1995. 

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
File:		dfdt.hxx
Version:	1.00
$Revision: 1.4 $
Description:	Class DFDT - Data Field Definitions Table
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

#ifndef DFDT_HXX
#define DFDT_HXX

#include <stdlib.h> //for exit()
#include <string.h>

#include "defs.hxx"
#include "string.hxx"
#include "common.hxx"
#include "attr.hxx"
#include "attrlist.hxx"
#include "vlist.hxx"
#include "fc.hxx"
#include "fct.hxx"
#include "df.hxx"
#include "dfd.hxx"
// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// Data Field Definitions Table: an ordered, resizable array of DFD
// entries, one per indexed field, tracking each field's assigned file
// number and attributes.
class DFDT {
public:
  /// The most fields that a database can have.
  static const INT MaxFields = 999;
  /// An empty table.
  DFDT();
  // BUGFIX #1: DFDT owned a heap-allocated Table array but declared no
  // copy constructor, so the compiler-generated one did a shallow
  // pointer copy -- confirmed to double-free Table under ASan.
  // Deep-copies Table (sized to the source's MaxEntries), TotalEntries,
  // MaxEntries, and Changed, mirroring operator='s own logic. See
  // docs/BUG_CATALOG.md.
  /// A copy with entries of its own.
  DFDT(const DFDT& OtherDfdt);
  /// Replaces the table by a copy of another one.
  DFDT& operator=(const DFDT& OtherDfdt);
  /// Sets up an empty table. A table that is already there is not freed.
  void  Initialize();
  bool  LoadTable(const STRING& FileName);
  /// Writes the table to a file. An empty table has no file. Ends the
  /// program if the file cannot be written.
  void  SaveTable(const STRING& FileName);
  /// Adds a field, with a file number of its own. If there is one of that
  /// name, only its attributes change. If there are MaxFields already, a new
  /// one is not added.
  void  AddEntry(const DFD& DfdRecord);
  /// The same without looking whether there is one of that name.
  void  FastAddEntry(const DFD& DfdRecord);
  /// Copies field number Index, from 1. If there is none, nothing is
  /// copied.
  void  GetEntry(const INT Index, PDFD DfdRecord) const;
  /// Leaves *DfdRecord untouched if FieldName isn't found -- same
  /// convention as GetEntry() above (see BUGFIX #3 in source: this used
  /// to try to signal "not found" by nulling the DfdRecord parameter
  /// itself, which is a by-value pointer and has no effect the caller
  /// can observe).
  void  GetDfdRecord(const STRING& FieldName, PDFD DfdRecord) const;
  /// The lowest file number that no field has, from 1 to 999. 0 if all are
  /// taken.
  INT   GetNewFileNumber() const;
  /// Makes room for 500 more fields.
  void  Expand();
  /// Gives back the room that is not used.
  void  CleanUp();
  /// Makes room for exactly this many fields. If there are more, the last
  /// ones are lost.
  void  Resize(const INT Entries);
  /// The number of fields.
  INT   GetTotalEntries() const;
  /// Whether the table has changed since it was read.
  INT   GetChanged() const;
  /// Frees the entries.
  ~DFDT();

private:
  PDFD Table;
  INT  TotalEntries;
  INT  MaxEntries;
  INT  Changed;
};

typedef DFDT* PDFDT;

#endif
