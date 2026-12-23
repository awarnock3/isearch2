/* $Id: multiterm.cxx,v 1.14 1999/03/26 00:27:22 cnidr Exp $ */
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
File:		multiterm.cxx
Version:	1.01
$Revision: 1.14 $
Description:	Class INDEX
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// Implements INDEX::MultiTermSearch(): a binary search over one or
// more sorted, chunked .inx sistring index files (one chunk per
// SetLoadLimit-style split) for an exact/prefix text term, optionally
// restricted to a field via a cached/disk-validated field-position
// lookup. See docs/BUG_CATALOG.md#srcmultitermcxx for the bugs found
// and fixed here.

#include <algorithm>
#include <memory>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>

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
#include "mergeunit.hxx"
#include "filemap.hxx"
#ifdef DICTIONARY
#include "dictionary.hxx"
#endif


PIRSET INDEX::MultiTermSearch(const STRING& QueryTerm, 
	const STRING& FieldName, INT4 Relation) 
{				// binary search
  
  
  STRING FieldType, CheckName;
  INT w,kk;
  FILE *fx=nullptr;
  CHR buf[256];
  STRING TmpIndexFileName;
  GPTYPE gp;
  GPSIGNED ip, oip, maxip, low, high;
  INT x, z, TermLength, OrigTermLength;
  GPSIGNED first, last;
  GPSIGNED match, nomatch;
  CHR OrigTerm[StringCompLength+1], *Term;
  INT done;
  PIRSET pirset = new IRSET(Parent);
  
  // Make the name of the file holding the number of chunks
  Parent->ComposeDbFn(&CheckName, ".num");

  // Open the file and find out how many pieces we have to search
  // Note - this should always succeed because TermSearch calls this
  // routine when it find that the *.num file exists
  // BUGFIX #2 (docs/BUG_CATALOG.md#srcmultitermcxx): fx's result went
  // unchecked before being passed to fgets() -- a null FILE* there is
  // undefined behavior (typically a crash), not the graceful "return
  // NULL" the very next lines already handle for a readable-but-empty
  // file. TermSearch (this function's only caller) already verifies
  // the same file opens successfully moments earlier, so this is a
  // narrow TOCTOU-style gap (the file being removed, or ffopen's
  // cache evicting differently, between that check and this reopen)
  // rather than a demonstrated live failure -- defensive fix, matching
  // this function's own null-check convention two lines below and the
  // one a few dozen lines further down for TmpIndexFileName's ffopen.
  fx=Parent->ffopen(CheckName,"r");
  if (!fx || !fgets(buf,256,fx)) {
    if (fx) fclose(fx);
    delete pirset;
    return nullptr;
  }
  fclose(fx);
  IndexNum=atoi(buf);

  // Check to see if we are searching a text field.  If not, bail out
  // to the numeric searching code (which does `not need the *.inx* files)
  Parent->FieldTypes.GetValue(FieldName,&FieldType);

  if (FieldType.GetLength() == 0)
    FieldType = "TEXT";

  if (FieldType!="TEXT"){
    DOUBLE fKey;
    CHR TmpBuf[256];
    QueryTerm.GetCString(TmpBuf,256);
    fKey=atof(TmpBuf);
    return(NumericSearch(fKey,FieldName,Relation));
  }

  // The field's table and what is held of it. It is the same one for every
  // chunk, so it is opened and read once.
  struct CLOSEFILE { void operator()(FILE* f) const { fclose(f); } };
  std::unique_ptr<FILE, CLOSEFILE> FieldFp;
  std::unique_ptr<GPTYPE[]> FieldCache;
  GPSIGNED Total=0;
  INT CacheSize=0;
  GPSIGNED CacheBase=0;

  // Finding the term in a chunk takes about 50 steps. Each has to look up a
  // document and its file name, which costs as much as 4 plain lookups. With
  // many chunks it is quicker to read the table of documents first.
  if (IndexNum > 1)
    Parent->GetMainMdt()->ExpectLookups((SIZE_T)IndexNum * 50 * 4);

  // Search over each index chunk
  for(kk=1; kk<=IndexNum; kk++){

    //    cout << "Searching in chunk " << kk << endl;

    // Replace the *.inx file name with the name of the chunk
    TmpIndexFileName=IndexFileName;
    if (IndexNum > 1) {
      snprintf(buf, sizeof(buf), ".%d", kk);  // BUGFIX #3: sprintf -> snprintf
      TmpIndexFileName.Cat(buf);
    }

    // Open the index file
    PFILE fpi = Parent->ffopen(TmpIndexFileName, "rb");
    if (!fpi) {
      perror(TmpIndexFileName);
      EXIT_ERROR;
    }

    // Set up the searching variables
    done = 0;
    Fseek64(fpi, 0L, SEEK_END);
    maxip = (Ftell64(fpi) / sizeof(GPTYPE)) - 1;
    high = maxip;
    ip = high / 2;
    low = 0;
    GDT_BOOLEAN hit;
    z = 0;
    
    QueryTerm.GetCString(OrigTerm, sizeof(OrigTerm));
    //    OrigTermLength = QueryTerm.GetLength();
    // Fixed overflow of string length.  Ultimately, this has to be
    // modified to handle strings of arbitrary length, rather than the
    // sistring length.
    OrigTermLength = strlen(OrigTerm);
    
    // Because of sorting unpleasantness, we must convert non alnums 
    // in phrases to spaces.  For phrase searches, we need to look past 
    // all stop words, and start with the first indexed word. 
    // Later we check backwards in the data.
    INT PhraseEnd = OrigTermLength;
    INT n, PhraseBeg = 0, FoundBeg=0;

    if (OrigTermLength > 0 && OrigTerm[OrigTermLength - 1] == '*')
      PhraseEnd--;

    for (n=0; n < PhraseEnd; n++) {
      if (!IsAlnum(OrigTerm[n])) {
	OrigTerm[n] = ' ';
	if (!FoundBeg && IsStopWord(OrigTerm+PhraseBeg, n - PhraseBeg)) 
	  PhraseBeg = n + 1;
	else
	  FoundBeg = 1;
      }
    }
    
    if (PhraseBeg >= OrigTermLength) {
      // only stop words. return an empty IRSET.
      fclose(fpi);
      // BUGFIX #4 (docs/BUG_CATALOG.md#srcmultitermcxx): this
      // re-declared "PIRSET pirset" here, shadowing the outer
      // `pirset` allocated at function entry -- which, since nothing
      // else in the loop touches it before this branch can be
      // reached (PhraseBeg/OrigTermLength are recomputed fresh from
      // the same QueryTerm every iteration, so this branch either
      // fires on the first chunk, before any results are added, or
      // never fires at all), was still a freshly-allocated empty
      // IRSET -- the exact same "empty IRSET" result this code was
      // trying to construct a second time. The shadowed outer
      // allocation was then leaked. Confirmed with a standalone
      // repro under LeakSanitizer (32KB leaked per call, matching
      // IRSET's own internal allocations); not independently
      // reproduced through this function itself, which needs a real
      // on-disk index fixture disproportionate to a leak already
      // unambiguous from C++ scoping rules (matching the judgment
      // call already made for geosearch.cxx's BUGFIX #2). Fixed by
      // returning the outer `pirset` directly instead of shadowing
      // it.
      return pirset;
    }

    Term = OrigTerm + PhraseBeg; 
    TermLength = OrigTermLength - PhraseBeg;
    
    // Now, do the binary search on the pointers
    do {
      hit = GDT_FALSE;
      oip = ip;
      Fseek64(fpi, (FOFF)(ip * sizeof(GPTYPE)), SEEK_SET);
      x = Parent->GpFread(&gp, 1, sizeof(GPTYPE), fpi);
      if (x) {
	z = Match(Term, TermLength, gp);
	if (z == 0) {
	  done = 1;
	  hit = GDT_TRUE;
	}
	else if (z < 0) {
	  high = ip-1;
	}
	else if (z > 0) {
	  low = ip + 1;
	}
	ip = (low + high) / 2;
	if (ip < 0) {
	  ip = 0;
	}
	if (ip > maxip) {
	  ip = maxip;
	}
      } else {
	ip = 0;
	done = 1;
      }
    } while ( (!done) && (high >= low) );
    
    
    if (!hit) {
      fclose(fpi);
      // no hits - return what the other chunks gave
      if (kk==IndexNum)
	return pirset;
    }
    
    // bracket hits
    if (hit) {
    
      // find first matching sistring
      low = 0;
      high = ip;
      first = high / 2;
      match = ip;
      nomatch = 0;
      do {
	Fseek64(fpi, (FOFF)(first * sizeof(GPTYPE)), SEEK_SET);
	x = Parent->GpFread(&gp, 1, sizeof(GPTYPE), fpi);
	if (x) 
	  z = Match(Term, TermLength, gp);
	if (z == 0) {
	  match = first;
	  high = first;
	} else {
	  nomatch = first;
	  low = first + 1;
	}
	first = (low + high) / 2;
	if (first < 0) {
	  first = 0;
	} else {
	  if (first > ip) {
	    first = ip;
	  }
	}
      } while ( (match - nomatch) > 5 );
      first = match;
      do {
	if (first > 0) {
	  first--;
	}
	Fseek64(fpi, (FOFF)(first * sizeof(GPTYPE)), SEEK_SET);
	x = Parent->GpFread(&gp, 1, sizeof(GPTYPE), fpi);
	if (x) 
	  z = Match(Term, TermLength, gp);
      } while ( (z == 0) && (first > 0) );

      if ( (z != 0) || (first > 0) ) {
	first++;
      }
    
    
      // find last matching sistring
      low = ip;
      high = maxip;
      last = (high + low) / 2;
      match = ip;
      nomatch = maxip;

      do {
	Fseek64(fpi, (FOFF)(last * sizeof(GPTYPE)), SEEK_SET);
	x = Parent->GpFread(&gp, 1, sizeof(GPTYPE), fpi);
	if (x) 
	  z = Match(Term, TermLength, gp);
	if (z == 0) {
	  match = last;
	  low = last + 1;
	} else {
	  nomatch = last;
	  high = last;
	}
	last = (low + high) / 2;
	if (last < ip) {
	  last = ip;
	} else {
	  if (last > maxip) {
	    last = maxip;
	  }
	}
      } while ( (nomatch - match) > 5 );

      last = match;

      do {
	if (last < maxip) {
	  last++;
	}

	Fseek64(fpi, (FOFF)(last * sizeof(GPTYPE)), SEEK_SET);
	x = Parent->GpFread(&gp, 1, sizeof(GPTYPE), fpi);
	if (x) 
	  z = Match(Term, TermLength, gp);
      } while ( (z == 0) && (last < maxip) );

      if ( (z != 0) || (last < maxip) ) {
	last--;
      }
    
      // Build result set
      IRESULT iresult;
      MDT*    ThisMdt;  
      MDTSPAN span;
      GPTYPE  GlobalRecEnd;
      PGPTYPE gplist = new GPTYPE[last-first+1];
      INT OK;
      PFCT Pfct;
      FC Fc;

      Fseek64(fpi, (FOFF)(first * sizeof(GPTYPE)), SEEK_SET);
      x = Parent->GpFread(gplist, 1, (last-first+1) * sizeof(GPTYPE), 
			  fpi) / sizeof(GPTYPE);
      fclose(fpi);
    
      // sort gplist
      SortGps(gplist, (SIZE_T)(last-first)+1);
      // Room for every hit at once, instead of doubling and copying as
      // the hits are added (index.cxx does the same).
      pirset->Reserve(pirset->GetTotalEntries() + ExpectedResults(x));

#ifdef VERBOSE
      printf("Got %i entries in pass %i\n", x, kk);
#endif

      INT Offset = TermLength - OrigTermLength;
      INT TermLenNoStar;
    
      if (QueryTerm.GetChr(OrigTermLength) == '*') {
	TermLenNoStar = OrigTermLength - 1; // ignore "*" at end
      } else {
	TermLenNoStar = OrigTermLength;
      }
    
      Pfct = new FCT();
      INT CheckField;
      INT Disk=0;
      GPTYPE *Cache=nullptr;
      FILE *fpf=nullptr;
    
      if (FieldName.Equals("") || FieldName.GetLength()==0) {
	CheckField=0;
	Total=0;
      } else {
	STRING Fn;
	CheckField=1;
	Parent->DfdtGetFileName(FieldName, &Fn);
	InCache=OutCache=Accesses=0;

	if (!FieldFp) {
	  FieldFp.reset(Parent->ffopen(Fn, "rb"));
	  if (FieldFp) {
	    Fseek64(FieldFp.get(), 0L, SEEK_END);
	    Total = Ftell64(FieldFp.get()) / ( sizeof(GPTYPE) * 2 );
	  }
	}
	fpf = FieldFp.get();
	if (fpf) {
	  Disk=(!FieldCache && (GPSIGNED)x < Total/FIELDCACHERATIO) ? 1 : 0;
	  if (!Disk && Total>0 && !FieldCache) {
	    CacheSize=(INT)((Total<=FIELDCACHEWHOLE) ? Total : FIELDCACHEWINDOW);
	    FieldCache.reset(new GPTYPE[(size_t)CacheSize*2]);
	    rewind(fpf);
	    Parent->GpFread(FieldCache.get(),sizeof(GPTYPE),
			    (SIZE_T)CacheSize*2,fpf);
	  }
	  Cache = FieldCache.get();
	} else {
	  // field file not found - return an empty irset
	  cerr << "Field " << FieldName << " not present in this index." 
	       << endl;
	  delete Pfct;
	  delete [] gplist;
	  return pirset;
	}
      }
      // Only now: this may read a table of all documents, for nothing if
      // the field does not exist.
      // The chunks still to come will have about as many documents as the
      // ones so far. Counting them in matters with many chunks: each may have
      // too few to read the table for, and all together more than enough.
      SIZE_T Expected = (SIZE_T)x;
      if (kk > 1)
	Expected += (SIZE_T)pirset->GetTotalEntries() * (SIZE_T)(IndexNum - kk)
	  / (SIZE_T)(kk - 1);
      Parent->GetMainMdt()->ExpectLookups(Expected);
    
      for (ip=0; ip<x; ip++) {
	OK = 0;
	
	// Here is new code with rcache from Jim
	if (TermLength != OrigTermLength) {
	  if ( (Match(OrigTerm, OrigTermLength, gplist[ip], Offset)) == 0)  
	    gplist[ip] += Offset;
	  else
	    continue;
	}
	  
	if (CheckField==1) {
	  if (Disk==1) {
	    if (DiskValidateInField(gplist[ip], fpf, Total)) {
	      OK=1;
	    }
	  } else if (ValidateInField(gplist[ip], fpf, Total, Disk, 
				     Cache, CacheSize, CacheBase)) { 
	    OK = 1;
	  }
	} else
	  OK = 1;
	  
	if (OK) {
	  // make sure that phrases do not go past the end of the local record.
	  ThisMdt = Parent->GetMainMdt();
          // GetSpan: the numbers GetMdtRecord gave, without its strings.
          w = Parent->GetMainMdt()->GetSpan(gplist[ip], &span);
	  GlobalRecEnd = span.GlobalFileStart + span.LocalRecordEnd;

	  if  ( !((GlobalRecEnd - gplist[ip]) >= (TermLenNoStar - 1)) )
	    continue;

	  // Skip deleted records
	  if (span.Deleted == GDT_TRUE)
	    continue;
#ifndef DO_HIGHLIGHTING
	  pirset->AddHit(w, *ThisMdt);
#else
	  iresult.SetMdtIndex(w);
	  iresult.SetHitCount(1);
	  iresult.SetScore(0);
	  iresult.SetMdt(*ThisMdt);
	  // The hit's place is only kept when highlighting is compiled in.
	  Fc.SetFieldStart(gplist[ip]);
	  //      Fc.SetFieldEnd(gplist[ip] + QueryLength - 1);
	  Fc.SetFieldEnd(gplist[ip] + TermLength - 1);
	  Pfct->Clear();
	  Pfct->AddEntry(Fc);
	  iresult.SetHitTable(*Pfct);
	  pirset->FastAddEntry(iresult, 1);
#endif
	}
      }
      delete Pfct;
      // BUGFIX #1 (docs/BUG_CATALOG.md#srcmultitermcxx): the field table
      // was allocated with array `new` but freed with scalar `delete` --
      // undefined behavior, confirmed under ASan as a real
      // alloc-dealloc-mismatch on any field-restricted search. FieldCache
      // frees it now, on every way out of this function.
      delete [] gplist;
      pirset->SortByIndex();
      pirset->MergeEntries(1);
    }
  }
  //  pirset->SortByIndex();
  //  pirset->MergeEntries(1);
  return pirset;
}
