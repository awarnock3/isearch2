// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*

File:        para.cxx
Version:     1
Description: class PARA - index documents by paragraphs
Author:      Erik Scott, Scott Technologies, Inc.
*/

#include <ctype.h>
#include "isearch.hxx"
#include "para.hxx"

PARA::PARA(PIDBOBJ DbParent) : DOCTYPE(DbParent) {
}

// Splits FileRecord's underlying file into one RECORD per paragraph,
// delimited by a blank line ("\n\n"; a longer run of consecutive
// newlines is burned through together as a single boundary, and
// RecordEnd lands on that run's last newline, so a paragraph's record
// includes its trailing separator, not just its own text -- same
// convention as doctype/oneline.cxx's documented "RecordEnd lands on
// the newline itself"), and adds each to Db via DocTypeAddRecord(). The
// final paragraph (with no trailing blank line after it) is flushed
// after the main scan.
void PARA::ParseRecords(const RECORD& FileRecord) {


  GPTYPE Start = 0;
  GPTYPE i = 0;
  PCHR   RecBuffer;
  GPTYPE RecStart, RecEnd, RecLength;
  GPTYPE ActualLength=0;
  
  STRING fn;
  FileRecord.GetFullFileName (&fn);
  PFILE fp = fopen (fn, "rb");
  if (!fp)
    {
      cout << "Could not access '" << fn << "'\n";
      return;			// File not accessed

    }



  RECORD Record;
  STRING s;
  FileRecord.GetPathName(&s);
  Record.SetPathName( s );

  FileRecord.GetFileName(&s);
  Record.SetFileName( s );

  FileRecord.GetDocumentType(&s);
  Record.SetDocumentType ( s );
  
  

  if(Fseek64(fp, 0L, SEEK_END) == -1) {
    cout << "PARA::ParseRecords(): Seek failed - ";
    cout << fn << "\n";
    fclose(fp);
    return;	
  }
	
  RecStart = 0;
  RecEnd = Ftell64(fp);
  if(RecEnd == 0) {
    cout << "PARA::ParseRecords(): Skipping ";
    cout << " zero-length record -" << fn << "...\n";
    fclose(fp);
    return;
  }


  if(Fseek64(fp, (FOFF)RecStart, SEEK_SET) == -1) {
    cout << "PARA::ParseRecords(): Seek failed - " << fn << "\n";
    fclose(fp);
    return;	
  }
	
  RecLength = RecEnd - RecStart;
	
  RecBuffer = new CHR[RecLength + 2];
  if(!RecBuffer) {
    cout << "PARA::ParseRecords(): Failed to allocate ";
    cout << RecLength + 1 << " bytes - " << fn << "\n";
    fclose(fp);
    return;
  }

  ActualLength = (GPTYPE)fread(RecBuffer, 1, RecLength, fp);
  if(ActualLength == 0) {
    cout << "PARA::ParseRecords(): Failed to fread\n";
    delete [] RecBuffer;
    fclose(fp);
    return;
  }
  fclose(fp);
  if(ActualLength != RecLength) {
    cout << "PARA::ParseRecords(): Failed to fread ";
    cout << RecLength << " bytes.  Actually read " << ActualLength;
    cout << " bytes - " << fn << "\n";
    delete [] RecBuffer;
    return;
  }

  RecBuffer[ActualLength]='\0';  // NULL-terminate the buffer for strfns

  // Now we can loop, scan for blank lines, and use that to mark beginnings and
  // endings.


  // BUGFIX #1 (docs/BUG_CATALOG.md#doctypeparacxx): this used to compare
  // (i-1) with Start, which gave a wrong record for a blank line at the very
  // start of the file.
  // BUGFIX #3 (docs/BUG_CATALOG.md#doctypeparacxx): a file with CR LF at the end
  // of its lines was one document, and so were two paragraphs of which the first
  // has only one letter.
  auto LineEnd = [&](const GPTYPE At) -> GPTYPE {
    if (At < ActualLength && RecBuffer[At] == '\n') return 1;
    if (At + 1 < ActualLength && RecBuffer[At] == '\r' && RecBuffer[At+1] == '\n')
      return 2;
    return 0;
  };
  GDT_BOOLEAN HasText = GDT_FALSE;
  Start = 0;
  for (i=0; i < ActualLength; i++) {
    if (RecBuffer[i] != '\n') {
      if (RecBuffer[i] != '\r') HasText = GDT_TRUE;
      continue;
    }
    if (!HasText || LineEnd(i + 1) == 0) continue;
    // The blank lines belong to the paragraph before them.
    GPTYPE Next = i + 1;
    while (const GPTYPE Bytes = LineEnd(Next)) Next += Bytes;
    Record.SetRecordStart(Start);
    Record.SetRecordEnd(Next - 1);
    Db->DocTypeAddRecord(Record);
    Start = Next;
    i = Next - 1;
    HasText = GDT_FALSE;
  }

  // Add the last record entry now

  if (Start != ActualLength) {
    Record.SetRecordStart(Start);
    Record.SetRecordEnd(ActualLength-1);

    Db->DocTypeAddRecord(Record);
  }

  // BUGFIX #2 (docs/BUG_CATALOG.md#doctypeparacxx): RecBuffer was freed
  // on the early-error paths above (failed/short fread()) but never
  // here, on the normal success path -- a straightforward memory leak
  // on every file this function successfully processes. Confirmed via
  // ASan (`make tests-asan` caught real leaks from this exact
  // function, one per test that reached this point).
  delete [] RecBuffer;
}

PARA::~PARA() {
}
