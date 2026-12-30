/* $Id: index.cxx,v 1.51 2000/10/12 18:00:06 cnidr Exp $ */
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
File:		index.cxx
Version:	1.01
$Revision: 1.51 $
Description:	Class INDEX
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include <algorithm>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <sys/stat.h>

#include "defs.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "strlist.hxx"
#include "common.hxx"
#include "sw.hxx"
#include "language.hxx"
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
#include "date.hxx"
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

//const INT StopWordSize = 400;
const INT StopWordSize = (sizeof(stoplist)/sizeof(stoplist[0]));
#define MAXINDEXNUM 20

static PCHR MemoryData;
static INT MemoryDataLength;


/// Puts a space in place of everything that is not a letter or a digit, in
/// a buffer of the length that the index compares.
void 
BufferClean(CHR *Buffer, const GDT_BOOLEAN MarksAreBlank)
{
  INT z;
  if (MarksAreBlank)
    BlankMarks(Buffer, StringCompLength);
  const CHARTABLE& Chars = CharTable();
  for (z = 0; z<StringCompLength; z++) {
    //    if (!isalnum(Buffer[z]))
    if (!Chars.Alnum[(UCHR)Buffer[z]])
      Buffer[z] = ' ';
  }
}


INDEX::INDEX(const PIDBOBJ DbParent, const STRING& NewFileName)
{
  STRING CheckName;
  CHR Tmp[256];
  // BUGFIX #3: SetCache/DocTypePtr/TheThesaurus (raw pointers) and
  // MergeStatus/Accesses/InCache/OutCache (counters) were left
  // uninitialized here, so any code path reading them before an
  // explicit assignment (e.g. the destructor's commented-out
  // `delete SetCache`, were it ever re-enabled) would act on
  // indeterminate values. See docs/BUG_CATALOG.md#srcindexcxx.
  SetCache = nullptr;
  SourceFp = nullptr;
  SourceFile = 0;
  SourceStart = SourceLow = SourceHigh = 0;
  DocTypePtr = nullptr;
  TheThesaurus = nullptr;
  MergeStatus = GDT_FALSE;
  Accesses = InCache = OutCache = 0;
  Parent = DbParent;
  IndexFileName = NewFileName;
  Parent->ComposeDbFn(&CheckName, ".num");
  //  SetCache=new RCACHE(Parent);
  // see if .num file exists...  
  FILE *fa=Parent->ffopen(CheckName,"r");
  if(fa){
    if (!fgets(Tmp,256,fa)) {
      Parent->ffclose(fa);
      IndexNum=0;
      return;
    }
    IndexNum=atoi(Tmp);
    fclose(fa);
  }else
    IndexNum=0;
#ifdef DICTIONARY
  Dict = new DICTIONARY(DbParent);
#endif
}

/* Inlined
  void 
  INDEX::SetDocTypePtr(const PDOCTYPE NewDocTypePtr) {
  DocTypePtr = NewDocTypePtr;
  }


  PDOCTYPE 
  INDEX::GetDocTypePtr() {
  return DocTypePtr;
  }
*/

// A word position with the next characters of its text as one number.
struct SORTWORD {
  UINT8  Key;
  GPTYPE Gp;
};


// Sorts Words, which agree in their first Depth characters and come in
// ascending order of position, by the rest of the StringCompLength
// characters that count.
/// Sorts words whose first Depth bytes are the same by the bytes that
/// follow, eight at a time.
static void
SortWords(SORTWORD* Words, const INT Count, const UCHR* Text,
	  const INT Depth)
{
  const INT KeyLength = 8;
  const INT Length = std::min(KeyLength, StringCompLength - Depth);
  INT x, y;
  for (x=0; x<Count; x++) {
    const UCHR* p = Text + Words[x].Gp + Depth;
    UINT8 Key = 0;
    for (y=0; y<Length && p[y]; y++)
      Key |= (UINT8)p[y] << (8*(KeyLength-1-y));
    Words[x].Key = Key;
  }
  std::sort(Words, Words + Count,
	    [](const SORTWORD& a, const SORTWORD& c) {
	      return a.Key != c.Key ? a.Key < c.Key : a.Gp < c.Gp;
	    });
  if (Depth + KeyLength >= StringCompLength)
    return;
  for (x=0; x<Count; x=y) {
    for (y=x+1; y<Count && Words[y].Key == Words[x].Key; y++)
      ;
    // Equal so far; if the key ends in a zero, so did the text.
    if (y - x > 1 && (Words[x].Key & 0xff))
      SortWords(Words + x, y - x, Text, Depth + KeyLength);
  }
}


// Sorts Index, the word positions in Data, by the first StringCompLength
// characters at each position as strncmp() orders them; equal words stay
// in the order of their positions. Data[DataLength] must be '\0', and
// Index must come in ascending order.
//
// The first two characters choose a bucket. Within a bucket the following
// characters are compared eight at a time, as numbers, and only words that
// are still equal are looked up in the text again.
void
SortWordIndex(GPTYPE* Index, const INT Count, const CHR* Data)
{
  const INT Buckets = 65536;
  if (Count < 2)
    return;

  const UCHR* Text = (const UCHR*)Data;
  auto Bucket = [Text](const GPTYPE Gp) -> INT {
    return Text[Gp] ? ((INT)Text[Gp] << 8) | Text[Gp+1] : 0;
  };
  std::vector<INT> Start(Buckets + 1, 0);
  INT b, x;
  for (x=0; x<Count; x++)
    Start[Bucket(Index[x]) + 1]++;
  for (b=0; b<Buckets; b++)
    Start[b+1] += Start[b];
  {
    std::vector<GPTYPE> Unsorted(Index, Index + Count);
    std::vector<INT> Next(Start.begin(), Start.end() - 1);
    for (x=0; x<Count; x++)
      Index[Next[Bucket(Unsorted[x])]++] = Unsorted[x];
  }

  std::vector<SORTWORD> Words;
  for (b=0; b<Buckets; b++) {
    const INT First = Start[b], Total = Start[b+1] - First;
    // Where the second character is the end of the text, all are equal.
    if (Total < 2 || (b & 0xff) == 0)
      continue;
    Words.resize(Total);
    for (x=0; x<Total; x++)
      Words[x].Gp = Index[First + x];
    SortWords(Words.data(), Total, Text, 2);
    for (x=0; x<Total; x++)
      Index[First + x] = Words[x].Gp;
  }
}


// Text is what was read at the end of the record, not cleaned yet.
void
TEXTBREAK::SetAfter(const CHR* Text, const INT Length)
{
  const CHARTABLE& Chars = CharTable();
  INT x;
  for (x=0; x<Length; x++)
    After[x] = (CHR)Chars.Clean[(UCHR)Text[x]];
  After[x] = '\0';
}


// SortWordIndex() for text that was put together from several files.
//
// BUGFIX #11 (docs/BUG_CATALOG.md#srcindexcxx): the last words of a file
// were sorted by the text of the next file in memory, but a search reads
// them from their own file, where nothing follows. An entry that is out of
// order stops the binary search, so phrases were not found. Those words are
// now sorted separately, by the text that the search will see.
void
SortWordIndex(GPTYPE* Index, const INT Count, const CHR* Data,
	      const std::vector<TEXTBREAK>& Breaks)
{
  struct LASTWORD {
    GPTYPE Gp;
    CHR    Text[StringCompLength + 1];
  };
  std::vector<LASTWORD> Last;
  SIZE_T b = 0;
  INT x, Others = 0;
  for (x=0; x<Count; x++) {
    const GPTYPE Gp = Index[x];
    while (b < Breaks.size() && Breaks[b].End <= Gp)
      b++;
    if (b == Breaks.size() || Gp + StringCompLength <= Breaks[b].End) {
      Index[Others++] = Gp;
      continue;
    }
    LASTWORD Word;
    INT n = (INT)(Breaks[b].End - Gp);
    Word.Gp = Gp;
    memcpy(Word.Text, Data + Gp, n);
    snprintf(Word.Text + n, sizeof(Word.Text) - n, "%s", Breaks[b].After);
    Last.push_back(Word);
  }

  SortWordIndex(Index, Others, Data);
  std::sort(Last.begin(), Last.end(),
	    [](const LASTWORD& a, const LASTWORD& c) {
	      const int z = strcmp(a.Text, c.Text);
	      return z != 0 ? z < 0 : a.Gp < c.Gp;
	    });

  // Merge the two lists from the end, where there is room.
  INT y = (INT)Last.size();
  for (x=Count; y>0; ) {
    int z = -1;
    if (Others > 0) {
      const GPTYPE Gp = Index[Others-1];
      z = strncmp(Data + Gp, Last[y-1].Text, StringCompLength);
      if (z == 0)
	z = Gp < Last[y-1].Gp ? -1 : 1;
    }
    Index[--x] = z > 0 ? Index[--Others] : Last[--y].Gp;
  }
}


#ifdef DICTIONARY
void 
INDEX::CreateDictionary(void) {
  Dict->CreateNew();
}


void 
INDEX::CreateCentroid(void) {
  FILE *out=nullptr;
  STRING CentroidName;
  Parent->ComposeDbFn(&CentroidName, DbExtCentroid);
  out = Parent->ffopen(CentroidName, "w");
  if (!out) {
    fprintf(stderr,"Can't open ");
    CentroidName.Print(stderr);
    fprintf(stderr,":");
    fprintf(stderr,"%s\n", strerror(errno));
  }
  if (Dict->GetSearchable())
    Dict->Print(out);
  else {
    fprintf(stderr,"You must generate a dictionary with the -dict option,\n");
    fprintf(stderr,"before you can create a centroid.\n");
  }
}
#endif


// Writes one field-index entry per (field, occurrence) pair found in
// Record's field-coordinate table (DFT/DF/FCT/FC), appending to that
// field's on-disk index file. "text" fields store a GP start/end pair;
// "num"/"date"/"date-range" fields additionally read the field's raw
// text back via GetIndirectBuffer() and store the parsed value(s).
void
INDEX::WriteFieldData(const RECORD& Record, const GPTYPE GpOffset)
{
  const DFT& dft = Record.DftRef();
  INT total = dft.GetTotalEntries();
  INT x;
  PFILE fp=nullptr;
  std::vector<FC> Fcs;
  GPTYPE gp;
  CHR *Buffer;
  INT4 fLen;
  INT4 Val;
  DOUBLE fVal;
  DOUBLE fStartVal, fEndVal;
 
  STRING tmp;
  CHR MyFile[256],tt[256],*p;
  INT FileVal,k,j;

  PDOCTYPE DocTypePtr;
  STRING DocType;
  Record.GetDocumentType(&DocType);
  DocTypePtr = GetDocTypePtr();
 
  // BUGFIX #23 (docs/BUG_CATALOG.md#srcindexcxx): a search looks for a place
  // with a binary search, so they have to be in order. The document type can
  // find them in another one, such as subfield i before a in a MARC title, and
  // can make an entry of each.
  std::map<std::string, std::vector<FC>> Fields;
  for (x=1; x<=total; x++) {
    dft.EntryRef(x).FctRef().GetAll(&Fcs);
    std::vector<FC>& All = Fields[(const char*)dft.EntryRef(x).FieldNameRef()];
    All.insert(All.end(), Fcs.begin(), Fcs.end());
  }

  for (auto& Entry : Fields) {
    const STRING FieldName = Entry.first.c_str();
    const FIELDFILE& Field = GetFieldFile(FieldName);
    const STRING& FieldType = Field.Type;
    fp = Field.Fp;
    
    std::stable_sort(Entry.second.begin(), Entry.second.end(), [](FC a, FC b) {
      return a.GetFieldStart() < b.GetFieldStart(); });
    for (FC& fc : Entry.second) {
      
      if (FieldType.CaseEquals("text")) {
	gp = fc.GetFieldStart() + GpOffset;
	//	fwrite(&gp, 1, sizeof(GPTYPE), fp);
	
	Parent->GpFwrite(&gp, 1, sizeof(GPTYPE), fp);
	gp = fc.GetFieldEnd() + GpOffset;
	
	//	fwrite(&gp, 1, sizeof(GPTYPE), fp);
	Parent->GpFwrite(&gp, 1, sizeof(GPTYPE), fp);
	
#ifdef DEBUG
	printf("FieldName=");
	FieldName.Print();
	printf("\nFieldType=");
	FieldType.Print();
	printf(", gp(start)=%i, gp(end)=%i\n", gp, gp);
#endif
	
	
      } else if (FieldType.CaseEquals("num")) {
	
	gp = fc.GetFieldStart() + GpOffset;
	
	fLen = fc.GetFieldEnd() - fc.GetFieldStart() + 1;
	Buffer = new CHR [fLen+1];
	GetIndirectBuffer(gp,Buffer,0,fLen);
	//	Buffer[fLen] = '\0';
	fVal = DocTypePtr->ParseNumeric(Buffer);
	
	fwrite((char*)&gp, 1, sizeof(GPTYPE), fp);
	fwrite((char*)&fVal, 1, sizeof(DOUBLE), fp);
	
#ifdef DEBUG
	cout << "FieldName=" << FieldName << endl;
	cout << "FieldType=" << FieldType;
	cout << ", gp=" << gp;
	cout << ", Val=" << fVal<< endl;
#endif
	
	delete [] Buffer;

      } else if (FieldType.CaseEquals("date")) {

	gp = fc.GetFieldStart() + GpOffset;
	fLen = fc.GetFieldEnd() - fc.GetFieldStart() + 1;
	
	Buffer = new CHR [fLen+1];
	GetIndirectBuffer(gp,Buffer,0,fLen);
	//	Buffer[fLen] = '\0';
	
	DocTypePtr->ParseDate(Buffer,&fStartVal,&fEndVal);
	fwrite((char*)&gp, 1, sizeof(GPTYPE), fp);
	fwrite((char*)&fStartVal, 1, sizeof(DOUBLE), fp);
	fwrite((char*)&fEndVal, 1, sizeof(DOUBLE), fp);
	
#ifdef DEBUG
	cout << "FieldName=" << FieldName << endl;
	cout << "FieldType=" << FieldType << endl;
	cout << "gp=" << gp;
	cout << ", [" << fStartVal;
	cout << ", " << fEndVal << "]" << endl;
#endif
	
	delete [] Buffer;
	
      } else if (FieldType.CaseEquals("date-range")) {
	gp = fc.GetFieldStart() + GpOffset;
	fLen = fc.GetFieldEnd() - fc.GetFieldStart() + 1;
	
	Buffer = new CHR [fLen+1];
	GetIndirectBuffer(gp,Buffer,0,fLen);
	//	Buffer[fLen] = '\0';
	
	DocTypePtr->ParseDateRange(Buffer,&fStartVal,&fEndVal);
	fwrite((char*)&gp, 1, sizeof(GPTYPE), fp);
	fwrite((char*)&fStartVal, 1, sizeof(DOUBLE), fp);
	fwrite((char*)&fEndVal, 1, sizeof(DOUBLE), fp);
	
#ifdef DEBUG
	cout << "FieldName=" << FieldName << endl;
	cout << "FieldType=" << FieldType << endl;
	cout << "gp=" << gp;
	cout << ", [" << (INT)fStartVal;
	cout << ", " << (INT)fEndVal << "]" << endl;
#endif
	
	delete [] Buffer;
	
      } else if (FieldType.CaseEquals("range")) {
	gp = fc.GetFieldStart() + GpOffset;
	fLen = fc.GetFieldEnd() - fc.GetFieldStart() + 1;
	
	Buffer = new CHR [fLen+1];
	GetIndirectBuffer(gp,Buffer,0,fLen);
	//	Buffer[fLen] = '\0';
	
	DocTypePtr->ParseRange(Buffer,&fStartVal,&fEndVal);
	fwrite((char*)&gp, 1, sizeof(GPTYPE), fp);
	fwrite((char*)&fStartVal, 1, sizeof(DOUBLE), fp);
	fwrite((char*)&fEndVal, 1, sizeof(DOUBLE), fp);
	
#ifdef DEBUG
	cout << "FieldName=" << FieldName << endl;
	cout << "FieldType=" << FieldType << endl;
	cout << "gp=" << gp;
	cout << ", [" << fStartVal;
	cout << ", " << fEndVal << "]" << endl;
#endif
	
	delete [] Buffer;
	
      } else if (FieldType.CaseEquals("gpoly")) {
	gp = fc.GetFieldStart() + GpOffset;
	fLen = fc.GetFieldEnd() - fc.GetFieldStart() + 1;
	
	Buffer = new CHR [fLen+1];
	GetIndirectBuffer(gp,Buffer,0,fLen);

	DOUBLE vertices[4];
	INT npairs = DocTypePtr->ParseGPoly(Buffer,vertices);

	if (npairs > 0) {
	  fwrite((char*)&gp, 1, sizeof(GPTYPE), fp);
	  fwrite((char*)&npairs, 1, sizeof(INT), fp);
	  fwrite((char*)vertices, npairs*2, sizeof(DOUBLE), fp);
	}
	
#ifdef DEBUG
	cout << "FieldName=" << FieldName << endl;
	cout << "FieldType=" << FieldType << endl;
	cout << "gp=" << gp << ", " << npairs << " points," << endl;
	cout << "GPOLY = [(" 
	     << vertices[0] << "," 
	     << vertices[1] << ") ("
	     << vertices[2] << ","
	     << vertices[3] << ")]" << endl;
#endif
	delete [] Buffer;
	
      } else if (FieldType.CaseEquals("computed")) {
	gp = fc.GetFieldStart() + GpOffset;
	fLen = fc.GetFieldEnd() - fc.GetFieldStart() + 1;
	
	Buffer = new CHR [fLen+1];
	GetIndirectBuffer(gp,Buffer,0,fLen);
	//	Buffer[fLen] = '\0';
	
	fVal = DocTypePtr->ParseComputed(FieldName,Buffer);
	
	fwrite((char*)&gp, 1, sizeof(GPTYPE), fp);
	fwrite((char*)&fVal, 1, sizeof(DOUBLE), fp);
	
#ifdef DEBUG
	cout << "FieldName=" << FieldName << endl;
	cout << "FieldType=" << FieldType << endl;
	cout << "gp=" << gp;
	cout << ", computed value=" << fVal;
	cout << endl;
#endif
	
	delete [] Buffer;
	
      } else {
	gp = fc.GetFieldStart() + GpOffset;
	Parent->GpFwrite(&gp, 1, sizeof(GPTYPE), fp);
	gp = fc.GetFieldEnd() + GpOffset;
	Parent->GpFwrite(&gp, 1, sizeof(GPTYPE), fp);
#ifdef DEBUG
	cout << "FieldName=" << FieldName << endl;
	cout << "No FieldType";
	cout << ", gp(start)=" << gp;
	cout << ", gp(end)=" << gp << endl;
#endif
      }
    } 
  }
}


// Returns FieldName's open field file and its type. Nearly every record
// has the same fields, so the files stay open from one record to the next;
// beyond MaxFieldFiles the one used longest ago is closed.
const INDEX::FIELDFILE&
INDEX::GetFieldFile(const STRING& FieldName)
{
  FIELDFILE* Oldest = nullptr;
  for (FIELDFILE& File : FieldFiles) {
    if (File.Name.Equals(FieldName)) {
      File.Used = ++FieldFileUse;
      return File;
    }
    if (!Oldest || File.Used < Oldest->Used)
      Oldest = &File;
  }
  if (FieldFiles.size() >= MaxFieldFiles) {
    CloseFieldFile(*Oldest);
  } else {
    FieldFiles.emplace_back();
    Oldest = &FieldFiles.back();
  }
  STRING FileName;
  Oldest->Name = FieldName;
  Parent->FieldTypes.GetValue(FieldName, &Oldest->Type);
  Parent->DfdtGetFileName(FieldName, &FileName);
  Oldest->Used = ++FieldFileUse;
  Oldest->Fp = fopen(FileName, "ab");
  if (!Oldest->Fp) {
    perror(FileName);
    EXIT_ERROR;
  }
  return *Oldest;
}


void
INDEX::CloseFieldFile(const FIELDFILE& File)
{
  if (fclose(File.Fp) != 0) {
    perror("Error writing field data");
    EXIT_ERROR;
  }
}


void
INDEX::CloseFieldFiles()
{
  for (const FIELDFILE& File : FieldFiles)
    CloseFieldFile(File);
  FieldFiles.clear();
}

/*
  void 
  INDEX::SetMergeStatus(GDT_BOOLEAN a)
  {
  MergeStatus=a;
  }
*/

void
INDEX::KeepText(const RECORD& Record, const CHR* Text, const INT Length) {
  if (!AccentsAreFolded || CodesSeen)
    return;
  std::vector<TEXTESCAPE> Escapes;
  Parent->FindEscapes(Record, Text, Length, &Escapes);
  for (const TEXTESCAPE& Escape : Escapes) {
    if (!IsAscii(Escape.Text.data(), Escape.Text.size())) {
      CodesSeen = true;
      STRING FileName;
      Record.GetFullFileName(&FileName);
      fprintf(stderr, "WARNING: ");
      FileName.Print(stderr);
      fprintf(stderr, " has accented letters that are written as codes.\n"
	      "Words with such letters are only found if you index with -engine %s.\n",
	      EngineFts5);
      return;
    }
  }
}


// Puts the text of the record at the end of MemoryData in the form in which it
// is compared. The letters without their accents take fewer bytes, or more, so
// Words, the positions of its words, move. Places gets where they were. Returns
// the new length.
static INT
FoldRecord(const INT Length, GPTYPE* Words, const INT WordCount,
	   UINT4* MemorySize, std::vector<TEXTPLACE>* Places) {
  const CHR* const Text = MemoryData + MemoryDataLength;
  const GPTYPE Base = (GPTYPE)MemoryDataLength;
  const GPTYPE FirstShift = Places->back().Shift;
  std::string Result;
  Result.reserve((size_t)Length + 1);
  size_t Next = 0;
  for (INT x = 0; x < WordCount; x++) {
    const size_t Word = (size_t)(Words[x] - Base);
    FoldLetters(Text + Next, Word - Next, &Result);
    Next = Word;
    Words[x] = Base + Result.size();
    // A position in the file is FirstShift more than one in the text as it was.
    const GPTYPE Shift = FirstShift + Word - Result.size();
    if (Shift != Places->back().Shift)
      Places->push_back({ Words[x], Shift });
  }
  FoldLetters(Text + Next, (size_t)Length - Next, &Result);
  if (Result.size() + MemoryDataLength >= *MemorySize) {
    *MemorySize = (UINT4)(Result.size() + MemoryDataLength + 1);
    CHR* const Larger = new CHR[*MemorySize];
    memcpy(Larger, MemoryData, (size_t)MemoryDataLength);
    delete [] MemoryData;
    MemoryData = Larger;
  }
  memcpy(MemoryData + MemoryDataLength, Result.data(), Result.size());
  return (INT)Result.size();
}


// Core indexing loop: reads the record list (one source-document
// path/offset per line) from RecordListFp, loads each document's text
// into the shared MemoryData buffer up to the configured indexing
// memory budget, tokenizes it into GPs via BuildGpList(), and flushes
// to disk (FlushIndexFiles()) whenever that budget is exceeded --
// producing the numbered ".1", ".2", ... sub-index files that
// MergeIndexFiles()/CollapseIndexFiles() later combine.
void
INDEX::AddRecordList(PFILE RecordListFp)
{
  UINT4 DataMemorySize = (UINT4)(Parent->GetIndexingMemory() );

  // JMF Test

  //DataMemorySize=5000;
  
  //  UINT4 IndexMemorySize = (UINT4)((DataMemorySize / 3) * sizeof(GPTYPE));
  //  PGPTYPE MemoryIndex = new GPTYPE[(IndexMemorySize / sizeof(GPTYPE)) + 1];


  UINT4 IndexMemorySize = (UINT4)(DataMemorySize / 3); // jw patch
  PGPTYPE MemoryIndex = new GPTYPE[IndexMemorySize+1]; // jw patch
  
  MemoryData = new CHR[DataMemorySize];
  INT FirstRecord = 1;
  INT CurrentRecord;
  INT MemoryIndexLength;
  INT WordCount;		// for the message; they need not stay in MemoryIndex
  PFILE DataFp = nullptr;
  RECORD record;
  STRING s, DataFileName, OldDataFileName;
  MDTREC mdtrec;
  GPTYPE DataFileSize;
  INT GpListSize;
  INT Error;
  GPTYPE TrueGlobalStart = 0;
  GPTYPE TrueGlobalEnd = 0;
  GPTYPE OldGlobalStart=0;
  MDTREC lastmdtrec;
  INT j;
  CHR *p;
  CHR TempBuffer[80];
  STRING RecordFlag;
  STRING Doctype;
  GDT_BOOLEAN Break;
  INT rcount=0,didmod=0;
  // Where the text in MemoryData is not followed by what follows it in its
  // file, and the file position after the last record.
  std::vector<TEXTBREAK> Breaks;
  TEXTBREAK LastEnd;
  FOFF NextInFile = -1;
  GPTYPE LastStart = 0;		// of a record in its file
  // Where the text in MemoryData goes on at another global position than the
  // one after the text before it.
  std::vector<TEXTPLACE> Places;
  std::string InFile;	// the text of a record as it is in the file

  Break = GDT_FALSE;
  do {
    CurrentRecord = FirstRecord;
    Error = 0;
    MemoryDataLength = 0;
    MemoryIndexLength = 0;
    WordCount = 0;
    //    MemoryData[0] = (CHR)NULL;
    MemoryData[0] = '\0';
    Breaks.clear();
    Places.clear();
    NextInFile = -1;
    OldGlobalStart = Parent->GetMainMdt()->GetNextGlobal();

    do {
      didmod=1;
      if (!Break) {
	RecordFlag.FGet(RecordListFp, 3);
      }
      if ( (RecordFlag == "#") || (Break) ) {
	
	if (!Break) {
	  record.Read(RecordListFp);
	}
	Break = GDT_FALSE;
	record.GetFullFileName(&DataFileName);
	if (!DataFileName.Equals(OldDataFileName)) {
	  if (DataFp) {
	    fclose(DataFp);
	  }
	  DataFp = fopen(DataFileName, "rb");
	}
	if (!DataFp) {
	  // ER
	  fprintf(stderr,"   Skipping file ");
	  DataFileName.Print(stderr);
	  fprintf(stderr," ... (Error opening file)\n");
	  CurrentRecord++;
	} else {
	  if (record.GetRecordEnd() == 0) {
	    //	    fseek(DataFp, 0L, 2);
	    Fseek64(DataFp, 0L, SEEK_END);
	    DataFileSize = Ftell64(DataFp);
	  } else {
	    DataFileSize = record.GetRecordEnd() -
	      record.GetRecordStart() + 1;
	  }
	  
	  // BUGFIX #19 (docs/BUG_CATALOG.md#srcindexcxx): if a file came twice in
	  // a row, nothing in the files after it could be found. Go on as if it
	  // were another file.
	  if (!DataFileName.Equals(OldDataFileName) ||
	      record.GetRecordStart() <= LastStart) {
	    // New document file, so update global pointers
	    if (MemoryDataLength > 0 && NextInFile >= 0) {
	      Breaks.push_back(LastEnd);
	      NextInFile = -1;
	    }

	    /*
	      if (MemoryDataLength) {	// <<<-------------
	      MemoryDataLength++;	// <<<-------------
	      }
	      */
	    Parent->IndexingStatus(IndexingStatusParsingDocument,
				   &DataFileName, 0);
	    TrueGlobalStart = Parent->GetMainMdt()->GetNextGlobal();
	    //	    fseek(DataFp, 0, 2);
	    Fseek64(DataFp, 0L, SEEK_END);
	    TrueGlobalEnd = TrueGlobalStart + Ftell64(DataFp) - 1;
	    
	  }
	  
	  // BUGFIX #8 (docs/BUG_CATALOG.md#srcindexcxx): a record that did
	  // not fit used to end the run here, perhaps hours into it, and
	  // leave a database that could not be opened. Make room instead.
	  if ( DataFileSize >= DataMemorySize ) {
	    if (MemoryDataLength > 0) {
	      // Write out what is loaded, then come back to this record.
	      Break = GDT_TRUE;
	      break;
	    }
	    if (DataFileSize >= MAXINDEXMEMORY) {
	      // Offsets within the buffer are INTs.
	      fprintf(stderr,"The document record in ");
	      DataFileName.Print(stderr);
	      fprintf(stderr," is too large to index (2 GB or more).\n");
	      EXIT_ERROR;
	    }
	    DataMemorySize = (UINT4)DataFileSize + 1;
	    IndexMemorySize = (UINT4)(DataMemorySize / 3);
	    delete [] MemoryIndex;
	    delete [] MemoryData;
	    MemoryIndex = new GPTYPE[IndexMemorySize+1];
	    MemoryData = new CHR[DataMemorySize];
	    MemoryData[0] = '\0';
	    printf("   Using %u MB of indexing memory, for a large record\n",
		   (unsigned)(DataMemorySize / (1024*1024) + 1));
	  }
	  
	  if ( (DataFileSize + MemoryDataLength) >= DataMemorySize ) {
	    Break = GDT_TRUE;
	    break;
	  }
	  //	  fseek(DataFp, record.GetRecordStart(), 0); // core dump
	  Fseek64(DataFp, (FOFF)record.GetRecordStart(), SEEK_SET); // core dump

#ifdef DEBUG
	  cout << "Reading " << DataFileSize << " bytes into MemoryData array";
	  cout << " (length=" << strlen(MemoryData);
	  cout << "), at offset " << MemoryDataLength << endl;
#endif

	  if (fread(MemoryData + MemoryDataLength, 1, DataFileSize,
		    DataFp) != (size_t)DataFileSize) {
	    perror(DataFileName);
	    EXIT_ERROR;
	  }
	  CHR After[StringCompLength + 1];
	  INT AfterLength = (INT)fread(After, 1, StringCompLength, DataFp);
	  if (AccentsAreFolded && !IsAscii(After, AfterLength)) {
	    const FOFF Behind = (FOFF)(record.GetRecordStart() + DataFileSize);
	    const std::string Key = FoldedKey([&](CHR* Text, const INT Bytes) {
	      Fseek64(DataFp, Behind, SEEK_SET);
	      return (INT)fread(Text, 1, Bytes, DataFp); });
	    AfterLength = (INT)Key.size();
	    memcpy(After, Key.data(), Key.size());
	  }
	  KeepText(record, MemoryData + MemoryDataLength, (INT)DataFileSize);
	  // BUGFIX #20 (docs/BUG_CATALOG.md#srcindexcxx): a dash or a curly
	  // quote in UTF-8 was part of the word next to it.
	  if (MarksAreBlank) {
	    BlankMarks(MemoryData + MemoryDataLength, DataFileSize,
		       AccentsAreFolded);
	    BlankMarks(After, AfterLength);
	  }
	  InFile.assign(MemoryData + MemoryDataLength, DataFileSize);
#if 0   
	  for (p = MemoryData + MemoryDataLength;
	       p < (MemoryData + MemoryDataLength + DataFileSize); p++) {
	    *p = tolower(*p);
	    //	    if (!isalnum(*p)) {
	    if (!IsAlnum(*p)) {
	      *p = ' ';
	    }
	  }
	  *p = '\0';			// Add a NULL to terminate the record
#else
	  Parent->ReplaceWithSpace(&record, 
				   MemoryData + MemoryDataLength, 
				   DataFileSize);
#endif
#ifdef VERBOSE
	  printf("   ...Parsing fields\n");
#endif
         
	  Parent->ParseFields(&record);
	  GPTYPE nRecordStart,nRecordEnd;

	  record.GetDocumentType(&s);
	  mdtrec.SetDocumentType(s);
	  record.GetPathName(&s);
	  mdtrec.SetPathName(s);
	  record.GetFileName(&s);
	  mdtrec.SetFileName(s);
	  nRecordStart = record.GetRecordStart();
	  nRecordEnd = record.GetRecordEnd();
	  mdtrec.SetLocalRecordStart(nRecordStart);

	  if ( (nRecordStart == 0) &&
	      (nRecordEnd == 0) ) {
	    mdtrec.SetLocalRecordEnd(DataFileSize - 1);
	  } else {
	    mdtrec.SetLocalRecordEnd(nRecordEnd);
	  }
	  
	  mdtrec.SetGlobalFileStart(TrueGlobalStart);
	  mdtrec.SetGlobalFileEnd(TrueGlobalEnd);
	  
	  record.GetKey(&s);
	  // Something that needs to be added somewhere:
	  // If record already contains a user-defined key,
	  // we need to make sure that it is unique!
	  if (s == "") {
	    snprintf(TempBuffer, sizeof(TempBuffer), GPFMT,
		    GPARG(mdtrec.GetGlobalFileStart()
		    + mdtrec.GetLocalRecordStart()));
	    s = TempBuffer;
	    Parent->GetMainMdt()->GetUniqueKey(&s);
	  }
	  mdtrec.SetKey(s);
	  Parent->IndexingStatus(IndexingStatusKeySet,
				 &s, 0);
	  

#ifdef DEBUG
	  STRING XXX;
	  mdtrec.GetKey(&XXX);
	  cout << "MDTrec key=" << XXX;
	  cout << endl;
	  cout << "MDTrec LocalRecordStart=" << mdtrec.GetLocalRecordStart();
	  cout << endl;
	  cout << "MDTrec LocalRecordEnd=" << mdtrec.GetLocalRecordEnd() ;
	  cout << endl;
	  cout << "MDTrec GlobalFileStart=" << mdtrec.GetGlobalFileStart();
	  cout << endl;
	  cout << "MDTrec GlobalFileEnd=" << mdtrec.GetGlobalFileEnd() ;
	  cout << endl;
#endif				/* DEBUG */
	  Parent->GetMainMdt()->AddEntry(mdtrec);
	  OldDataFileName = DataFileName;
	  LastStart = record.GetRecordStart();
	  CurrentRecord++;
	  
	  //#ifdef VERBOSE
	  //	  printf("   ...Parsing fields\n");
	  //#endif
	  //       	  Parent->ParseFields(&record);

       	  record.GetDocumentType(&Doctype); 

	  // BuildGpList has to be called after parsefields!
	  GpListSize = BuildGpList(Doctype, record,
				   MemoryDataLength,
				   MemoryData,
				   MemoryDataLength + DataFileSize,
				   MemoryIndex + MemoryIndexLength,
				   IndexMemorySize - MemoryIndexLength);
	  // BUGFIX #18 (docs/BUG_CATALOG.md#srcindexcxx): this ended the pass, but
	  // the record was in the document table already, so none of its words
	  // could be found. Make room and look again.
	  while (GpListSize == -1) {
	    if (IndexMemorySize >= MAXINDEXMEMORY / 2) {
	      fprintf(stderr,"The document record in ");
	      DataFileName.Print(stderr);
	      fprintf(stderr," has too many words to index.\n");
	      EXIT_ERROR;
	    }
	    IndexMemorySize = 2*IndexMemorySize + 1024;
	    GPTYPE *Larger = new GPTYPE[IndexMemorySize+1];
	    memcpy(Larger, MemoryIndex, MemoryIndexLength*sizeof(GPTYPE));
	    delete [] MemoryIndex;
	    MemoryIndex = Larger;
	    GpListSize = BuildGpList(Doctype, record,
				     MemoryDataLength,
				     MemoryData,
				     MemoryDataLength + DataFileSize,
				     MemoryIndex + MemoryIndexLength,
				     IndexMemorySize - MemoryIndexLength);
	  }

	  {
	    TEXTPLACE Place;
	    Place.Start = MemoryDataLength;
	    Place.Shift = mdtrec.GetGlobalFileStart() +
	      mdtrec.GetLocalRecordStart() - MemoryDataLength;
	    if (Places.empty() || Places.back().Shift != Place.Shift)
	      Places.push_back(Place);
	  }

	  WordCount += GpListSize;
	  GpListSize = AddText(record, mdtrec.GetGlobalFileStart() +
			       mdtrec.GetLocalRecordStart(),
			       MemoryData + MemoryDataLength,
			       (INT)DataFileSize,
			       MemoryIndex + MemoryIndexLength, GpListSize,
			       MemoryDataLength);

	  // BUGFIX #24 (docs/BUG_CATALOG.md#srcindexcxx): the words were sorted by
	  // the text without what the document type takes out, such as the codes
	  // of subfields. A search reads the file, where that still is. So sort
	  // by the text in the file.
	  if (GpListSize > 0) {
	    const CHARTABLE& Chars = CharTable();
	    for (size_t c = 0; c < InFile.size(); c++)
	      MemoryData[(size_t)MemoryDataLength + c] =
		(CHR)Chars.Clean[(UCHR)InFile[c]];
	  }

	  if (NextInFile >= 0 && NextInFile != (FOFF)record.GetRecordStart())
	    Breaks.push_back(LastEnd);
	  if (AccentsAreFolded &&
	      !IsAscii(MemoryData + MemoryDataLength, DataFileSize))
	    MemoryDataLength += FoldRecord((INT)DataFileSize,
					   MemoryIndex + MemoryIndexLength,
					   GpListSize, &DataMemorySize, &Places);
	  else
	    MemoryDataLength += DataFileSize;
	  NextInFile = (FOFF)(record.GetRecordStart() + DataFileSize);
	  LastEnd.End = MemoryDataLength;
	  LastEnd.SetAfter(After, AfterLength);
	  //	  MemoryDataLength += DataFileSize+1;
	  
	  MemoryIndexLength += GpListSize;

#ifdef VERBOSE
	  printf("   ...Writing field data\n");
#endif
	  
	  WriteFieldData(record, mdtrec.GetGlobalFileStart() +
			 mdtrec.GetLocalRecordStart());
	}
	if (Break) {
	  break;
	}
      }
    } while (RecordFlag == "#");
    if (Error == 0) {
      Parent->IndexingStatus(IndexingStatusIndexing, 0, WordCount);
      MemoryData[MemoryDataLength] = '\0';
      if (NextInFile >= 0)
	Breaks.push_back(LastEnd);
      SortWordIndex(MemoryIndex, MemoryIndexLength, MemoryData, Breaks);
    //  Parent->IndexingStatus(IndexingStatusMerging, 0, 0);
      // Records can have text between them that is not indexed, such as the
      // commas in a list in JSON.
      if (Places.size() == 1) {
	OldGlobalStart = Places[0].Shift;
      } else if (Places.size() > 1) {
	for (INT i = 0; i < MemoryIndexLength; i++) {
	  std::vector<TEXTPLACE>::const_iterator Place =
	    std::upper_bound(Places.begin(), Places.end(), MemoryIndex[i],
			     [](const GPTYPE Gp, const TEXTPLACE& Next) {
			       return Gp < Next.Start; });
	  MemoryIndex[i] += (Place - 1)->Shift;
	}
	OldGlobalStart = 0;
      }
      FlushIndexFiles(MemoryData, MemoryDataLength, MemoryIndex,
		 MemoryIndexLength, OldGlobalStart);

    }
    FirstRecord = CurrentRecord;
  } while (RecordFlag == "#");

  if (DataFp) {
    fclose(DataFp);
  }
  //  DumpIndex(0);
  
  delete [] MemoryData;
  delete [] MemoryIndex;
  
  // The field files must be complete on disk before they are read back.
  CloseFieldFiles();

  // Now that we're done with the main index we need to sort the numeric
  // field tables.
  SortNumericFieldData();

  // now, do our *experimental* merge

  {
    FILE *fy=nullptr;
    STRING CheckName;
    Parent->ComposeDbFn(&CheckName, ".num");
  
    fy=Parent->ffopen(CheckName,"w");
    fprintf(fy,"%d\n",IndexNum);
    Parent->ffclose(fy);

    CHR *oldpath,*newpath;
    struct stat info;
    if (IndexNum == 1) {
      // Rename the index file if there was only one chunk
      Parent->ComposeDbFn(&CheckName, ".inx");
      newpath = CheckName.NewCString();
      CheckName.Cat(".1");
      oldpath = CheckName.NewCString();
      rename(oldpath,newpath);
      delete [] oldpath;
      delete [] newpath;
    } else if (IndexNum > 1) {
      // And if we're appending, we may need to rename *.inx to *.inx.1
      Parent->ComposeDbFn(&CheckName, ".inx");
      oldpath = CheckName.NewCString();
      if (stat(oldpath, &info) ==0) {
	CheckName.Cat(".1");
	newpath = CheckName.NewCString();
	rename(oldpath,newpath);
	delete [] newpath;
      }
      delete [] oldpath;
    }

  }
  if(MergeStatus==GDT_TRUE)
    MergeIndexFiles(Parent->GetIndexingMemory());
  
}


// The name of index part Number, counted from 1.
STRING
INDEX::PartName(const INT Number) const
{
  CHR Tmp[32];
  STRING Name = IndexFileName;
  snprintf(Tmp, sizeof(Tmp), ".%d", Number);
  Name.Cat(Tmp);
  return Name;
}


// The number of index parts according to the .num file, or 0.
INT
INDEX::ReadPartCount() const
{
  STRING CheckName;
  CHR Tmp[256];
  INT Count = 0;
  Parent->ComposeDbFn(&CheckName, ".num");
  FILE *fa = fopen(CheckName, "r");
  if (fa) {
    if (fgets(Tmp, sizeof(Tmp), fa))
      Count = atoi(Tmp);
    fclose(fa);
  }
  return Count;
}


// Merges index parts First to Last into one file, OutName, which replaces
// them; Memory is in bytes. The parts are deleted only after the new file
// is complete, so a merge that fails leaves the database as it was.
GDT_BOOLEAN
INDEX::MergeParts(const INT First, const INT Last, const STRING& OutName,
		  const INT Memory)
{
  const INT Count = Last - First + 1;
  FILEMAP Map(Parent);
  std::vector<MERGEUNIT> Units(Count);
  std::vector<INT> Heap;	// the units that have entries left
  const SIZE_T Limit =
    std::max((SIZE_T)256,
	     (SIZE_T)std::max(Memory, 0) / Count / MERGEUNIT::EntrySize);

  STRING TmpName = IndexFileName;
  TmpName.Cat(".tmp");
  FILE *Out = fopen(TmpName, "wb");
  if (!Out) {
    perror(TmpName);
    return GDT_FALSE;
  }

  // Smallest text on top, and the earliest part first where they are equal.
  auto After = [&Units](const INT a, const INT b) {
    const INT d = strcmp(Units[a].GetKey(), Units[b].GetKey());
    return d != 0 ? d > 0 : a > b;
  };
  GDT_BOOLEAN Good = GDT_TRUE;
  INT i;
  for (i=0; i<Count && Good; i++) {
    Units[i].SetLoadLimit(Limit);
    Units[i].SetBlankMarks(MarksAreBlank);
    Units[i].SetFoldAccents(AccentsAreFolded);
    Good = Units[i].Initialize(PartName(First + i), Parent, &Map);
    if (Good && !Units[i].Empty())
      Heap.push_back(i);
  }
  if (Good)
    std::make_heap(Heap.begin(), Heap.end(), After);
  while (Good && Heap.size() > 1) {
    std::pop_heap(Heap.begin(), Heap.end(), After);
    MERGEUNIT& Unit = Units[Heap.back()];
    GPTYPE Gp = Unit.GetGp();
    Good = Parent->GpFwrite(&Gp, 1, sizeof(GPTYPE), Out) == sizeof(GPTYPE) &&
      Unit.Next() ? GDT_TRUE : GDT_FALSE;
    if (Good) {
      if (Unit.Empty())
	Heap.pop_back();
      else
	std::push_heap(Heap.begin(), Heap.end(), After);
    }
  }
  if (Good && !Heap.empty())
    Good = Units[Heap[0]].CopyRest(Out);
  if (fclose(Out) != 0) {
    perror(TmpName);
    Good = GDT_FALSE;
  }
  if (!Good) {
    fprintf(stderr, "The index parts were not merged.\n");
    StrUnlink(TmpName);
    return GDT_FALSE;
  }

  for (i=First; i<=Last; i++)
    StrUnlink(PartName(i));
#if defined(_MSDOS) || defined(_WIN32)
  StrUnlink(OutName);		// rename() does not replace a file there
#endif
  if (rename(TmpName, OutName) != 0) {
    perror(OutName);
    return GDT_FALSE;
  }
  return GDT_TRUE;
}


// Merges all index parts into one, IndexFileName. MemMB is in bytes.
void
INDEX::MergeIndexFiles(INT MemMB)
{
  const INT Count = ReadPartCount();
  // BUGFIX #9 (docs/BUG_CATALOG.md#srcindexcxx): one part already has its
  // final name. It used to be opened for writing, which emptied it, and
  // then the program crashed because there was no part 1 to read.
  if (Count < 2)
    return;
  if (MergeParts(1, Count, IndexFileName, MemMB)) {
    // Without a .num file there is one part.
    STRING CheckName;
    Parent->ComposeDbFn(&CheckName, ".num");
    StrUnlink(CheckName);
  }
}


void 
INDEX::FlushIndexFiles(CHR *MemoryData, INT MemoryDataLength,
			    GPTYPE *NewMemoryIndex, INT MemoryIndexLength,
			    GPTYPE GlobalStart) 
{
  // Open index file
  // in this new implementation, we will never do an in-line merge
  
  STRING TmpIndexFileName=IndexFileName;
  CHR Tmp[256];
  IndexNum++;
  snprintf(Tmp, sizeof(Tmp), ".%d",IndexNum);
  TmpIndexFileName.Cat(Tmp); // get the section file name
  
  //  PFILE fp = Parent->ffopen(TmpIndexFileName, "rb");
  PFILE fp=nullptr;
  
  INT i;
  fp = Parent->ffopen(TmpIndexFileName, "wb");
  if (!fp) {
    perror(TmpIndexFileName);
    EXIT_ERROR;
  }
  // Dump out index
#ifdef VERBOSE
  printf("Adding GlobalStart %d\n", GlobalStart);
#endif
  for(i=0; i<MemoryIndexLength; i++){
    //  cout << NewMemoryIndex[i]<<" + "<<GlobalStart<<" = ";
    NewMemoryIndex[i]+=GlobalStart;
    //  cout << NewMemoryIndex[i]<<endl;
  }
  Parent->GpFwrite(NewMemoryIndex, 1, MemoryIndexLength*sizeof(GPTYPE), fp);
  Parent->ffclose(fp);
  
}


PFILE 
INDEX::GetFilePointer(const GPTYPE gp) const {
  INT x = Parent->GetMainMdt()->LookupByGp(gp);
  if (x) {
    STRING FileName;
    PFILE fp=nullptr;
    MDTREC Mdtrec;
    Parent->GetMainMdt()->GetEntry(x, &Mdtrec);
    Mdtrec.GetFullFileName(&FileName);
    if (FileName.GetLength() > 0) {
      fp = Parent->ffopen(FileName, "rb");
      if (!fp) {
	perror(FileName);
	EXIT_ERROR;
      }
    } else {
      EXIT_ERROR;
    }

    //    fseek(fp, gp - Mdtrec.GetGlobalFileStart(), 0);
    Fseek64(fp, (FOFF)(gp - Mdtrec.GetGlobalFileStart()), SEEK_SET);
    return fp;
  } else {
    return 0;
  }
}


// The stop words by hash value. Every word of every document is looked up,
// and a binary search took 9 string comparisons each time.
struct STOPHASH {
  enum { Size = 1024 };
  std::vector<std::string> Words;
  INT4 First[Size];		// index in Words, or -1
  std::vector<INT4> Next;	// the next one with the same hash, or -1
  INT4 MaxLength;

  /// The place of a word in the table. "
  ///
  /// 0x20" makes capital and small letters hash alike.
  static INT Hash(const CHR* Word, const INT Len) {
    const UINT4 a = (UCHR)Word[0] | 0x20;
    const UINT4 b = (UCHR)Word[Len/2] | 0x20;
    const UINT4 c = (UCHR)Word[Len-1] | 0x20;
    return (INT)((a*37 + b*101 + c*7 + (UINT4)Len*211) % Size);
  }

  /// Languages is as INDEX::SetLanguage() wants it. With FoldAccents, the
  /// words without their accents are common too.
  explicit STOPHASH(const std::string& Languages,
		    const GDT_BOOLEAN FoldAccents) : MaxLength(0) {
    std::istringstream Codes(Languages);
    std::string Code, Word;
    for (char c = '0'; c <= '9'; c++) Words.push_back(std::string(1, c));
    for (char c = 'a'; c <= 'z'; c++) Words.push_back(std::string(1, c));
    while (std::getline(Codes, Code, ',')) {
      if (Code == "en")
	Words.insert(Words.end(), stoplist, stoplist + StopWordSize);
      for (const auto& Language : LanguageWords) {
	std::istringstream List(Code == Language.Code ? Language.Words : "");
	while (List >> Word) {
	  Words.push_back(Word);
	  if (FoldAccents && !IsAscii(Word.data(), Word.size())) {
	    std::string Folded;
	    FoldLetters(Word.data(), Word.size(), &Folded);
	    Words.push_back(Folded);
	  }
	}
      }
    }
    std::fill(First, First + Size, -1);
    Next.resize(Words.size());
    for (size_t x = 0; x < Words.size(); x++) {
      const INT Length = (INT)Words[x].size();
      MaxLength = std::max(MaxLength, (INT4)Length);
      const INT h = Hash((const CHR*)Words[x].c_str(), Length);
      Next[x] = First[h];
      First[h] = (INT4)x;
    }
  }
};


/// The table with the common words of English, which is made once.
static const STOPHASH& EnglishStopWords() {
  static const STOPHASH Stop("en", GDT_FALSE);
  return Stop;
}


// TRUE for one or more codes of languages that Isearch has a list of common
// words for, such as "en" or "de,fr,it,rm".
GDT_BOOLEAN
INDEX::IsLanguage(const STRING& Languages) {
  std::istringstream Codes((const char*)Languages);
  std::string Code;
  INT Count = 0;
  while (std::getline(Codes, Code, ',')) {
    bool Known = (Code == "en");
    for (const auto& Language : LanguageWords)
      Known = Known || (Code == Language.Code);
    if (!Known)
      return GDT_FALSE;
    Count++;
  }
  return (Count > 0) ? GDT_TRUE : GDT_FALSE;
}


GDT_BOOLEAN
INDEX::SetLanguage(const STRING& Languages, const GDT_BOOLEAN FoldAccents) {
  if (!IsLanguage(Languages))
    return GDT_FALSE;
  StopWords = std::make_shared<const STOPHASH>((const char*)Languages,
					       FoldAccents);
  return GDT_TRUE;
}


// The word in UTF-8, with the capitals of ISO 8859-1 as small letters.
static std::string
SmallLetters(const CHR* Word, const INT Length) {
  std::string Result;
  for (INT x = 0; x < Length; ) {
    const INT Bytes = Utf8Length(Word + x, (size_t)(Length - x));
    UINT4 Character = (UCHR)Word[x];
    if (Bytes == 0)
      Character = Windows1252((UCHR)Word[x]);
    else if (Bytes == 2)
      Character = ((Character & 0x1F) << 6) | ((UCHR)Word[x+1] & 0x3F);
    if (Bytes > 2)
      Result.append(Word + x, (size_t)Bytes);
    else
      AppendUtf8(Character >= 0xC0 && Character <= 0xDE && Character != 0xD7
		 ? Character + 0x20 : Character, &Result);
    x += std::max(Bytes, 1);
  }
  return Result;
}


// Looks up the alphanumeric word starting at WordStart (at most
// WordMaximum bytes) in the lists of the database's languages (see sw.hxx,
// language.hxx and SetLanguage()),
// case-insensitively. Returns 1 if it's a stop
// word, 0 otherwise. Called via IDB::IsStopWord() -> MainIndex-
// >IsStopWord() from every DOCTYPE parser during real indexing.
INT
INDEX::IsStopWord(CHR *WordStart, INT WordMaximum) const {
  // BUGFIX #7: this unconditionally `return 0`'d before the real
  // lookup below ever ran ("added for testing" -- a debug shortcut
  // that was never removed), so IDB::IsStopWord() -- and therefore
  // every DOCTYPE parser that calls Db->IsStopWord() while indexing
  // (doctype.cxx, usmarc.cxx, taglist.cxx) -- silently treated every
  // word as NOT a stop word. Stop-word filtering was completely
  // disabled for any real index built through IDB. See
  // docs/BUG_CATALOG.md#srcindexcxx.
  const STOPHASH& Stop = StopWords ? *StopWords : EnglishStopWords();
  const CHARTABLE& Chars = CharTable();
  INT WordLength = 0;
  // Most words are longer than any stop word: no need to find their end.
  while ( (WordLength < WordMaximum) &&
	 (Chars.Alnum[(UCHR)WordStart[WordLength]]) ) {
    if (++WordLength > Stop.MaxLength)
      return 0;
  }
  if (WordLength == 0)
    return 0;
  // BUGFIX #22 (docs/BUG_CATALOG.md#srcindexcxx): the lists are UTF-8 with
  // small letters, so that accented words in capitals or in ISO 8859-1 were
  // not found there.
  std::string Small;
  if (!IsAscii(WordStart, WordLength)) {
    Small = SmallLetters(WordStart, WordLength);
    WordStart = &Small[0];
    WordLength = (INT)Small.size();
  }
  INT x;
  for (x = Stop.First[STOPHASH::Hash(WordStart, WordLength)]; x >= 0;
       x = Stop.Next[x]) {
    if ((INT)Stop.Words[x].size() == WordLength &&
	StrNCaseCmp(WordStart, (const CHR*)Stop.Words[x].c_str(), WordLength) == 0)
      return 1;
  }
  return 0;
}

// True if Term, a word or a phrase, has nothing in it that is indexed: only
// stop words and punctuation. "the*" is not such a term, since it stands for
// "theory" too.
GDT_BOOLEAN
INDEX::IsTooCommon(const STRING& Term) const {
  const CHARTABLE& Chars = CharTable();
  CHR *Text = Term.NewCString();
  const INT Length = Term.GetLength();
  if (MarksAreBlank)
    BlankMarks(Text, Length);
  GDT_BOOLEAN Common = (Length > 0);
  INT x = 0;
  // FTSINDEX makes one term of "a near/5 b", with the 5 in front.
  if (Length > 0 && Text[0] == '\002')
    while (x < Length && Text[x] != '\001')
      x++;
  while (Common && x < Length) {
    if (!Chars.Alnum[(UCHR)Text[x]]) {
      // "a*" is about other words than "a".
      if (Text[x] == '*' && (x + 1 == Length || Text[x+1] == '\001'))
	Common = GDT_FALSE;
      x++;
      continue;
    }
    if (!IsStopWord(Text + x, Length - x))
      Common = GDT_FALSE;
    while (x < Length && Chars.Alnum[(UCHR)Text[x]])
      x++;
  }
  delete [] Text;
  return Common;
}


GPTYPE 
INDEX::BuildGpList(
			  //@ManMemo: The associated doctype (for calling ParseWords())
			  const STRING& Doctype,
			  //@ManMemo: The document, whose fields are known already.
			  const RECORD& Record,
			  //@ManMemo: Index offset into the text buffer where the document starts.
			  INT StartingPosition,
			  //@ManMemo: Pointer to beginning of big text buffer.
			  CHR *MemoryData,
			  //@ManMemo: Length of big text buffer.
			  INT MemoryDataLength,
			  //@ManMemo Pointer to beginning of remaining GP index list buffer.
			  GPTYPE *MemoryIndex,
			  //@ManMemo: Length of GP index list buffer remaining.
			  INT MemoryIndexLength
			  ) 
{
  // Convert parameters to what ParseWords() wants
  const GPTYPE Found = Parent->ParseWords(Doctype,
					  MemoryData + StartingPosition,
					  MemoryDataLength - StartingPosition,
					  StartingPosition, MemoryIndex,
					  MemoryIndexLength);
  if (Found == (GPTYPE)-1)
    return Found;

  // BUGFIX #25 (docs/BUG_CATALOG.md#srcindexcxx): the common words were left
  // out of attributes too, such as the 3 of <Volume Number="3">.
  const CHARTABLE& Chars = CharTable();
  const DFT& Dft = Record.DftRef();
  std::vector<GPTYPE> Common;
  for (INT x = 1; x <= Dft.GetTotalEntries(); x++) {
    if (!CountsEveryWord(Dft.EntryRef(x).FieldNameRef()))
      continue;
    std::vector<FC> Places;
    Dft.EntryRef(x).FctRef().GetAll(&Places);
    for (FC& Place : Places) {
      const GPTYPE End = std::min((GPTYPE)MemoryDataLength,
	(GPTYPE)StartingPosition + Place.GetFieldEnd() + 1);
      GPTYPE At = (GPTYPE)StartingPosition + Place.GetFieldStart();
      while (At < End) {
	const GPTYPE Word = At;
	while (At < End && Chars.Alnum[(UCHR)MemoryData[At]])
	  At++;
	if (At == Word)
	  At++;
	else if (IsStopWord(MemoryData + Word, (INT)(MemoryDataLength - Word)))
	  Common.push_back(Word);
      }
    }
  }
  if (Common.empty())
    return Found;
  // The same attribute can be in several fields.
  std::sort(Common.begin(), Common.end());
  Common.erase(std::unique(Common.begin(), Common.end()), Common.end());
  if (Found + Common.size() > (GPTYPE)MemoryIndexLength)
    return (GPTYPE)-1;
  std::copy(Common.begin(), Common.end(), MemoryIndex + Found);
  std::inplace_merge(MemoryIndex, MemoryIndex + Found,
		     MemoryIndex + Found + Common.size());
  return Found + Common.size();
}


GDT_BOOLEAN
INDEX::CountsEveryWord(const STRING& FieldName) {
  return FieldName.Search('@') > 0 ? GDT_TRUE : GDT_FALSE;
}


// Sorts global pointers in increasing order. A broad search has tens of
// millions of them. Large lists are sorted by 11 bits at a time, from the
// lowest, leaving out the bits that are the same in all of them.
void
SortGps(GPTYPE* List, const SIZE_T Count)
{
  const INT Bits = 11;
  const SIZE_T Buckets = (SIZE_T)1 << Bits;
  if (Count < 4*Buckets) {
    std::sort(List, List + Count);
    return;
  }
  GPTYPE AnySet = 0, AllSet = ~(GPTYPE)0;
  SIZE_T i;
  for (i=0; i<Count; i++) {
    AnySet |= List[i];
    AllSet &= List[i];
  }
  const GPTYPE Varies = AnySet ^ AllSet;
  std::unique_ptr<GPTYPE[]> Temp(new GPTYPE[Count]);
  GPTYPE *From = List, *To = Temp.get();
  for (INT Shift=0; Shift < (INT)(sizeof(GPTYPE)*8); Shift += Bits) {
    if (((Varies >> Shift) & (Buckets-1)) == 0)
      continue;
    SIZE_T Next[(SIZE_T)1 << Bits] = {0};
    for (i=0; i<Count; i++)
      Next[(From[i] >> Shift) & (Buckets-1)]++;
    SIZE_T Sum = 0;
    for (i=0; i<Buckets; i++) {
      const SIZE_T n = Next[i];
      Next[i] = Sum;
      Sum += n;
    }
    for (i=0; i<Count; i++)
      To[Next[(From[i] >> Shift) & (Buckets-1)]++] = From[i];
    std::swap(From, To);
  }
  if (From != List)
    memcpy(List, From, Count * sizeof(GPTYPE));
}


// Reads entry X, a (GpStart,GpEnd) pair, of a field's table.
void
INDEX::ReadGpPair(FILE *Fp, const GPSIGNED X, GPTYPE* GpS, GPTYPE* GpE) const
{
  GPTYPE Pair[2] = {0, 0};
  Fseek64(Fp, (FOFF)(X * (GPSIGNED)sizeof(Pair)), SEEK_SET);
  Parent->GpFread(Pair, sizeof(GPTYPE), 2, Fp);
  *GpS = Pair[0];
  *GpE = Pair[1];
}


// Binary-searches Total (GpStart,GpEnd) pairs read directly from Fp to
// test whether HitGp falls inside one of them, i.e. whether a term hit
// at HitGp lies within this field's occurrences. Uncached counterpart
// of ValidateInField(), used when Disk mode is forced.
GDT_BOOLEAN
INDEX::DiskValidateInField(const GPTYPE HitGp,
			   FILE *Fp, GPSIGNED Total)
{
  
  if (Total <= 0)
    return GDT_FALSE;	// the field table is empty

  GPSIGNED Low = 0;
  GPSIGNED High = Total - 1;
  GPSIGNED X = High / 2;
  GPSIGNED OX;
  GPTYPE GpS, GpE;
  do {
    OX = X;
    ReadGpPair(Fp, X, &GpS, &GpE);
    if ( (HitGp >= GpS) && (HitGp <= GpE) ) {
      return GDT_TRUE;
    }
    
    if (HitGp < GpS) {
      High = X;
    } else {
      Low = X + 1;
    }
    
    X = (Low + High) / 2;
    if (X < 0) {
      X = 0;
    } else {
      if (X >= Total) {
	X = Total - 1;
      }
    }
  } while (X != OX);
  
  return GDT_FALSE;
}


// JMF
// Same binary search as DiskValidateInField(), but backed by a sliding
// in-memory window (Cache/CacheSize/CacheBase) of (GpStart,GpEnd) pairs
// instead of always hitting Fp: a hit outside the current window falls
// back to disk and, once this INDEX's Accesses member counter (see
// BUGFIX #3) exceeds 10, re-centers the cache on the window containing
// the hit. Disk forces the no-cache path outright.
//
// CacheBase is the entry the window starts at, and belongs to the caller.
// It used to be passed by value, so the window's new place was forgotten
// after each slide. Results were still right, because hits come in
// increasing order: an entry read from the wrong place was always past the
// hit, and that sent the search back to the start of the window, where the
// right entries were. But the next hit was then looked for outside the
// window again, and the window (800 KB) was read again every 12 hits.
GDT_BOOLEAN
INDEX::ValidateInField(const GPTYPE HitGp, FILE *Fp,
		       GPSIGNED Total, INT Disk, 
		       GPTYPE *Cache, INT CacheSize, 
		       GPSIGNED& CacheBase) 
{
  
  // Hit Gps increase.  So, when are over 5% out of the cache  
  // in the upper direction, load a new cache
  
  if (Total <= 0)
    return GDT_FALSE;	// the field table is empty

  GPSIGNED Low = 0;
  GPSIGNED High = Total - 1;
  GPSIGNED X = High / 2;
  GPSIGNED OX;
  GPTYPE GpS, GpE;
  INT Current=0,Pass=0;
  
  do {
    OX = X;
    
    if(Disk || X>=(CacheBase+CacheSize) || X<CacheBase ){
      
      ReadGpPair(Fp, X, &GpS, &GpE);
      Current=0;
      
    } else {
      GPSIGNED y=(X-CacheBase)*2;
      GpS=Cache[y];
      GpE=Cache[y+1];
      Current=1;
    }
    
    if ( (HitGp >= GpS) && (HitGp <= GpE) ) {
      if(Current==0) {
	++OutCache;
	if(Accesses>10) {
#ifdef DEBUG
	  printf("Slide Cache at X = %d\n",X);
#endif
	  CacheBase=X;
	  //	  fseek(Fp, X * sizeof(GPTYPE) * 2, 0);
	  Fseek64(Fp, (FOFF)(X * sizeof(GPTYPE) * 2), SEEK_SET);
	  Parent->GpFread(Cache,sizeof(GPTYPE)*2,CacheSize,Fp);
	  Accesses=0;
	} else
	  ++Accesses;
      } else
	++InCache;
      return GDT_TRUE;
    }
    
    if (HitGp < GpS) {
      High = X;
      
    } else {
      Low = X + 1;
    }
    
    X = (Low + High) / 2;
    
    if (X < 0) {
      X = 0;
    } else {
      if (X >= Total) {
	X = Total - 1;
      }
    }
  } while (X != OX);
  return GDT_FALSE;
}


PIRSET 
INDEX::RsetOr(const OPOBJ& Set1, const OPOBJ& Set2) const 
{
  return 0;
}


// The sorted word index has no "near": it kept no distances, and dropped the
// operator and both terms.
GDT_BOOLEAN
INDEX::PrepareQuery(OPSTACK* Stack, STRING* Error) const {
  OPSTACK Copy;
  Copy = *Stack;
  POPOBJ Op;
  GDT_BOOLEAN Ok = GDT_TRUE;
  while (Copy >> Op) {
    if (Op->GetOpType() == TypeOperator &&
	Op->GetOperatorType() == OperatorNear)
      Ok = GDT_FALSE;
    delete Op;
  }
  if (!Ok)
    *Error = "This database has no NEAR. Use AND, or a phrase in quotes, or "
      "index the documents again with -engine fts5.";
  return Ok;
}


// Evaluates a parsed SQUERY by walking its RPN OPSTACK: operand nodes
// are dispatched to the appropriate *Search() method for their term
// type (text/numeric/date/soundex) to produce an IRSET, and operator
// nodes combine two IRSETs (AND/OR/etc.) via OPOBJ::Operate(), until a
// single result IRSET remains.
PIRSET
INDEX::Search(const SQUERY& SearchQuery)
{
  // Flip OPSTACK upside-down to convert so we can
  // pop from it in RPN order.
  OPSTACK Stack;
  SearchQuery.GetOpstack(&Stack);
  Stack.Reverse();
  STRING Error;
  if (!PrepareQuery(&Stack, &Error)) {
    // Programs ask VIDB::CheckQuery() first and do not get here.
    fprintf(stderr, "ERROR: %s\n", (const char*)Error);
    return new IRSET(Parent);
  }
  // Pop OPOBJs, converting OPERANDs to result sets, and
  // executing OPERATORs
  OPSTACK TempStack;
  POPOBJ OpPtr;
  PIRSET NewIrset;
  INT Relation,Structure;
  ATTRLIST Attrlist;
  STRING Term, FieldName, S, FieldType, spTerm;
  INT TermWeight;
  POPOBJ Op1, Op2;

  MDT* pMDT;

  while (Stack >> OpPtr) {
    if (OpPtr->GetOpType() == TypeOperator) {
      TempStack >> Op1;
      TempStack >> Op2;
      // Words are missing, as in "Isearch -rpn patent or".
      if (!Op1) Op1 = new IRSET(Parent);
      if (!Op2) Op2 = new IRSET(Parent);
      // Everything on TempStack is a result set.
      const GDT_BOOLEAN Ignore1 = ((PIRSET)Op1)->IsIgnored();
      const GDT_BOOLEAN Ignore2 = ((PIRSET)Op2)->IsIgnored();
      if (OpPtr->GetOperatorType() == OperatorOr) {
	Op1->Or(*Op2);
	((PIRSET)Op1)->SetIgnored(Ignore1 && Ignore2);
	Stack << Op1;
      }
      if (OpPtr->GetOperatorType() == OperatorAnd) {
	// BUGFIX #14 (docs/BUG_CATALOG.md#srcindexcxx): "the" is in no
	// document as far as the index knows, so "the and patent" found
	// nothing. Leave such a word out.
	if (Ignore1) {
	  POPOBJ Swap = Op1;
	  Op1 = Op2;
	  Op2 = Swap;
	} else if (!Ignore2) {
	  Op1->And(*Op2);
	}
	Stack << Op1;
      }
      if (OpPtr->GetOperatorType() == OperatorAndNot) {
#ifdef MULTI
        // Ugly Hack:
        // If using the MULTI version of AndNot, we need to
        // swap the order of the objects, so use the stack for a second
        TempStack << Op1;
        TempStack << Op2;// Op1 = Op2 might work here, too
        TempStack >> Op1;
        TempStack >> Op2;
#endif
	Op1->AndNot(*Op2);
	// The mark of "the" in "patent andnot the" is not for the result.
	((PIRSET)Op1)->SetIgnored(GDT_FALSE);
	Stack << Op1;
      }
      // delete Op1;
      delete Op2;
      // BUGFIX #15 (docs/BUG_CATALOG.md#srcindexcxx): the operators and
      // terms of the query were never freed.
      delete OpPtr;
      continue;
    }
    if (OpPtr->GetOpType() == TypeOperand) {
      if (OpPtr->GetOperandType() == TypeRset) {
	TempStack << OpPtr;
      }
      if (OpPtr->GetOperandType() == TypeTerm) {
	OpPtr->GetTerm(&Term);
	spTerm = Term;
	spTerm.UpperCase();
	OpPtr->GetAttributes(&Attrlist);
 
	// check if the Local-Control-Identifier is enabled
        if (Attrlist.Lookup(GilsAttributeSet, ZdistUseAttr, 12)) {
	  // if so, treat the term as a key and return the document
          IRSET* NewIrset = new IRSET(Parent);
	  IRESULT Iresult;
	  SIZE_T N;
	  N = Parent->GetMainMdt()->LookupByKey(Term);
	  if (N > 0) {
	    Iresult.SetMdtIndex(Parent->GetMainMdt()->LookupByKey(Term));
	    Iresult.SetHitCount(1);
	    Iresult.SetScore(1);
	    Iresult.SetMdt(*(Parent->GetMainMdt()));
#ifdef DO_HIGHLIGHTING  
	    FCT Fct;
	    Iresult.SetHitTable(Fct);
#endif
	    NewIrset->AddEntry(Iresult, 1);
	  }
	  delete OpPtr;		// BUGFIX #15, as above
	  return NewIrset;
	}

	if (Attrlist.AttrGetRightTruncation()) {
	  Term += "*";
	}

	FieldName = "";            // Force it to initialize each time
	if (Attrlist.AttrGetFieldName(&S)) {
	  FieldName = S;
	} else {
	  FieldName = "";
	}

	FieldType = "text";        // Force it to initialize each time
	if (FieldName.GetLength() > 0) {
	  Parent->FieldTypes.GetValue(FieldName,&FieldType);
	  if(FieldType.GetLength() == 0) {
	    FieldType = "text";
	  }
	}
	
	// process for bounding rectangle
	GDT_BOOLEAN IsText = GDT_FALSE, Ignored = GDT_FALSE;
	NewIrset = nullptr;
	STRINGINDEX x;
	INT i,tmp;
	CHR TBuf[256];
	DOUBLE N,So,E,W;
	DOUBLE fKey;

	if(FieldType.CaseEquals("gpoly")) {
	  Term.GetCString(TBuf,256);
	  tmp=strlen(TBuf);
	  for(i=0; i<tmp; i++) {
	    if(TBuf[i]==',')
	      TBuf[i]=' ';
	  }
	  // Old term order
	  //	  sscanf(TBuf,"%lf %lf %lf %lf",&N,&So,&E,&W);

	  // Now expect canonical term order
	  sscanf(TBuf,"%lf %lf %lf %lf",&N,&W,&So,&E);
	  NewIrset=BoundingRectangle(N,So,W,E);
	  
	} else if(FieldType.CaseEquals("bounding")) {
	  Term.GetCString(TBuf,256);
	  tmp=strlen(TBuf);
	  for(i=0; i<tmp; i++) {
	    if(TBuf[i]==',')
	      TBuf[i]=' ';
	  }
	  // We require a different order for bounding box - two corners
 	  //	  sscanf(TBuf,"%lf %lf %lf %lf",&N,&W,&So,&E);
	  // New canonical order
	  sscanf(TBuf,"%lf %lf %lf %lf",&N,&W,&So,&E);
	  NewIrset=BoundingRectangle(N,So,W,E);
         
	} else if(FieldType.CaseEquals("date")) {
	  if(Attrlist.AttrGetRelation(&Relation)==GDT_FALSE)
	    Relation=3;
	  if(Attrlist.AttrGetStructure(&Structure)==GDT_FALSE)
	    Structure=5;
	  NewIrset=DoDateSearch(Term,FieldName,Relation,Structure);
	  
        } else if(FieldType.CaseEquals("num")) {
          if(Attrlist.AttrGetRelation(&Relation)==GDT_FALSE)
            Relation=3;
          Term.GetCString(TBuf,256);
          fKey=atof(TBuf);
          NewIrset=NumericSearch(fKey,FieldName,Relation);
          
        } else if(FieldType.CaseEquals("computed")) {
          if(Attrlist.AttrGetRelation(&Relation)==GDT_FALSE)
            Relation=3;
          Term.GetCString(TBuf,256);
          fKey=atof(TBuf);
          NewIrset=NumericSearch(fKey,FieldName,Relation);
          
	} else if(FieldType.CaseEquals("date-range")) {
	  if(Attrlist.AttrGetRelation(&Relation)==GDT_FALSE)
	    Relation=3;
	  if(Attrlist.AttrGetStructure(&Structure)==GDT_FALSE)
	    Structure=5;
	  NewIrset=DoDateSearch(Term,FieldName,Relation,Structure);
	  
	  //	} else if((x=Term.Search("RECT{"))>0 || FieldName=="BOUNDING"){
	} else if((x=spTerm.Search("RECT{"))>0 || FieldName=="BOUNDING"){
	  if(FieldName!="BOUNDING"){
	    x+=5;
	    Term.EraseBefore(x);
	    x=Term.Search('}');
	    if(x)
	      Term.EraseAfter(x-1);
	  }
	  Term.GetCString(TBuf,256);
	  tmp=strlen(TBuf);
	  for(i=0; i<tmp; i++) {
	    if (TBuf[i]==',')
	      TBuf[i]=' ';
	  }
	  sscanf(TBuf,"%lf %lf %lf %lf",&N,&So,&W,&E);
	  NewIrset=BoundingRectangle(N,So,W,E);
	} else {
	  IsText = GDT_TRUE;
	  if(Attrlist.GetValue(Bib1AttributeSet,2,&Relation)==GDT_FALSE)
	    Relation=3;
	  MarkForms(&Term, Attrlist);
	  Ignored = IsTooCommon(Term) && !CountsEveryWord(FieldName);
	  if (!Ignored)
	    NewIrset = TermSearch(Term, FieldName,Relation);
	}
	
	if (Attrlist.AttrGetTermWeight(&S)) {
	  TermWeight = S.GetInt();
	} else {
	  TermWeight = 1;
	}
	if (!NewIrset)
	  NewIrset = new IRSET(Parent);
	if (Ignored)
	  NewIrset->SetIgnored(GDT_TRUE);
	if (IsText)
	  ScoreTerm(NewIrset, TermWeight);
	else
	  NewIrset->ComputeScores(TermWeight);
	TempStack << NewIrset;
	//delete NewIrset;
	delete OpPtr;		// BUGFIX #15, as above
      }
    }
  }
  TempStack >> NewIrset;
  //  NewIrset->SortByScore();
  
  return NewIrset;
}


PIRSET 
INDEX::AndSearch(const SQUERY& SearchQuery) {
  // Convert all operators to ANDs
  OPSTACK Stack, TempStack, NewStack;
  POPOBJ OpPtr;
  SQUERY NewQuery;
  PIRSET TmpResult;
  SearchQuery.GetOpstack(&Stack);
  while (Stack >> OpPtr) {
    TempStack << *OpPtr;
    delete OpPtr;
  }
  while (TempStack >> OpPtr) {
    if (OpPtr->GetOpType() == TypeOperator &&
	OpPtr->GetOperatorType() != OperatorNear &&
	!((POPERATOR)OpPtr)->IsSynonym()) {
      OpPtr->SetOperatorType(OperatorAnd);
    }
    NewStack << *OpPtr;
    delete OpPtr;
  }
  NewQuery.SetOpstack(NewStack);
  TmpResult = Search(NewQuery);
  return(TmpResult);
}


// Looks up the MDT record containing Gp, opens its source file, and
// reads up to BufferLen bytes starting Offset bytes past Gp into
// Buffer, null-terminating at the actual byte count read (returned).
// If Offset != 0, the read is bounds-checked against the record's
// local start/end and returns 0 (no read) when out of range.
//private
INT
INDEX::GetIndirectBuffer(const GPTYPE Gp, CHR *Buffer,
			 const INT Offset,
			 const INT BufferLen) {
  // GetSpan() gives the numbers without the document's strings. The strings
  // are only needed when the hit is in another file than the last one.
  MDTSPAN Span;
  PFILE Fp=nullptr;
  INT x;
  FOFF FileOffset;

  // A file covers one unbroken range of positions. A position between two
  // that are known to be in the open file is in it too, and a binary search
  // of the index needs no more than that.
  if (Offset == 0 && SourceFile != 0 && Gp >= SourceLow && Gp <= SourceHigh) {
    x = ReadAt(SourceFp, Buffer, BufferLen, (FOFF)(Gp - SourceStart));
    Buffer[x] = '\0';
    return(x);
  }

  if (Parent->GetMainMdt()->GetSpan(Gp, &Span) == 0)
    return(0);
  if (Offset != 0) {
    GPTYPE FileStart = Span.GlobalFileStart;
    GPTYPE LocalGp = Gp - FileStart;
    LocalGp += Offset;
    // BUGFIX #13 (docs/BUG_CATALOG.md#srcindexcxx): was "<=", so a phrase
    // that starts with a stop word was not found at the start of a document.
    if (LocalGp < Span.LocalRecordStart || LocalGp > Span.LocalRecordEnd)
      return(0);
  }

  if (SourceFile != 0 && Span.File == SourceFile) {
    Fp = SourceFp;
    if (Gp < SourceLow) SourceLow = Gp;
    if (Gp > SourceHigh) SourceHigh = Gp;
  } else {
    MDTREC Mdtrec;
    STRING FileName;
    Parent->GetMainMdt()->GetEntry(Span.Index, &Mdtrec);
    Mdtrec.GetFullFileName(&FileName);

    // Make sure we get a file name
    if (FileName.GetLength() == 0) {
      RETURN_ZERO;
    }
    // And make sure the file actually can be opened for read. The last
    // file stays open (see SourceFp).
    if (SourceFp && FileName == SourceName) {
      Fp = SourceFp;
    } else {
      Fp = fopen(FileName, "rb");
      if (!Fp) {
        perror(FileName);
        RETURN_ZERO;
      }
      if (SourceFp) fclose(SourceFp);
      SourceFile = 0;
      SourceFp = Fp;
      SourceName = FileName;
    }
    SourceFile = Span.File;
    SourceStart = Span.GlobalFileStart;
    SourceLow = SourceHigh = Gp;
  }

  // Calculate it explicitly so I can see it when debugging
  FileOffset = (FOFF)(Gp - Span.GlobalFileStart) + Offset;
  x = ReadAt(Fp, Buffer, BufferLen, FileOffset);
  Buffer[x] = '\0';
  return(x);
}


GDT_BOOLEAN 
INDEX::GetIndirectBuffer(const GPTYPE Gp, CHR *Buffer,
			 const INT Offset) {
  INT x;
  x=GetIndirectBuffer(Gp,Buffer,Offset,StringCompLength);
  // BUGFIX #12 (docs/BUG_CATALOG.md#srcindexcxx): near the end of a file the
  // text is shorter, but the caller cleans and compares all of the buffer.
  // It compared what was left in it from another word.
  memset(Buffer+x, 0, StringCompLength+1-x);
  if (x>0)
    return GDT_TRUE;
  return GDT_FALSE;
}


GDT_BOOLEAN 
INDEX::GetIndirectBuffer(const GPTYPE Gp, CHR *Buffer) {
  INT x;
  x=GetIndirectBuffer(Gp,Buffer,0,StringCompLength);
  memset(Buffer+x, 0, StringCompLength+1-x);	// see above
  if (x>0)
    return GDT_TRUE;
  return GDT_FALSE;
}


// Phonetic (soundex-code) term search: scans the term index for GPs
// whose stored term soundex-matches QueryTerm, validates hits against
// FieldName's field-boundary index (ValidateInField()/
// DiskValidateInField(), cached via a sliding GPTYPE window), and
// builds an IRSET of the surviving MDT record hits.
PIRSET
INDEX::SoundexSearch(const STRING& QueryTerm, const STRING& FieldName) {
  // to do this efficiently, we need a soundex index
  // binary search
  PFILE fpi = fopen(IndexFileName, "rb");
  if (!fpi) {
    perror(IndexFileName);
    EXIT_ERROR;
  }
  GPTYPE gp;
  GPSIGNED ip, oip, maxip, low, high;
  INT x, z;
  CHR Buffer[StringCompLength+1];
  CHR Term[StringCompLength+1];
  INT done = 0;
  //  fseek(fpi, 0, 2);
  Fseek64(fpi, 0L, SEEK_END);
  maxip = (Ftell64(fpi) / sizeof(GPTYPE)) - 1;
  high = maxip;
  ip = high / 2;
  low = 0;
  INT hit;
  z = 0;
  STRING s1, s2, sx1, sx2;
  Term[0] = toupper(QueryTerm.GetChr(1));
  Term[1] = '\0';
  do {
    hit = 0;
    oip = ip;
    //    fseek(fpi, ip * sizeof(GPTYPE), 0);
    Fseek64(fpi, (FOFF)(ip * sizeof(GPTYPE)), SEEK_SET);
    x = fread((char*)&gp, 1, sizeof(GPTYPE), fpi); // explicit cast
    if (x) {
      GetIndirectBuffer(gp, Buffer, 0);
      
      z = StrNCaseCmp(Term, Buffer, 1);
      /*
	 if (z == 0) {
	 if (isalnum(Buffer[strlen(Term)])) {
	 z = -1;
	 }
	 }
	 */
      
      if (z == 0) {
	done = 1;
	hit = 1;
      }
      if (z < 0) {
	high = ip;
      }
      if (z > 0) {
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
  } while ( (!done) && (ip != oip) );
  
  // find beginning
  GPSIGNED first = ip;
  GPSIGNED match = 1;
  while ( (first > 0) && (match) ) {
    first--;
    //    fseek(fpi, first * sizeof(GPTYPE), 0);
    Fseek64(fpi, (FOFF)(first * sizeof(GPTYPE)), SEEK_SET);
    x = fread((char*)&gp, 1, sizeof(GPTYPE), fpi); // explicit cast
    if (x) {
      GetIndirectBuffer(gp, Buffer, 0);
      if (toupper(Buffer[0]) != Term[0]) {
	match = 0;
      }
    } else {
      match = 0;
    }
  }
  
  IRESULT iresult;
  PIRSET pirset = new IRSET(Parent);
  INT w, OK;
  
  do {
    x = fread((char*)&gp, 1, sizeof(GPTYPE), fpi); // explicit cast
    if (x) {
      GetIndirectBuffer(gp, Buffer, 0);
      OK = 0;
      if (FieldName.Equals("")) {
	OK = 1;
      } else {
	/*if (ValidateInField(gp, FieldName)) {
	  OK = 1;
	  }*/
	OK=1;
      }
      if (OK) {
	s1 = Buffer;
	s2 = QueryTerm;
	SoundexEncode(s1, &sx1);
	SoundexEncode(s2, &sx2);
	if (sx1.Equals(sx2)) {
	  // match!
	  w = Parent->GetMainMdt()->LookupByGp(gp);
	  iresult.SetMdtIndex(w);
	  iresult.SetHitCount(1);
	  iresult.SetScore(0);
	  iresult.SetMdt(*(Parent->GetMainMdt()));
	  pirset->AddEntry(iresult, 1);
	}
      }
    }
  } while (toupper(Buffer[0]) == Term[0]);
  fclose(fpi);
  return pirset;
}


void
INDEX::SetFoldAccents(const GDT_BOOLEAN Fold) {
  AccentsAreFolded = Fold;
  if (Fold) MarksAreBlank = GDT_TRUE;
}


std::string
INDEX::Comparable(std::string Text) const {
  if (MarksAreBlank)
    BlankMarks(&Text[0], Text.size(), AccentsAreFolded);
  if (!AccentsAreFolded || IsAscii(Text.data(), Text.size()))
    return Text;
  std::string Result;
  FoldLetters(Text.data(), Text.size(), &Result);
  return Result;
}


GDT_BOOLEAN
INDEX::GetKey(const GPTYPE Gp, const INT Offset, CHR* Buffer, bool* InWord,
	      GPTYPE* Place) {
  *InWord = false;
  *Place = Gp + Offset;
  if (!AccentsAreFolded) {
    if (!GetIndirectBuffer(Gp, Buffer, Offset))
      return GDT_FALSE;
    BufferClean(Buffer, MarksAreBlank);
    if (Offset < 0) {
      CHR Before[2], Mark[2];
      // The letter after a \x1f is the code of a subfield, in MARC records.
      *InWord = GetIndirectBuffer(Gp, Before, Offset - 1, 1) &&
	IsAlnum(Before[0]) && !(MarksAreBlank && MarkBefore(Gp, Offset)) &&
	!(GetIndirectBuffer(Gp, Mark, Offset - 2, 1) && Mark[0] == '\x1f');
    }
    return GDT_TRUE;
  }

  std::string Text;
  if (Offset < 0) {
    // How many bytes in the file are as many in Text is not known before.
    MDTSPAN Span;
    if (Parent->GetMainMdt()->GetSpan(Gp, &Span) == 0)
      return GDT_FALSE;
    const GPTYPE There = Gp - Span.GlobalFileStart - Span.LocalRecordStart;
    const size_t Wanted = (size_t)-Offset;
    std::string Raw;
    size_t RawLength;
    for (GPTYPE Bytes = 2 * Wanted + 16; ; Bytes *= 2) {
      Bytes = std::min(Bytes, There);
      if (Bytes == 0)
	return GDT_FALSE;
      Raw.resize((size_t)Bytes + 1);
      RawLength = (size_t)
	std::max(GetIndirectBuffer(Gp, &Raw[0], -(INT)Bytes, (INT)Bytes), 0);
      Text = Comparable(Raw.substr(0, RawLength));
      // The first character may be only the end of one.
      if (Text.size() >= Wanted + 6 || Bytes == There || Bytes > 1000000)
	break;
    }
    if (Text.size() < Wanted)
      return GDT_FALSE;
    const size_t Start = Text.size() - Wanted;
    *InWord = Start > 0 && IsAlnum(Text[Start-1]) &&
      !(Start > 1 && Text[Start-2] == '\x1f');
    Text.erase(0, Start);
    // Accents take bytes in the file that are not in Text, so go through it
    // from the start for the last character with Start bytes of Text before it.
    if (!IsAscii(Raw.data(), RawLength)) {
      size_t Before = 0;
      for (size_t Byte = 0; Byte < RawLength && Before <= Start; ) {
	if (Before == Start) *Place = Gp - (GPTYPE)(RawLength - Byte);
	const size_t Bytes = (size_t)
	  std::max(Utf8Length(Raw.data() + Byte, RawLength - Byte), 1);
	Before += Comparable(Raw.substr(Byte, Bytes)).size();
	Byte += Bytes;
      }
    }
  }
  if (Text.size() < (size_t)StringCompLength) {
    const INT Length = GetIndirectBuffer(Gp, Buffer, 0, StringCompLength);
    if (Length <= 0 && Offset == 0)
      return GDT_FALSE;
    if (IsAscii(Buffer, Length))
      Text.append(Buffer, Length);
    else
      Text += FoldedKey([&](CHR* Raw, const INT Bytes) {
	return GetIndirectBuffer(Gp, Raw, 0, Bytes); });
  }
  Text.resize(StringCompLength + 1);
  memcpy(Buffer, Text.data(), StringCompLength + 1);
  BufferClean(Buffer, GDT_FALSE);
  Buffer[StringCompLength] = '\0';
  return GDT_TRUE;
}


// Whether the character that ends Offset bytes after gp is one that
// BlankMarks() takes out.
GDT_BOOLEAN
INDEX::MarkBefore(const GPTYPE gp, const INT4 Offset) {
  CHR Text[5];
  for (INT Bytes = 2; Bytes <= 4; Bytes++) {
    if (GetIndirectBuffer(gp, Text, Offset - Bytes, Bytes) != Bytes)
      return GDT_FALSE;
    if (Utf8Length(Text, Bytes) == Bytes) {
      BlankMarks(Text, Bytes);
      return Text[0] == ' ' ? GDT_TRUE : GDT_FALSE;
    }
  }
  return GDT_FALSE;
}


INT 
INDEX::Match(const CHR *QueryTerm, const INT TermLength, 
	     const GPTYPE gp, const INT4 Offset, GPTYPE* Place) {
  CHR Buffer[StringCompLength+1];
  INT z;
  bool InWord;
  GPTYPE Start;
  
  if (!GetKey(gp, Offset, Buffer, &InWord, Place ? Place : &Start))
    return -1;

#ifdef DEBUG
  cout << "Comparing term " << QueryTerm << " with string ["
       << gp << "] >>" << Buffer;
#endif

  if ( QueryTerm[TermLength - 1] == '*' ) 
    z = StrNCaseCmp(QueryTerm, Buffer, TermLength - 1);
  else {
    z = StrNCaseCmp(QueryTerm, Buffer, TermLength);
    //    if ( z == 0 && isalnum(Buffer[TermLength]) )
    if ( z == 0 && IsAlnum(Buffer[TermLength]) )
      z = -1;
  }
  // BUGFIX #16 (docs/BUG_CATALOG.md#srcindexcxx): the words before the first
  // indexed one of a phrase are found only here, and may be the end of another
  // word: "on service" was found in "information service".
  if (z == 0 && InWord)
    z = -1;

  //  cout << " returning " << z << endl;
  return z;
}


// relations: 3 equals, 1 less than, 2 less than/equals, 5 greater than
// 4 greater than or equals,  6 not equals
PIRSET 
INDEX::TermSearch(DOUBLE QueryTerm, const STRING& FieldName)
{
  return(NumericSearch(QueryTerm,FieldName,3));
}


PIRSET 
INDEX::TermSearch(DOUBLE QueryTerm, const STRING& FieldName, INT4 Relation)
{
  return(NumericSearch(QueryTerm,FieldName,Relation));
}


PIRSET 
INDEX::TermSearch(const STRING& QueryTerm, const STRING& FieldName)
{
  return(TermSearch(QueryTerm, FieldName,3)); // default EQUALS
  
  //  return(BoundingRectangle(50.0,-50.0,-80.0,-50.0));
  
}



// Removes what is not a letter or a digit from both ends of Term, unless there
// is nothing else in it. BUGFIX #17 (docs/BUG_CATALOG.md#srcindexcxx): the
// comma in "patent, trademark" was looked for as a space with another one, or
// other punctuation, after it, so that "patent," was found nowhere.
/// Takes off what is not a letter or a digit at both ends of a word, except
/// for a * at the end. If there is nothing else, the word stays as it is.
static void
TrimPunctuation(STRING *Term) {
  const CHARTABLE& Chars = CharTable();
  STRINGINDEX First = 1, Last = Term->GetLength();
  while (First <= Last && !Chars.Alnum[(UCHR)Term->GetChr(First)])
    First++;
  if (First > Last)
    return;
  // The * of "paten*" stays.
  while (Term->GetChr(Last) != '*' && !Chars.Alnum[(UCHR)Term->GetChr(Last)])
    Last--;
  Term->EraseAfter(Last);
  Term->EraseBefore(First);
}


// Because of sorting unpleasantness, what is not a letter or a digit in a
// phrase becomes a space. The search starts at the first word that is indexed,
// so the common words before it are only counted here and compared later. A word
// that is common without its accent, such as French "the" for tea, is indexed
// only where it has one. So the search starts there only if all words are so.
// With EveryWord, a term of common words only is looked for as well.
INDEX::SEARCHTERM
INDEX::PrepareTerm(const STRING& Query, const GDT_BOOLEAN EveryWord) const {
  std::string Raw = (const char*)Query;
  const bool Star = !Raw.empty() && Raw.back() == '*';
  const size_t End = Raw.size() - Star, None = Raw.size();
  size_t Begin = None, First = None;
  for (size_t n = 0; n < End && Begin == None; ) {
    size_t Next = n;
    while (Next < End && IsAlnum(Raw[Next]))
      Next++;
    std::string Word = Raw.substr(n, Next - n);
    const bool Part = Star && Next == End;	// "the*" is not common
    if (Part || (Next > n && !IsStopWord(&Word[0], (INT)Word.size()))) {
      if (First == None) First = n;
      Word = Comparable(Word);
      if (Part || !IsStopWord(&Word[0], (INT)Word.size())) Begin = n;
    }
    n = Next + 1;
  }
  if (Begin == None) Begin = First;
  if (Begin == None && EveryWord) {
    Begin = 0;
    while (Begin < End && !IsAlnum(Raw[Begin])) Begin++;
    if (Begin == End) Begin = None;
  }
  for (size_t n = 0; n < End; n++)
    if (!IsAlnum(Raw[n])) Raw[n] = ' ';
  SEARCHTERM Term;
  Term.Text = Comparable(Raw.substr(0, Begin));
  Term.Begin = (INT)Term.Text.size();
  Term.Text += Comparable(Raw.substr(Begin));
  Term.FullLength = (INT)(Term.Text.size() - (Raw.size() - End));
  // BUGFIX #21 (docs/BUG_CATALOG.md#srcindexcxx): the rest of a longer phrase
  // is not compared, but it was written behind the end of the buffer.
  if (Term.Text.size() > (size_t)StringCompLength)
    Term.Text.resize(StringCompLength);
  return Term;
}


GDT_BOOLEAN
INDEX::EndsBefore(const GPTYPE Gp, const GPTYPE RecordEnd, const INT Length) {
  if (RecordEnd < Gp)
    return GDT_FALSE;
  const GPTYPE Bytes = RecordEnd - Gp + 1;
  // Few letters have more than 5 bytes for each one that is compared.
  if (!AccentsAreFolded || Bytes >= (GPTYPE)5 * Length)
    return Bytes >= (GPTYPE)Length ? GDT_TRUE : GDT_FALSE;
  std::string Raw((size_t)Bytes + 1, '\0');
  const INT Got = GetIndirectBuffer(Gp, &Raw[0], 0, (INT)Bytes);
  Raw.resize((size_t)std::max(Got, 0));
  return Comparable(Raw).size() >= (size_t)Length ? GDT_TRUE : GDT_FALSE;
}


PIRSET 
INDEX::TermSearch(const STRING& Query, const STRING& FieldName, 
		  INT4 Relation) 
{				// binary search
  
  STRING FieldType, CheckName, QueryTerm;
  INT w;
  FILE *fx=nullptr;
  
  Parent->ComposeDbFn(&CheckName, ".num");
  
  Parent->FieldTypes.GetValue(FieldName,&FieldType);
  if (FieldType.GetLength() == 0)
    FieldType = "TEXT";
  QueryTerm = Query;
  if (FieldType.CaseEquals("TEXT")) {
    if (MarksAreBlank) {
      std::string Text = (const char*)QueryTerm;
      BlankMarks(&Text[0], Text.size(), GDT_TRUE);
      QueryTerm = Text.c_str();
    }
    TrimPunctuation(&QueryTerm);
    // Say so also if the word is in no document.
    if (FieldName.GetLength() > 0) {
      STRING FieldFn;
      Parent->DfdtGetFileName(FieldName, &FieldFn);
      fx = Parent->ffopen(FieldFn, "rb");
      if (!fx) {
	fprintf(stderr,"Field ");
	FieldName.Print(stderr);
	fprintf(stderr," not present in this index.\n");
	return new IRSET(Parent);
      }
      Parent->ffclose(fx);
    }
  }

  fx=Parent->ffopen(CheckName,"r");
  if(fx){
    Parent->ffclose(fx);
    return(MultiTermSearch(QueryTerm, FieldName, Relation));
  }
  
  if(FieldType!="TEXT"){
    DOUBLE fKey;
    CHR TmpBuf[256];
    QueryTerm.GetCString(TmpBuf,256);
    fKey=atof(TmpBuf);
    return(NumericSearch(fKey,FieldName,Relation));
    
  }
  
  PFILE fpi = Parent->ffopen(IndexFileName, "rb");
  if (!fpi) {
    perror(IndexFileName);
    EXIT_ERROR;
  }
  GPTYPE gp;
  GPSIGNED ip, oip, maxip, low, high;
  INT x, z, TermLength, OrigTermLength;
  const CHR *OrigTerm, *Term;
  //  INT x, z;
  //  CHR Buffer[StringCompLength+1];
  //  CHR Term[StringCompLength+1];
  INT done = 0;
  //  fseek(fpi, 0, 2);
  Fseek64(fpi, 0L, SEEK_END);
  maxip = (Ftell64(fpi) / sizeof(GPTYPE)) - 1;
  high = maxip;
  ip = high / 2;
  low = 0;
  INT hit;
  z = 0;
  
  const SEARCHTERM Prepared = PrepareTerm(QueryTerm, CountsEveryWord(FieldName));
  OrigTerm = Prepared.Text.c_str();
  OrigTermLength = (INT)Prepared.Text.size();
  if (Prepared.Begin >= OrigTermLength) {
    //its all stop words. return an empty IRSET.
    fclose(fpi);
    PIRSET pirset = new IRSET(Parent);
    return pirset;
  }
  Term = OrigTerm + Prepared.Begin;
  TermLength = OrigTermLength - Prepared.Begin;
  
  do {
    hit = 0;
    oip = ip;
    //    fseek(fpi, ip * sizeof(GPTYPE), 0);
    Fseek64(fpi, (FOFF)(ip * sizeof(GPTYPE)), SEEK_SET);
    x = Parent->GpFread(&gp, 1, sizeof(GPTYPE), fpi);
    if (x) {
      z = Match(Term, TermLength, gp);
      if (z == 0) {
	done = 1;
	hit = 1;
      }
      else if (z < 0) {
	//	high = ip;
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
    //  } while ( (!done) && (ip != oip) );
  } while ( (!done) && (high >= low) );
  
  
  if (!hit) {
    // no hits - return an empty irset
    PIRSET pirset = new IRSET(Parent);
    return pirset;
  }
  
  // bracket hits
  GPSIGNED first, last;
  GPSIGNED match, nomatch;
  
  // find first
  low = 0;
  high = ip;
  first = high / 2;
  match = ip;
  nomatch = 0;
  do {
    //    fseek(fpi, first * sizeof(GPTYPE), 0);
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
    //    fseek(fpi, first * sizeof(GPTYPE), 0);
    Fseek64(fpi, (FOFF)(first * sizeof(GPTYPE)), SEEK_SET);
    x = Parent->GpFread(&gp, 1, sizeof(GPTYPE), fpi);
    if (x) 
      z = Match(Term, TermLength, gp);
  } while ( (z == 0) && (first > 0) );
  if ( (z != 0) || (first > 0) ) {
    first++;
  }
  
  
  // find last
  low = ip;
  high = maxip;
  last = (high + low) / 2;
  match = ip;
  nomatch = maxip;
  do {
    //    fseek(fpi, last * sizeof(GPTYPE), 0);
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
    //    fseek(fpi, last * sizeof(GPTYPE), 0);
    Fseek64(fpi, (FOFF)(last * sizeof(GPTYPE)), SEEK_SET);
    x = Parent->GpFread(&gp, 1, sizeof(GPTYPE), fpi);
    if (x) 
      z = Match(Term, TermLength, gp);
  } while ( (z == 0) && (last < maxip) );
  if ( (z != 0) || (last < maxip) ) {
    last--;
  }
  
  //	first++;
  //	last--;
  
  // Build result set
  IRESULT iresult;
  MDT* ThisMdt;
  MDTREC mdtrec;
  GPTYPE GlobalRecEnd;
  PIRSET pirset = new IRSET(Parent);
  PGPTYPE gplist = new GPTYPE[last-first+1];
  //  INT w;
  INT OK;
  PFCT Pfct;
  FC Fc;
  //  fseek(fpi, first * sizeof(GPTYPE), 0);
  Fseek64(fpi, (FOFF)(first * sizeof(GPTYPE)), SEEK_SET);
  x = Parent->GpFread(gplist, 1, 
		      (last-first+1) * sizeof(GPTYPE), fpi) / sizeof(GPTYPE);
  fclose(fpi);
  
  // sort gplist
  SortGps(gplist, (SIZE_T)(last-first)+1);
  pirset->Reserve(ExpectedResults(x)); // resize to ahead of time
  INT Offset = TermLength - OrigTermLength;
  
  Pfct = new FCT();
  INT CheckField=1;
  GPSIGNED Total=0;
  INT Disk=0;
  INT CacheSize=0;
  GPSIGNED CacheBase=0;
  GPTYPE *Cache=nullptr;
  FILE *fpf=nullptr;
  
  if (FieldName.Equals("") || FieldName.GetLength()==0) {
    CheckField=0;
    Total=0;
  } else {
    STRING Fn;
    CheckField=1;
    Parent->DfdtGetFileName(FieldName, &Fn);
    fpf = Parent->ffopen(Fn, "rb");
    InCache=OutCache=Accesses=0;
    
    if (fpf) {
      //      fseek(fpf, 0, 2);
      Fseek64(fpf, 0L, SEEK_END);
      Total = Ftell64(fpf) / ( sizeof(GPTYPE) * 2 );
      rewind(fpf);
      Disk=((GPSIGNED)x < Total/FIELDCACHERATIO) ? 1 : 0;
      if (!Disk && Total>0) {
        CacheSize=(INT)((Total<=FIELDCACHEWHOLE) ? Total : FIELDCACHEWINDOW);
        Cache=new GPTYPE[(size_t)CacheSize*2];
        Parent->GpFread(Cache,sizeof(GPTYPE),(SIZE_T)CacheSize*2,fpf);
      }
    } else {
      // field file not found - return an empty irset
      fprintf(stderr,"Field ");
      FieldName.Print(stderr);
      fprintf(stderr," not present in this index.\n"); 
      delete Pfct;
      delete [] gplist;
      return pirset;
    }
  }
  // Only now: this may read a table of all documents, for nothing if the
  // field does not exist.
  Parent->GetMainMdt()->ExpectLookups(x);
  
  for (ip=0; ip<x; ip++) {
    OK = 0;
    
    // Here's Jim's new code with rcache
    for (ip=0; ip<x; ip++) {
      OK = 0;
      if (TermLength != OrigTermLength) {
	if (Match(OrigTerm, OrigTermLength, gplist[ip], Offset,
		  &gplist[ip]) != 0)
	  continue;
      }
      
      if(CheckField==1) {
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
	//      w = Parent->GetMainMdt()->LookupByGp(gplist[ip]);
	//make sure that phrases dont go past 
	//the end of the local record.
        ThisMdt = Parent->GetMainMdt();
	MDTSPAN span;
	w = Parent->GetMainMdt()->GetSpan(gplist[ip], &span);
	GlobalRecEnd = span.GlobalFileStart + span.LocalRecordEnd;
	if (!EndsBefore(gplist[ip], GlobalRecEnd, Prepared.FullLength))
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
    if(CheckField==1 && fpf!=nullptr){
      //  printf("%d Accesses, %d InCache, %d OutCache (%f Efficiency)\n",
      //   Accesses,InCache,OutCache,(InCache/Accesses)*100);
      fclose(fpf);
    }
  }
  delete Pfct;
  if(CacheSize>0)
    // BUGFIX #5: Cache was allocated with `new GPTYPE[CacheSize*2]`
    // (array new) but freed with scalar `delete`, an allocator
    // mismatch that's undefined behavior. See
    // docs/BUG_CATALOG.md#srcindexcxx.
    delete [] Cache;
  delete [] gplist;
  pirset->SortByIndex();
  pirset->MergeEntries(1);
  return pirset;
}


void 
INDEX::DumpIndex(INT DebugSkip) {
  STRING CheckName,TmpIndexFileName;
  FILE *fx=nullptr;
  INT kk;
  CHR buf[256];
  PFILE fpd=nullptr;
  GPTYPE gp;
  MDTREC mdtrec;
  INT x, y, j;
  CHR Buffer[StringCompLength+1], Term[StringCompLength+1];
  STRING FileName;

  Parent->ComposeDbFn(&CheckName, ".num");
  
  fx = Parent->ffopen(CheckName,"r");
  if (fx) {
    if (!fgets(buf,256,fx)) {
      Parent->ffclose(fx);
      IndexNum=1;
    } else {
      Parent->ffclose(fx);
      IndexNum=atoi(buf);
    }
  } else
    IndexNum=1;

  for(kk=1; kk<=IndexNum; kk++) {

    printf("\nDumping chunk %i\n\n", kk);

    TmpIndexFileName=IndexFileName;
    if (IndexNum > 1) {
      snprintf(buf, sizeof(buf), ".%d",kk);
      TmpIndexFileName.Cat(buf);
    }
    PFILE fpi = Parent->ffopen(TmpIndexFileName, "rb");
    if (!fpi) {
      perror(TmpIndexFileName);
      EXIT_ERROR;
    }
    Term[0] = '\0';
  
    if (DebugSkip > 0) {
      Fseek64(fpi, (FOFF)(sizeof(GPTYPE)*DebugSkip), SEEK_SET);
      printf("Skipping %i SIStrings.\n", DebugSkip);
    }
  
    y = 0;
    while (Parent->GpFread(&gp, 1, sizeof(GPTYPE), fpi) > 0) {
      Parent->GetMainMdt()->GetMdtRecord(gp, &mdtrec);
      mdtrec.GetFullFileName(&FileName);
      if (FileName.GetLength() > 0) {
	fpd = fopen(FileName, "rb");
	if (!fpd) {
	  perror(FileName);
	  EXIT_ERROR;
	}
      } else {
	EXIT_ERROR;
      }
      printf("SIString#%i\t", DebugSkip+y);
      y++;
      //      fseek(fpd, gp - mdtrec.GetGlobalFileStart(), 0);
      Fseek64(fpd, (FOFF)(gp - mdtrec.GetGlobalFileStart()), SEEK_SET);
      x = fread(Buffer, 1, StringCompLength, fpd);
      fclose(fpd);
      if (AccentsAreFolded) {
	bool InWord;
	GPTYPE Place;
	GetKey(gp, 0, Buffer, &InWord, &Place);
      }
    
      // Wipe the rest of the buffer clean
      for (j=x; j<StringCompLength; j++) {
	Buffer[j] = ' ';
      }
    
      BufferClean(Buffer, MarksAreBlank);

      //star if the current entry is out of order.
      if( (StrNCaseCmp(Term, Buffer, StringCompLength)) > 0)
	printf("(*)");
    
      // store current term for comparison next time
      memcpy(Term, Buffer, StringCompLength);
    
      FileName.Print();
      printf(":" GPFMT ":", GPARG(gp));
      printf(GPFMT "\n", GPARG(gp - mdtrec.GetGlobalFileStart()));
      
      Buffer[x] = '\0';
      printf("-->%s<--\n\n", Buffer);
    }
    fclose(fpi);
  }
}


void
INDEX::WriteWords(FILE* fp)
{
	
  STRING CheckName,TmpIndexFileName;
  FILE *fx=nullptr;
  INT kk;
  CHR buf[256];
  PFILE fpd=nullptr;
  GPTYPE gp;
  MDTREC mdtrec;
  INT x, y, j;
  CHR Buffer[StringCompLength+1], Term[StringCompLength+1];
  STRING FileName;
	
  Parent->ComposeDbFn(&CheckName, ".num");
	
  fx = Parent->ffopen(CheckName,"r");
  if (fx) {
    if (!fgets(buf,256,fx)) {
      Parent->ffclose(fx);
      IndexNum=1;
    } else {
      Parent->ffclose(fx);
      IndexNum=atoi(buf);
    }
  } else
    IndexNum=1;

  char lastWord[255];
  lastWord[0] = '\0';
  int count = 0;
	
  for(kk=1; kk<=IndexNum; kk++) {
		
    TmpIndexFileName=IndexFileName;
    if (IndexNum > 1) {
      snprintf(buf, sizeof(buf), ".%d",kk);
      TmpIndexFileName.Cat(buf);
    }

    PFILE fpi = Parent->ffopen(TmpIndexFileName, "rb");
    if (!fpi) {
      perror(TmpIndexFileName);
      EXIT_ERROR;
    }

    Term[0] = '\0';
    y = 0;
    while (Parent->GpFread(&gp, 1, sizeof(GPTYPE), fpi) > 0) {
      Parent->GetMainMdt()->GetMdtRecord(gp, &mdtrec);
      mdtrec.GetFullFileName(&FileName);
      if (FileName.GetLength() > 0) {
	fpd = fopen(FileName, "rb");
	if (!fpd) {
	  perror(FileName);
	  EXIT_ERROR;
	}
      } else {
	EXIT_ERROR;
      }

      y++;
      Fseek64(fpd, (FOFF)(gp - mdtrec.GetGlobalFileStart()), SEEK_SET);
      x = fread(Buffer, 1, StringCompLength, fpd);
      fclose(fpd);
      if (AccentsAreFolded) {
	bool InWord;
	GPTYPE Place;
	GetKey(gp, 0, Buffer, &InWord, &Place);
      }
			
      // Wipe the rest of the buffer clean
      for (j=x; j<StringCompLength; j++) {
	Buffer[j] = ' ';
      }
			
      // convert all non-alphas to spaces.  If we add phrase
      // searching, this should be eliminated.
      /*
	for (j=0; j<StringCompLength; j++) {
	if (!isalnum(Buffer[j])) {
	Buffer[j] = ' ';
	}
	}
      */
      BufferClean(Buffer, MarksAreBlank);
			
      //star if the current entry is out of order.
      if( (StrNCaseCmp(Term, Buffer, StringCompLength)) > 0) {
	//printf("(*)");
      }
			
      // store current term for comparison next time
      memcpy(Term, Buffer, StringCompLength);
			
      char* p = Buffer;
      while ( ! isspace(*p) ) {
	*p = tolower(*p);
	p++;
      }
      *p = '\0';
      if (strcmp(Buffer, lastWord) == 0) {
	count++;
      } else {
	if (lastWord[0] != '\0') {
	  // output word and frequency
	  fprintf(fp, "    <word freq=\"%i\">%s</word>\n",
		  count, lastWord);
	}
	count = 1;
	strcpy(lastWord, Buffer);
      }
    }
    fclose(fpi);
  }
  // output word and frequency
  fprintf(fp, "    <word freq=\"%i\">%s</word>\n",
	  count, lastWord);
}


void 
INDEX::WriteCentroid(FILE* fp) 
{

  fprintf(fp, "  <centroid>\n");

  WriteWords(fp);

  STRING CheckName;
  FILE *fx=nullptr;
  CHR buf[256];

  // Once the word centroid is written, dump out the numeric centroids
  // The easiest way is to walk through the DFD file, get the field
  // names and field types, then open the file containing the values
  INT xx,FieldCount,FieldExt;
  STRING FieldName,FieldType;
  FILE *fy;
  CHR *fname,*ftype;

  Parent->ComposeDbFn(&CheckName, ".dfd");
  fx = Parent->ffopen(CheckName,"r");
  if (fx) {
    if (!fgets(buf,256,fx)) {
      Parent->ffclose(fx);
      return;
    }
    FieldCount=atoi(buf);
  } else {
    return;
  }

  for (xx=0;xx<FieldCount;xx++) {
    // Read 8 lines per entry
    if (!fgets(buf,256,fx)) break; // Field number is first
    FieldExt = atoi(buf);
    if (!fgets(buf,256,fx)) break;
    if (!fgets(buf,256,fx)) break;
    if (!fgets(buf,256,fx)) break;
    if (!fgets(buf,256,fx)) break; // Field Name
    buf[strlen(buf)-1] = '\0';
    FieldName = buf;
    if (!fgets(buf,256,fx)) break;
    if (!fgets(buf,256,fx)) break;
    if (!fgets(buf,256,fx)) break; // Field type
    buf[strlen(buf)-1] = '\0';
    FieldType = buf;
    fname = FieldName.NewCString();
    ftype = FieldType.NewCString();
    // Skip the separate nested fields - just take the basic ones
    if (!strstr(fname,"METADATA_")) {
      if ((FieldType.Equals("NUM")) 
	  || (FieldType.Equals("COMPUTED"))) {
	DOUBLE MaxVal,MinVal;
	NUMERICLIST NumList;

	snprintf(buf, sizeof(buf), ".%03d",FieldExt);
	Parent->ComposeDbFn(&CheckName, buf);
	NumList.SetFileName(CheckName);
	NumList.LoadTable(0,-1,VAL_BLOCK);
	INT4 Count = NumList.GetCount();

	// For this centroid, it makes no sense to try to build a
	// histogram, since we have no idea what kind of bins or 
	// spacing to create.  Maybe someday we will get clever.
	MaxVal = NumList.GetMaxValue();
	MinVal = NumList.GetMinValue();
	// output word and frequency
	fprintf(fp, "    <field name =\"%s\" type=\"%s\">\n",
		fname, ftype);
	fprintf(fp, "      <maximum>%.2f</maximum>\n",
		MaxVal);
	fprintf(fp, "      <minimum>%.2f</minimum>\n",
		MinVal);
	fprintf(fp, "    </field>\n");

      } else if (FieldType.Equals("DATE")) {

	DOUBLE MaxVal,MinVal;
	INT iMaxVal,iMinVal;
	SRCH_DATE DateMaxVal, DateMinVal;
	INTERVALLIST IntList;

	// Set up arrays to hold the dates, date ranges and spatial 
	// centroids. The centroids are really histograms, so we need to 
	// track counts.  For dates, we will start at 1800 and come forward
	// 250 years, to 2050.  If this leads to a Y2050 problem, it will
	// be because some fool is still using this software in 2050.
	
	INT StartYear=1800;
	INT HistLength = 250;

#if defined(WIN32) || defined (SGI_CC)
	INT YearHist[250];
#else
	INT YearHist[HistLength];
#endif
	INT i;
	for (i=0;i<HistLength;i++)
	  YearHist[i] = 0;

	snprintf(buf, sizeof(buf), ".%03d",FieldExt);
	Parent->ComposeDbFn(&CheckName, buf);
	IntList.SetFileName(CheckName);
	IntList.LoadTable(0,-1,START_BLOCK);

	INT4 Count = IntList.GetCount();
	for(INT4 x=0; x<Count; x++) {
	  MinVal = IntList.GetStartValue(x);
	  MaxVal = IntList.GetEndValue(x);
	  DateMinVal = MinVal;
	  DateMinVal.TrimToYear();
	  DateMaxVal = MaxVal;
	  DateMaxVal.TrimToYear();
	  iMinVal = (INT)(DateMinVal.GetValue() - StartYear);
	  if (iMinVal >= 0) {
	    iMaxVal = (INT)(DateMaxVal.GetValue() - StartYear);
	    if (iMaxVal > (INT)(StartYear+HistLength))
	      iMaxVal = (INT)(StartYear+HistLength);
	    for (i=iMinVal;i<=iMaxVal;i++)
	      YearHist[i]++;
	  }
	}

	fprintf(fp, "    <field name =\"%s\" type=\"%s\">\n",
		fname, ftype);
	for (i=0;i<HistLength;i++)
	  if (YearHist[i] > 0)
	    fprintf(fp, "      <year freq=\"%d\">%d</year>\n",
		    YearHist[i],i+(INT)StartYear);
	fprintf(fp, "    </field>\n");

      } else if (FieldType.Equals("DATE-RANGE")) {
	DOUBLE MaxVal,MinVal;
	INT iMaxVal,iMinVal;
	SRCH_DATE DateMaxVal, DateMinVal;
	INTERVALLIST IntList;

	// Set up arrays to hold the dates, date ranges and spatial 
	// centroids. The centroids are really histograms, so we need to 
	// track counts.  For dates, we will start at 1800 and come forward
	// 250 years, to 2050.  If this leads to a Y2050 problem, it will
	// be because some fool is still using this software in 2050.
	
	INT StartYear=1800;
	INT HistLength = 250;

#if defined(WIN32) || defined (SGI_CC)
	INT YearHist[250];
#else
	INT YearHist[HistLength];
#endif
	INT i;
	for (i=0;i<HistLength;i++)
	  YearHist[i] = 0;

	snprintf(buf, sizeof(buf), ".%03d",FieldExt);
	Parent->ComposeDbFn(&CheckName, buf);
	IntList.SetFileName(CheckName);
	IntList.LoadTable(0,-1,START_BLOCK);

	INT4 Count = IntList.GetCount();
	for(INT4 x=0; x<Count; x++) {
	  MinVal = IntList.GetStartValue(x);
	  MaxVal = IntList.GetEndValue(x);
	  DateMinVal = MinVal;
	  DateMinVal.TrimToYear();
	  DateMaxVal = MaxVal;
	  DateMaxVal.TrimToYear();
	  iMinVal = (INT)(DateMinVal.GetValue() - StartYear);
	  if (iMinVal >= 0) {
	    iMaxVal = (INT)(DateMaxVal.GetValue() - StartYear);
	    if (iMaxVal > (INT)(StartYear+HistLength))
	      iMaxVal = (INT)(StartYear+HistLength);
	    for (i=iMinVal;i<=iMaxVal;i++)
	      YearHist[i]++;
	  }
	}

	fprintf(fp, "    <field name =\"%s\" type=\"%s\">\n",
		fname, ftype);
	for (i=0;i<HistLength;i++)
	  if (YearHist[i] > 0)
	    fprintf(fp, "      <year freq=\"%d\">%d</year>\n",
		    YearHist[i],i+(INT)StartYear);
	fprintf(fp, "    </field>\n");

      } else if (FieldType.Equals("RANGE")) {
	DOUBLE MaxVal,MinVal;
	INTERVALLIST IntList;

	snprintf(buf, sizeof(buf), ".%03d",FieldExt);
	Parent->ComposeDbFn(&CheckName, buf);
	IntList.SetFileName(CheckName);
	IntList.LoadTable(0,-1,START_BLOCK);

	INT4 Count = IntList.GetCount();
	MinVal = IntList.GetStartMinValue();
	MaxVal = IntList.GetEndMaxValue();

	// output word and frequency
	fprintf(fp, "    <field name =\"%s\" type=\"%s\">\n",
		fname, ftype);
	fprintf(fp, "      <maximum %.2f</maximum>\n",
		MaxVal);
	fprintf(fp, "      <minimum >%.2f</minimum>\n",
		MinVal);
	fprintf(fp, "    </field>\n");

      } else if (FieldType.Equals("GPOLY")) {
	GPTYPE GpS;
	snprintf(buf, sizeof(buf), ".%03d",FieldExt);
	Parent->ComposeDbFn(&CheckName, buf);
	PFILE Fp = Parent->ffopen(CheckName, "rb");

	if (!Fp) {
	  perror(CheckName);
	  EXIT_ERROR;
	}

	INT Lat;
	INT Histogram[360][180];
	for (Lat=-90;Lat<90;Lat++) {
	  for (INT Lon=-180;Lon<180;Lon++) {
	    Histogram[Lon+180][Lat+90] = 0;
	  }
	}

	INT iNorth,iSouth,iEast,iWest;

	DOUBLE Vertices[4];
	INT npts;
	while (!feof(Fp)) {
	  Parent->GpFread(&GpS, 1, sizeof(GPTYPE), Fp);
	  if (fread(&npts,1,sizeof(INT), Fp) != sizeof(INT)) {
	    break;
	  }
	  if (fread(Vertices, sizeof(DOUBLE), 4, Fp) != 4) {
	    break;
	  }

	  iWest  = (INT)Vertices[0];
	  iNorth = (INT)Vertices[1];
	  iEast  = (INT)Vertices[2];
	  iSouth = (INT)Vertices[3];

	  for (Lat=iSouth;Lat<iNorth;Lat++) {
	    for (INT Lon=iWest;Lon<iEast;Lon++) {
	      Histogram[Lon+180][Lat+90]++;
	    }
	  }
	}

	fprintf(fp, "    <field name =\"%s\" type=\"%s\">\n",
		fname, ftype);
	for (Lat=iSouth;Lat<iNorth;Lat++) {
	  for (INT Lon=iWest;Lon<iEast;Lon++) {
	    fprintf(fp, "      <coordinate_bin freq=\"%d\">\n",Histogram[Lon+180][Lat+90]);
	    fprintf(fp, "        <longitude>%d</longitide>\n",Lon+180);
	    fprintf(fp, "        <latitude>%d</latitude>\n",Lat+90);
	    fprintf(fp, "      </coordinate_bin>\n");
	  }
	}
	fprintf(fp, "    </field>\n");
	//      cout << "Field #" << FieldExt << " is " << FieldName 
	// << ", type " 
	//	   << FieldType << endl;
      }
    }
    delete [] fname;
    delete [] ftype;
  }
  
  Parent->ffclose(fx);

  // Close off the centroid box
  fprintf(fp, "  </centroid>\n");

}


// Merges the last two index parts into one -- used to join what was added
// last with what was added before it, without merging everything again.
// MemMB is in bytes.
void
INDEX::CollapseIndexFiles(INT MemMB)
{
  const INT Count = ReadPartCount();
  if (Count < 2)
    return;
  printf("Collapsing Final Sub-Indexes\n");
  // BUGFIX #10 (docs/BUG_CATALOG.md#srcindexcxx): the parts were counted
  // from 0 here, but their files are numbered from 1. With three parts the
  // first two were merged and the third was no longer read, or found; with
  // two parts there was no part 0, and the program crashed.
  // One part alone has no number.
  const STRING OutName = Count == 2 ? IndexFileName : PartName(Count - 1);
  if (!MergeParts(Count - 1, Count, OutName, MemMB))
    return;
  printf("Creating ");
  OutName.Print();
  printf("\n");
  IndexNum = Count - 1;
  STRING CheckName;
  Parent->ComposeDbFn(&CheckName, ".num");
  FILE *fa = fopen(CheckName, "w");
  if (!fa) {
    perror(CheckName);
    return;
  }
  fprintf(fa, "%d\n", IndexNum);
  fclose(fa);
}


INDEX::~INDEX() {
  if (SourceFp) fclose(SourceFp);
  //  delete SetCache;
#ifdef DICTIONARY
  delete Dict;
#endif
}
