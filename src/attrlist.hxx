// $Id: attrlist.hxx,v 1.5 1998/05/12 16:48:55 cnidr Exp $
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
File:		attrlist.hxx
Version:	1.00
$Revision: 1.5 $
Description:	Class ATTRLIST - Attribute List
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

#ifndef ATTRLIST_HXX
#define ATTRLIST_HXX

#include "defs.hxx"
#include "attr.hxx"
// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// An ordered, resizable array of ATTR (attribute) entries -- e.g. a
// Z39.50-style Bib-1 attribute set attached to a search term or field.
class ATTRLIST {
public:
  /// An empty list.
  ATTRLIST();
  // BUGFIX #1: ATTRLIST owned a heap-allocated Table array but declared
  // no copy constructor, so the compiler-generated one did a shallow
  // pointer copy -- confirmed to double-free Table under ASan.
  // Deep-copies Table (sized to the source's MaxEntries), TotalEntries,
  // and MaxEntries, mirroring operator='s own (already-correct) logic.
  // See docs/BUG_CATALOG.md.
  /// A copy with entries of its own.
  ATTRLIST(const ATTRLIST& OtherAttrlist);
  /// Sets up an empty table. A table that is already there is not freed.
  void        Init();
  /// Replaces the list by a copy of another one.
  ATTRLIST&   operator=(const ATTRLIST& OtherAttrlist);
  /// Adds an attribute at the end.
  void        AddEntry(const ATTR& AttrRecord);
  /// Copies attribute number Index, from 1. If there is none, nothing is
  /// copied.
  void        GetEntry(const INT Index, PATTR AttrRecord) const;
  /// Replaces attribute number Index, from 1. If there is none, nothing
  /// happens.
  void        SetEntry(const INT Index, const ATTR& AttrRecord);
  /// Removes attribute number Index, from 1. If there is none, nothing
  /// happens.
  void        DeleteEntry(const INT Index);
  /// Makes room for 10 more attributes.
  void        Expand();
  /// Gives back the room that is not used.
  void        CleanUp();
  /// Makes room for exactly this many attributes. If there are more, the
  /// last ones are lost.
  void        Resize(const INT Entries);
  /// The number of attributes.
  INT         GetTotalEntries() const;
  /// The number, from 1, of the first attribute of this type in this set,
  /// or 0.
  INT         Lookup(const STRING& SetId, const INT AttrType) const;
  /// The number, from 1, of the first attribute with this value, or 0. An
  /// attribute from Isearch's own set matches any SetId.
  INT         Lookup(const STRING& SetId, const INT AttrType, 
		     const INT AttrValue) const;
  /// Sets the value of an attribute, and adds it if it is not in the list.
  void        SetValue(const STRING& SetId, const INT AttrType, 
		       const STRING& AttrValue);
  /// The same for a number.
  void        SetValue(const STRING& SetId, const INT AttrType, 
		       const INT AttrValue);
  /// Removes the first attribute with this value.
  void        ClearAttr(const STRING& SetId, const INT AttrType, 
			const INT AttrValue);
  /// The value of an attribute. False if it is not in the list.
  GDT_BOOLEAN GetValue(const STRING& SetId, const INT AttrType, 
		       PSTRING StringBuffer) const;
  /// The same as a number.
  GDT_BOOLEAN GetValue(const STRING& SetId, const INT AttrType, INT 
		       *IntBuffer) const;
  /// Sets the name of the field, in capital letters.
  void        AttrSetFieldName(const STRING& FieldName);
  /// Sets the type of the field, such as DATE, in capital letters.
  void        AttrSetFieldType(const STRING& FieldType);
  /// The name of the field. False if there is none.
  GDT_BOOLEAN AttrGetFieldName(PSTRING StringBuffer) const;
  /// The type of the field. False if there is none.
  GDT_BOOLEAN AttrGetFieldType(PSTRING StringBuffer) const;
  /// Says whether any word that begins like this one is to be found, as
  /// with a * at its end.
  void        AttrSetRightTruncation(const GDT_BOOLEAN RightTruncation);
  /// Whether any word that begins like this one is to be found.
  GDT_BOOLEAN AttrGetRightTruncation() const;
  // For a word or phrase in quotes: no other forms of it (Iindex -stem).
  void        AttrSetExact();
  GDT_BOOLEAN AttrGetExact() const;
  
  /// Sets how the values in the field are to relate to the one in the
  /// query, such as ZRelLT. For numbers and dates.
  void        AttrSetRelation(const INT Relation);
  /// How the values in the field are to relate to the one in the query.
  /// False if nothing was set.
  GDT_BOOLEAN AttrGetRelation(INT *IntBuffer) const;
  /// Sets what the term is, such as ZStructDateRange.
  void        AttrSetStructure(const INT Structure);
  /// What the term is, such as ZStructDateRange. False if nothing was set.
  GDT_BOOLEAN AttrGetStructure(INT *IntBuffer) const;

  /// Sets the weight of the term.
  void        AttrSetTermWeight(const STRING& TermWeight);
  /// The weight of the term. False if nothing was set.
  GDT_BOOLEAN AttrGetTermWeight(PSTRING StringBuffer) const;
  /// The field name without a copy; an empty string if there is none.
  const STRING& FieldNameRef() const;
  /// True if both lists hold the same attributes in the same order.
  GDT_BOOLEAN Same(const ATTRLIST& Other) const;
  /// Frees the entries.
  ~ATTRLIST();

private:
  PATTR Table;
  INT   TotalEntries;
  INT   MaxEntries;
};

typedef ATTRLIST* PATTRLIST;

#endif
