/*@@@
File:		valsearch.cxx
Description:	Class INDEX - searching for numbers, dates and areas
@@@*/

// These searches read all values of a field, which are in the file of the
// field, and compare each. See FIELDVALUE. BUGFIX #1
// (docs/BUG_CATALOG.md#srcvalsearchcxx): the searches that were in
// numsearch.cxx, datesearch.cxx and geosearch.cxx found nothing in a database
// that was indexed in more than one run, or cleaned with Iutil -c.

#include <algorithm>
#include <map>
#include <math.h>
#include <string>

#include "isearch.hxx"
#include "dtreg.hxx"
#include "rcache.hxx"
#include "index.hxx"
#include "fieldvalue.hxx"
#include "idb.hxx"


PIRSET
INDEX::RecordsAt(std::vector<GPTYPE> Places) {
  PIRSET Result = new IRSET(Parent);
  MDT* Mdt = Parent->GetMainMdt();
  if (Places.empty() || !Mdt) return Result;
  std::sort(Places.begin(), Places.end());
  Mdt->ExpectLookups(Places.size());
  IRESULT Hit;
  Hit.SetHitCount(1);
  Hit.SetScore(0);
  Hit.SetMdt(*Mdt);
  SIZE_T Last = 0;
  for (const GPTYPE Gp : Places) {
    // BUGFIX #3 (docs/BUG_CATALOG.md#srcvalsearchcxx): documents that are marked
    // as deleted were found.
    MDTSPAN Span;
    if (Mdt->GetSpan(Gp, &Span) == 0 || Span.Deleted || Span.Index == Last)
      continue;
    Last = Span.Index;
    Hit.SetMdtIndex((INT)Span.Index);
    Result->FastAddEntry(Hit, 1);
  }
  Result->SortByIndex();
  Result->MergeEntries(1);
  return Result;
}


std::vector<FIELDVALUE>
INDEX::FieldValues(const STRING& FieldName) const {
  STRING FieldType, FileName;
  Parent->FieldTypes.GetValue(FieldName, &FieldType);
  if (FIELDVALUE::GetKind(FieldType) == FIELDVALUE::WORDS) return {};
  Parent->DfdtGetFileName(FieldName, &FileName);
  std::vector<FIELDVALUE> Values;
  // BUGFIX #4 (docs/BUG_CATALOG.md#srcvalsearchcxx): if the file was missing or
  // damaged, the search found nothing, as if there were no such values.
  if (!FIELDVALUE::ReadAll(FileName, FieldType, &Values))
    SetDamaged("the values of " + std::string((const char*)FieldName));
  return Values;
}


PIRSET
INDEX::NumericSearch(const DOUBLE From, const DOUBLE To,
		     const STRING& FieldName, const INT4 Relation) {
  STRING FieldType;
  Parent->FieldTypes.GetValue(FieldName, &FieldType);
  const FIELDVALUE::KIND Kind = FIELDVALUE::GetKind(FieldType);
  std::vector<GPTYPE> Places;
  if (Kind == FIELDVALUE::NUMBER || Kind == FIELDVALUE::TIME)
    for (const FIELDVALUE& Value : FieldValues(FieldName))
      if (Value.Fits(Kind, Relation, From, To)) Places.push_back(Value.Gp);
  return RecordsAt(Places);
}


PIRSET
INDEX::ValueSearch(const STRING& QueryTerm, const STRING& FieldName,
		   INT4 Relation) {
  STRING FieldType;
  Parent->FieldTypes.GetValue(FieldName, &FieldType);
  const FIELDVALUE::KIND Kind = FIELDVALUE::GetKind(FieldType);
  if (Kind == FIELDVALUE::AREA) return AreaSearch(QueryTerm, FieldName);
  INT Sign = Relation;
  DOUBLE From, To;
  if (FIELDVALUE::ReadQuery((const char*)QueryTerm, Kind, &Sign, &From, &To))
    return NumericSearch(From, To, FieldName, Sign);
  const bool Time = (Kind == FIELDVALUE::TIME);
  Remark("Field " + std::string((const char*)FieldName) + " has " +
	 (Time ? "dates" : "numbers") + ", and \"" + (const char*)QueryTerm +
	 "\" is none. Examples: " +
	 (Time ? "1985, 1985-02, >=1985-02-01, 1985..1990" :
	  "7.5, >=7.5, 7..10"));
  return new IRSET(Parent);
}


PIRSET
INDEX::AreaSearch(const STRING& QueryTerm, const STRING& FieldName) {
  std::string Text = (const char*)QueryTerm;
  STRING Upper = QueryTerm;
  Upper.UpperCase();
  const STRINGINDEX Rect = Upper.Search("RECT{");
  if (Rect > 0) Text.erase(0, Rect + 4);
  Text = Text.substr(0, Text.find('}'));
  std::replace(Text.begin(), Text.end(), ',', ' ');
  // BUGFIX #5 (docs/BUG_CATALOG.md#srcvalsearchcxx): two of them are exchanged
  // below before it is known that there are four.
  DOUBLE Edge[4] = {};
  const char* At = Text.c_str();
  INT Count = 0;
  for (char* End; Count < 4; Count++, At = End) {
    Edge[Count] = strtod(At, &End);
    if (End == At || !isfinite(Edge[Count])) break;
  }
  // FGDC's existing BOUNDING query uses north, south, west and east.
  IDB* Database = dynamic_cast<IDB*>(Parent);
  STRING Doctype;
  if (Database) Database->GetGlobalDocType(&Doctype);
  if (Rect == 0 && !(Doctype.CaseEquals("FGDC") &&
                     FieldName.CaseEquals("BOUNDING")))
    std::swap(Edge[1], Edge[2]);
  if (Count < 4 || At[strspn(At, " \t")] != '\0' || Edge[0] < Edge[1]) {
    Remark("\"" + std::string((const char*)QueryTerm) + "\" is no area. It has "
	   "to be RECT{north south west east}, in degrees.");
    return new IRSET(Parent);
  }
  return BoundingRectangle(Edge[0], Edge[1], Edge[2], Edge[3], FieldName);
}


PIRSET
INDEX::BoundingRectangle(const DOUBLE North, const DOUBLE South,
			 const DOUBLE West, const DOUBLE East,
			 const STRING& FieldName) {
  std::vector<GPTYPE> Places;
  bool Known = false;
  const INT Fields = Parent->DfdtGetTotalEntries();
  for (INT x = 1; x <= Fields; x++) {
    DFD Dfd;
    STRING Name, FieldType;
    Parent->DfdtGetEntry(x, &Dfd);
    Dfd.GetFieldName(&Name);
    Parent->FieldTypes.GetValue(Name, &FieldType);
    if (FIELDVALUE::GetKind(FieldType) != FIELDVALUE::AREA ||
	(FieldName.GetLength() > 0 && !FieldName.CaseEquals(Name)))
      continue;
    Known = true;
    for (const FIELDVALUE& Value : FieldValues(Name))
      if (Value.Meets(North, South, West, East)) Places.push_back(Value.Gp);
  }
  // Legacy databases can have an area in four fields of numbers. The first
  // one of each belong together, and so on; FGDC indexes whole boxes instead.
  IDB* Database = dynamic_cast<IDB*>(Parent);
  STRING Doctype;
  if (Database) Database->GetGlobalDocType(&Doctype);
  if (!Known && FieldName.GetLength() == 0 && !Doctype.CaseEquals("FGDC")) {
    std::map<SIZE_T, std::vector<FIELDVALUE>> Edges[4];
    static const char* const Names[] = {
      "WESTBC", "NORTHBC", "EASTBC", "SOUTHBC"
    };
    for (INT x = 0; x < 4; x++)
      for (const FIELDVALUE& Value : FieldValues(Names[x])) {
	Known = true;
	Edges[x][Parent->GetMainMdt()->LookupByGp(Value.Gp)].push_back(Value);
      }
    for (const auto& Record : Edges[0])
      for (size_t n = 0; n < Record.second.size(); n++) {
	FIELDVALUE Area = Record.second[n];
	INT x = 1;
	for (; x < 4 && n < Edges[x][Record.first].size(); x++)
	  Area.Numbers[x] = Edges[x][Record.first][n].Numbers[0];
	if (x == 4 && Area.Meets(North, South, West, East))
	  Places.push_back(Area.Gp);
      }
  }
  if (!Known) {
    if (FieldName.GetLength() > 0)
      Remark("Field " + std::string((const char*)FieldName) +
	     " has no areas.");
    else
      Remark("This database has no field with areas.");
  }
  return RecordsAt(Places);
}


/// Counts in which years a time is, for WriteCentroid(). If its begin or its
/// end is not known, only the other one counts.
static void
CountYears(const FIELDVALUE& Value, std::map<INT, INT>* Years) {
  SRCH_DATE First(Value.Numbers[0]), Last(Value.Numbers[1]);
  if (Value.Numbers[1] == DATE_PRESENT) Last.GetTodaysDate();
  if (Value.Numbers[0] <= 0) First = Last;
  First.TrimToYear();
  Last.TrimToYear();
  for (INT Year = (INT)First.GetValue(); Year <= (INT)Last.GetValue(); Year++)
    (*Years)[Year]++;
}


/// Counts in which squares of one degree an area is, for WriteCentroid().
static void
CountSquares(const FIELDVALUE& Value, std::map<std::pair<INT, INT>, INT>* Bins) {
  const INT West = (INT)floor(Value.Numbers[0]);
  INT East = std::max((INT)ceil(Value.Numbers[2]), West + 1);
  if (Value.Numbers[2] < Value.Numbers[0]) East += 360;
  const INT South = (INT)floor(Value.Numbers[3]);
  const INT North = std::max((INT)ceil(Value.Numbers[1]), South + 1);
  for (INT Lat = South; Lat < North; Lat++)
    for (INT Lon = West; Lon < std::min(East, West + 360); Lon++)
      (*Bins)[{ (Lon + 540) % 360 - 180, Lat }]++;
}


// BUGFIX #2 (docs/BUG_CATALOG.md#srcvalsearchcxx): years after 2049 were
// counted behind the end of an array, and some of the XML had wrong tags.
void
INDEX::WriteValues(FILE* Fp) const {
  const INT Fields = Parent->DfdtGetTotalEntries();
  for (INT x = 1; x <= Fields; x++) {
    DFD Dfd;
    STRING Name, FieldType;
    Parent->DfdtGetEntry(x, &Dfd);
    Dfd.GetFieldName(&Name);
    Parent->FieldTypes.GetValue(Name, &FieldType);
    const FIELDVALUE::KIND Kind = FIELDVALUE::GetKind(FieldType);
    // The fields with a whole path are the same ones again.
    if (Kind == FIELDVALUE::WORDS || Name.Search("METADATA_") > 0) continue;
    const std::vector<FIELDVALUE> Values = FieldValues(Name);
    if (Values.empty()) continue;
    fprintf(Fp, "    <field name=\"%s\" type=\"%s\">\n", (const char*)Name,
	    (const char*)FieldType);
    if (Kind == FIELDVALUE::NUMBER) {
      DOUBLE Low = Values[0].Numbers[0], High = Values[0].Numbers[1];
      for (const FIELDVALUE& Value : Values) {
	Low = std::min(Low, Value.Numbers[0]);
	High = std::max(High, Value.Numbers[1]);
      }
      fprintf(Fp, "      <maximum>%.2f</maximum>\n", High);
      fprintf(Fp, "      <minimum>%.2f</minimum>\n", Low);
    } else if (Kind == FIELDVALUE::TIME) {
      std::map<INT, INT> Years;
      for (const FIELDVALUE& Value : Values) CountYears(Value, &Years);
      for (const auto& Year : Years)
	fprintf(Fp, "      <year freq=\"%d\">%d</year>\n", Year.second,
		Year.first);
    } else {
      std::map<std::pair<INT, INT>, INT> Bins;
      for (const FIELDVALUE& Value : Values) CountSquares(Value, &Bins);
      for (const auto& Bin : Bins)
	fprintf(Fp, "      <coordinate_bin freq=\"%d\">\n"
		"        <longitude>%d</longitude>\n"
		"        <latitude>%d</latitude>\n"
		"      </coordinate_bin>\n", Bin.second, Bin.first.first,
		Bin.first.second);
    }
    fprintf(Fp, "    </field>\n");
  }
}
