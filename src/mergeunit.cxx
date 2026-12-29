/* $Id: mergeunit.cxx,v 1.12 1998/05/12 16:49:12 cnidr Exp $ */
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

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*@@@
File:		mergeunit.cxx
Version:	1.00
$Revision: 1.12 $
Description:	Class MERGEUNIT
Author:		Jim Fullton, Jim.Fullton@cnidr.org
@@@*/


#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <algorithm>

#include "defs.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "strlist.hxx"
#include "common.hxx"
#include "soundex.hxx"
#include "nfield.hxx"
#include "nlist.hxx"
#include "intfield.hxx"
#include "intlist.hxx"
#include "attr.hxx"
#include "attrlist.hxx"
#include "dfd.hxx"
#include "dfdt.hxx"
#include "fc.hxx"
#include "fct.hxx"
#include "df.hxx"
#include "dft.hxx"
#include "record.hxx"
#include "mdtrec.hxx"
#include "mdt.hxx"
#include "result.hxx"
#include "idbobj.hxx"
#include "iresult.hxx"
#include "opobj.hxx"
#include "operand.hxx"
#include "rset.hxx"
#include "irset.hxx"
#include "opstack.hxx"
#include "squery.hxx"
#include "dtreg.hxx"
#include "rcache.hxx"
#include "index.hxx"
#include "fprec.hxx"
#include "fpt.hxx"
#include "registry.hxx"
#include "idb.hxx"
#include "filemap.hxx"
#include "mergeunit.hxx"

// BUGFIX #4 (docs/BUG_CATALOG.md#srcmergeunithxx): every unit used to keep
// its index part open, so a merge of more parts than a process may have
// open files crashed. A part is now open only while a block of it is read.

MERGEUNIT::MERGEUNIT()
  : Parent(nullptr), Map(nullptr), Limit(1), Position(0), Offset(0)
{
}


void
MERGEUNIT::SetLoadLimit(const SIZE_T NewLimit)
{
  Limit = NewLimit > 0 ? NewLimit : 1;
}


GDT_BOOLEAN
MERGEUNIT::Initialize(const STRING& NewFileName, const PIDBOBJ DbParent,
		      FILEMAP *NewMap)
{
  FileName = NewFileName;
  Parent = DbParent;
  Map = NewMap;
  Offset = 0;
  return Load();
}


// Reads word positions into Gps, at most Limit of them.
GDT_BOOLEAN
MERGEUNIT::LoadGps()
{
  Position = 0;
  Gps.resize(Limit);
  FILE *fp = fopen(FileName, "rb");
  if (!fp || Fseek64(fp, Offset, SEEK_SET) != 0) {
    perror(FileName);
    if (fp)
      fclose(fp);
    Gps.clear();
    return GDT_FALSE;
  }
  const SIZE_T Bytes = Parent->GpFread(Gps.data(), 1, Limit*sizeof(GPTYPE), fp);
  const GDT_BOOLEAN Good = ferror(fp) ? GDT_FALSE : GDT_TRUE;
  fclose(fp);
  Gps.resize(Bytes / sizeof(GPTYPE));
  Offset += (FOFF)(Gps.size() * sizeof(GPTYPE));
  return Good;
}


// Reads the next word positions and the text at each of them. The text is
// read in the order of the source files, not in that of the index.
GDT_BOOLEAN
MERGEUNIT::Load()
{
  if (!LoadGps())
    return GDT_FALSE;
  const SIZE_T Count = Gps.size();
  const CHARTABLE& Chars = CharTable();
  SIZE_T x;
  Order.resize(Count);
  Keys.resize(Count);
  for (x=0; x<Count; x++)
    Order[x] = x;
  std::sort(Order.begin(), Order.end(),
	    [this](const SIZE_T a, const SIZE_T b) { return Gps[a] < Gps[b]; });
  for (const SIZE_T n : Order) {
    CHR *Key = Keys[n].Text;
    INT Length = Map->GetText(Gps[n], Key, StringCompLength);
    if (Length < 0)
      return GDT_FALSE;
    if (AccentsAreFolded && !IsAscii(Key, Length)) {
      // More bytes may be needed for as much text.
      const std::string Folded =
	FoldedKey([&](CHR* Text, const INT Bytes) {
	  return Map->GetText(Gps[n], Text, Bytes); });
      Length = (INT)Folded.size();
      memcpy(Key, Folded.data(), Length);
    } else if (MarksAreBlank) {
      BlankMarks(Key, Length);
    }
    INT k;
    for (k=0; k<Length; k++)
      Key[k] = (CHR)Chars.Clean[(UCHR)Key[k]];
    Key[k] = '\0';
  }
  return GDT_TRUE;
}


GDT_BOOLEAN
MERGEUNIT::Next()
{
  if (++Position < Gps.size())
    return GDT_TRUE;
  return Load();
}


// The last unit left needs no more comparing, so no more text either.
GDT_BOOLEAN
MERGEUNIT::CopyRest(FILE *Out)
{
  while (!Empty()) {
    const SIZE_T Bytes = (Gps.size() - Position) * sizeof(GPTYPE);
    if (Parent->GpFwrite(&Gps[Position], 1, Bytes, Out) != Bytes)
      return GDT_FALSE;
    if (!LoadGps())
      return GDT_FALSE;
  }
  return GDT_TRUE;
}
