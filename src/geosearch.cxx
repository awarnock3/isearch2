/* $Id: geosearch.cxx,v 1.3 1998/05/12 16:49:04 cnidr Exp $ */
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
File:		geosearch.cxx
Version:	$Revision: 1.3 $
Description:	Class INDEX - spatial search methods
Author:		Archie Warnock (warnock@clark.net), A/WWW Enterprises
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// This file implements INDEX's geographic bounding-box search.
// BoundingRectangle() finds records whose NORTHBC/SOUTHBC/EASTBC/WESTBC
// numeric fields overlap the query rectangle, handling the
// International-Date-Line-crossing case by splitting into two
// intervals and ORing them. Interval() is the shared building block:
// it finds records whose indexed [WESTBC,EASTBC]x[SOUTHBC,NORTHBC]
// range intersects a given interval, via four NumericSearch() calls
// (src/numsearch.cxx) ANDed together. Both funnel through
// NumericSearch(), which returns nullptr when the field in question
// isn't numerically typed in this database -- see BUGFIX #1 below.

#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <sys/stat.h>
#include <algorithm>
#include <array>
#include <vector>

#include "defs.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "strlist.hxx"
#include "common.hxx"
//#include "sw.hxx"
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

namespace {
struct INDEXED_BOX {
  GPTYPE Start, End;
  std::array<DOUBLE, 4> Coordinates{};
  unsigned Found = 0;
};

PIRSET SearchIndexedBoxes(PIDBOBJ Parent, MDT* Table, DOUBLE North, DOUBLE South,
                         DOUBLE West, DOUBLE East) {
  IDB* Database = dynamic_cast<IDB*>(Parent);
  if (!Database) return nullptr;
  STRING Doctype;
  Database->GetGlobalDocType(&Doctype);
  if (!Doctype.CaseEquals("FGDC")) return nullptr;
  const char* Names[] = {"NORTHBC", "SOUTHBC", "WESTBC", "EASTBC"};
  bool HasBounding = false;
  for (INT i = 1; i <= Parent->DfdtGetTotalEntries(); ++i) {
    DFD Definition;
    STRING Name;
    Parent->DfdtGetEntry(i, &Definition);
    Definition.GetFieldName(&Name);
    if (Name == "BOUNDING") HasBounding = true;
  }
  if (!HasBounding) return nullptr;
  for (const char* Name : Names) {
    STRING Type;
    Parent->FieldTypes.GetValue(STRING(Name), &Type);
    if (!Type.CaseEquals("num")) return new IRSET(Parent);
  }
  if (!Table) return new IRSET(Parent);
  STRING FileName;
  Parent->DfdtGetFileName(STRING("BOUNDING"), &FileName);
  FILE* Fp = fopen(FileName, "rb");
  if (!Fp) return new IRSET(Parent);
  std::vector<INDEXED_BOX> Boxes;
  GPTYPE Start, End;
  while (Parent->GpFread(&Start, sizeof(Start), 1, Fp) == 1 &&
         Parent->GpFread(&End, sizeof(End), 1, Fp) == 1)
    Boxes.push_back({Start, End});
  fclose(Fp);
  std::sort(Boxes.begin(), Boxes.end(),
            [](const INDEXED_BOX& A, const INDEXED_BOX& B) {
              return A.Start < B.Start;
            });
  for (size_t Field = 0; Field < 4; ++Field) {
    Parent->DfdtGetFileName(STRING(Names[Field]), &FileName);
    NUMERICLIST Values;
    Values.SetFileName(FileName);
    Values.LoadTable(0, -1, VAL_BLOCK);
    for (INT i = 0; i < Values.GetCount(); ++i) {
      const GPTYPE Position = Values.GetGlobalStart(i);
      auto Box = std::upper_bound(Boxes.begin(), Boxes.end(), Position,
        [](GPTYPE P, const INDEXED_BOX& B) { return P < B.Start; });
      if (Box == Boxes.begin()) continue;
      --Box;
      if (Position <= Box->End) {
        Box->Coordinates[Field] = Values.GetNumericValue(i);
        Box->Found |= 1u << Field;
      }
    }
  }
  PIRSET Result = new IRSET(Parent);
  for (const INDEXED_BOX& Box : Boxes) {
    if (Box.Found != 15 || Box.Coordinates[0] < South ||
        Box.Coordinates[1] > North) continue;
    const DOUBLE TargetWest = Box.Coordinates[2], TargetEast = Box.Coordinates[3];
    bool Overlap = false;
    const std::array<std::pair<DOUBLE, DOUBLE>, 2> Target = {{
      {TargetWest, TargetWest <= TargetEast ? TargetEast : 180},
      {-180, TargetEast}
    }};
    const std::array<std::pair<DOUBLE, DOUBLE>, 2> Query = {{
      {West, West <= East ? East : 180}, {-180, East}
    }};
    for (int a = 0; a < (TargetWest <= TargetEast ? 1 : 2); ++a)
      for (int b = 0; b < (West <= East ? 1 : 2); ++b)
        if (Target[a].first <= Query[b].second &&
            Query[b].first <= Target[a].second) Overlap = true;
    if (!Overlap) continue;
    const INT Index = Table->LookupByGp(Box.Start);
    if (Index <= 0) continue;
    IRESULT Hit;
    Hit.SetMdtIndex(Index);
    Hit.SetHitCount(1);
    Hit.SetScore(0);
    Hit.SetMdt(*Table);
    Result->FastAddEntry(Hit, 1);
  }
  Result->SortByIndex();
  Result->MergeEntries(1);
  return Result;
}
} // namespace

/**
 * @brief Finds records whose geographic bounding box overlaps the
 * query rectangle [WestBC,EastBC] x [SouthBC,NorthBC].
 * @param NorthBC Northern boundary (latitude).
 * @param SouthBC Southern boundary (latitude).
 * @param WestBC Western boundary (longitude).
 * @param EastBC Eastern boundary (longitude).
 * @return An IRSET of matching records (possibly empty, never
 * nullptr). Empty if NORTHBC/SOUTHBC/EASTBC/WESTBC aren't all numeric
 * fields in this database (BUGFIX #1).
 *
 * Handles a query rectangle that crosses the International Date Line
 * (WestBC > EastBC) by splitting the northern/southern boundary
 * intervals in two (one on each side of +/-180) and ORing the halves.
 */
PIRSET
INDEX::BoundingRectangle(DOUBLE NorthBC,
			 DOUBLE SouthBC,
			 DOUBLE WestBC,
			 DOUBLE EastBC)
{
  if (PIRSET Result = SearchIndexedBoxes(Parent, Parent->GetMainMdt(),
                                         NorthBC, SouthBC, WestBC, EastBC))
    return Result;
  
  // rationale:  if any of the 4 intervals constructed from
  // this set of points intersects a target interval in
  // the database, our BoundingRectangle overlaps the
  // target rectangle that contains the interval.
  
  // there are certain special cases we need to worry about.
  // One: a target that overlaps the International Date Line
  // I don't know how to deal with that except in the indexer, so
  // I won't worry with it right now.  It's fixable, though.
  // Two:  a query that overlaps the International Data line.
  // For that case, we break the query into two parts (8 intervals)
  // Search separately, and OR the results
  // We have to adjust the boundaries to make sure the "direction" is
  // correct.
  // don't be confused by terminology - the North *longitudinal* boundary
  // is the East/West longitudinal line defined by the coordinate points
  // that is furthest North.
  
  // we must add code to find all that are entirely enclosed by the query.
  
  
  GDT_BOOLEAN DateLineIntersection=GDT_FALSE;
  
  // remember the terminology note!
  
  PIRSET NorthLongitude;
  PIRSET SouthLongitude;
  PIRSET EastLatitude;
  PIRSET WestLatitude;
  STRING FieldName;
  
  
  // first, build a result set of all the totally enclosed
  // items in the database.
  // all < NorthQuery
  //  AND
  // all> SouthQuery
  //  AND
  // all < EastQuery
  //  AND
  // all > WestQuery
  
  PIRSET LessThanNorth;
  PIRSET MoreThanSouth;
  PIRSET LessThanEast;
  PIRSET MoreThanWest;
  
  FieldName="NORTHBC";
  LessThanNorth=NumericSearch(NorthBC,FieldName,1);
  // BUGFIX #1 (docs/BUG_CATALOG.md#srcgeosearchcxx): NumericSearch()
  // (src/numsearch.cxx) returns nullptr when FieldName isn't a numeric
  // field in this database (e.g. missing from the DFDT, or typed
  // "TEXT") -- every call below dereferenced the result immediately
  // with no check. A geo search needs all four boundary fields to be
  // numeric to mean anything, so a null here means "can't evaluate
  // this query," not "no hits within a valid search" -- bail out with
  // an empty result rather than crash.
  if (!LessThanNorth) {
    return new IRSET(Parent);
  }

  FieldName="EASTBC";
  LessThanEast=NumericSearch(EastBC,FieldName,1);
  if (!LessThanEast) {
    delete LessThanNorth;
    return new IRSET(Parent);
  }

  LessThanNorth->And(*LessThanEast);
  delete LessThanEast;

  FieldName="SOUTHBC";
  MoreThanSouth=NumericSearch(SouthBC,FieldName,4);
  if (!MoreThanSouth) {
    delete LessThanNorth;
    return new IRSET(Parent);
  }

  FieldName="WESTBC";
  MoreThanWest=NumericSearch(WestBC,FieldName,4);
  if (!MoreThanWest) {
    delete LessThanNorth;
    delete MoreThanSouth;
    return new IRSET(Parent);
  }

  MoreThanSouth->And(*MoreThanWest);
  delete MoreThanWest;

  LessThanNorth->And(*MoreThanSouth);
  delete MoreThanSouth;
  
  
  // Northernmost longitudinal boundary:
  
  if (WestBC > EastBC)	// we cross the DateLine
    DateLineIntersection=GDT_TRUE;
  else
    DateLineIntersection=GDT_FALSE;
  
  PIRSET WestDateLineNL;
  PIRSET EastDateLineNL;
  if (DateLineIntersection == GDT_TRUE) {
    WestDateLineNL
      =Interval(WestBC, 180.0, NorthBC, NorthBC);
    EastDateLineNL
      =Interval(-180.0, EastBC, NorthBC, NorthBC);
    WestDateLineNL->Or(*EastDateLineNL);
    NorthLongitude=WestDateLineNL;
    //    delete WestDateLineNL;
    delete EastDateLineNL;
    
  } else
    NorthLongitude=Interval(WestBC, EastBC, NorthBC, NorthBC);
  
  // we now have a north longitude result set.  
  // Southernmost longitudinal boundary:
  
  if (WestBC > EastBC)	// we cross the DateLine
    DateLineIntersection=GDT_TRUE;
  else
    DateLineIntersection=GDT_FALSE;
  
  PIRSET WestDateLineSL;
  PIRSET EastDateLineSL;
  if (DateLineIntersection == GDT_TRUE) {
    WestDateLineSL
      =Interval(WestBC, 180.0, SouthBC, SouthBC);
    EastDateLineSL
      =Interval(-180.0, EastBC, SouthBC, SouthBC);
    WestDateLineSL->Or(*EastDateLineSL);
    SouthLongitude=WestDateLineSL;
    //    delete WestDateLineSL;
    delete EastDateLineSL;
    
  } else
    SouthLongitude=Interval(WestBC, EastBC, SouthBC, SouthBC);
  
  // our north and south longitudinal boundary intersections
  // have been computed.
  //
  // now compute intersections for eastern and western latitudinal 
  // latitudinal boundaries.  I don't deal with the Poles.  Queries
  // can't overlap the Polar regions.  I can fix that...
  
  EastLatitude=Interval(EastBC, EastBC, SouthBC, NorthBC);
  WestLatitude=Interval(WestBC, WestBC, SouthBC, NorthBC);
  
  // OR these buzzards together for a set of hits...
  
  EastLatitude->Or(*WestLatitude);
  delete WestLatitude;
  EastLatitude->Or(*NorthLongitude);
  delete NorthLongitude;
  EastLatitude->Or(*SouthLongitude);
  delete SouthLongitude;
#ifdef DEBUG
  printf("%i Hits from Rect\n", EastLatitude->GetTotalEntries());
#endif
  EastLatitude->Or(*LessThanNorth);
  delete LessThanNorth;
  
  return(EastLatitude);	// our combined set of hits...
}


/**
 * @brief Finds records whose indexed [WESTBC,EASTBC] x [SOUTHBC,NORTHBC]
 * range intersects the given interval.
 * @param WestLongitude Western boundary; assumed <= EastLongitude (no
 * Date Line handling here -- see BoundingRectangle() for that).
 * @param EastLongitude Eastern boundary.
 * @param SouthLatitude Southern boundary; assumed <= NorthLatitude.
 * @param NorthLatitude Northern boundary.
 * @return An IRSET of matching records (possibly empty, never
 * nullptr). Empty if NORTHBC/SOUTHBC/EASTBC/WESTBC aren't all numeric
 * fields in this database (BUGFIX #1).
 */
PIRSET
INDEX::Interval(DOUBLE WestLongitude, DOUBLE EastLongitude,
		DOUBLE SouthLatitude, DOUBLE NorthLatitude)
{
  // goal - find intervals in the database that intersect this interval.
  
  
//  CHR TempBuffer[256];
  PIRSET ResultA;
  PIRSET ResultB;
  PIRSET ResultC;
  PIRSET ResultD;
  STRING Query,FieldName;
  
  // Put a cacheing structure here to avoid search duplication
  FieldName="WESTBC";
  ResultA=NumericSearch(EastLongitude,FieldName,2); //LTE
  // BUGFIX #1 (docs/BUG_CATALOG.md#srcgeosearchcxx): NumericSearch()
  // returns nullptr when FieldName isn't a numeric field in this
  // database -- every ResultA/B/C/D use below dereferenced the result
  // immediately with no check. See BoundingRectangle()'s own BUGFIX #1
  // comment for the full explanation.
  if (!ResultA) {
    return new IRSET(Parent);
  }

#ifdef DEBUG
  printf("Got %i entries <= %i in ", ResultA->GetTotalEntries(),
	 EastLongitude);
  FieldName.Print();
  print("\n");
#endif
  
  if (ResultA->GetTotalEntries() == 0) {
    // no hits rules out entire search
#ifdef DEBUG
    printf("No hits in last search, so bailing out\n");
#endif
    return(ResultA);
  }  
  
  FieldName="EASTBC";
  ResultB=NumericSearch(WestLongitude,FieldName,4); //GTE
  if (!ResultB) {
    delete ResultA;
    return new IRSET(Parent);
  }

#ifdef DEBUG
  printf("Got %i entries >= %i in ", ResultB->GetTotalEntries(),
	 WestLongitude);
  FieldName.Print();
  printf("\n");
#endif
  
  if (ResultB->GetTotalEntries() == 0) {
    // no hits rules out entire search
    delete ResultA;
#ifdef DEBUG
    printf("No hits in last search, so bailing out\n");
#endif
    return(ResultB);
  }
  
  // two valid result sets.  AND them
  
  ResultA->And(*ResultB);
  delete ResultB;
  if (ResultA->GetTotalEntries() == 0) {
    // no hits rules out entire search
#ifdef DEBUG
    printf("No hits in last search, so bailing out\n");
#endif
    return(ResultA);
  }
#ifdef DEBUG
  print("Now have %i entries in range.\n", ResultA->GetTotalEntries());
#endif
  
  // ResultA Now contains a valid interval set
  
  FieldName="NORTHBC";
  ResultC=NumericSearch(SouthLatitude,FieldName,4); //GTE
  if (!ResultC) {
    delete ResultA;
    return new IRSET(Parent);
  }

#ifdef DEBUG
  printf("Got %i entries >= %i in ", ResultC->GetTotalEntries(),
	SouthLatitude);
  FieldName.Print();
  printf("\n");
#endif
  
  if (ResultC->GetTotalEntries() == 0) {
    // no hits rules out entire search
    delete ResultA;
#ifdef DEBUG
    printf("No hits in last search, so bailing out\n");
#endif
    return(ResultC);
  }
  
  FieldName="SOUTHBC";
  
  ResultD=NumericSearch(NorthLatitude,FieldName,2); //LTE
  if (!ResultD) {
    delete ResultA;
    delete ResultC;
    return new IRSET(Parent);
  }

#ifdef DEBUG
  printf("Got %i entries <= %i in ", ResultD->GetTotalEntries(),
	 NorthLatitude);
  FieldName.String();
  printf("\n");
#endif
  
  if (ResultD->GetTotalEntries() == 0) {
    // no hits rules out entire search
    delete ResultA;
    delete ResultC;
#ifdef DEBUG
    printf("No hits in last search, so bailing out\n");
#endif
    return(ResultD);
  }
  ResultC->And(*ResultD);
#ifdef DEBUG
  printf("Now have %i entries in range.\n",
	 ResultC->GetTotalEntries());
#endif
  delete ResultD;
  
  if (ResultC->GetTotalEntries() == 0) {
    // no hits rules out entire search
    // BUGFIX #2 (docs/BUG_CATALOG.md#srcgeosearchcxx): ResultA was
    // never deleted on this path -- every other early-return in this
    // function frees it first, but this one (the last of five) didn't.
    delete ResultA;
#ifdef DEBUG
    printf("No hits in last search, so bailing out\n");
#endif
    return(ResultC);
  }

  // ResultA and ResultC contain our Lat/Long intrsections.  AND them
  ResultA->And(*ResultC);
  delete ResultC;
#ifdef DEBUG
  printf("Now have %i entries in range, heading back\n",
	 ResultA->GetTotalEntries());
#endif
  return(ResultA);		// full 'o hits (maybe)
  
}

