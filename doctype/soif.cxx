// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

// $Id: soif.cxx,v 1.2 2000/09/06 21:33:31 cnidr Exp $
/*
File:        soif.cxx
Version:     1
$Revision: 1.2 $
Description: Harvest SOIF records (derived from bibtex.cxx by Erik Scott)
Author:      Peter Valkenburg
*/

#include <iostream>
#include <ctype.h>
#include "isearch.hxx"
#include "soif.hxx"


SOIF::SOIF(PIDBOBJ DbParent) : DOCTYPE(DbParent) {
}


// Reads FileRecord's underlying file whole and adds it to Db as a
// single RECORD spanning the entire file -- unlike most other
// doctypes, this one does not split a file into multiple records.
void
SOIF::ParseRecords(const RECORD& FileRecord) {

  GPTYPE Start = 0;
  CHR   *RecBuffer;
  GPTYPE RecStart, RecEnd, RecLength;
  GPTYPE ActualLength=0;

  STRING fn;
  FileRecord.GetFullFileName (&fn);
  FILE *fp = fopen (fn, "rb");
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
    cout << "SOIF::ParseRecords(): Seek failed - ";
    cout << fn << "\n";
    fclose(fp);
    return;	
  }

  RecStart = 0;
  RecEnd = Ftell64(fp);
  if(RecEnd == 0) {
    cout << "SOIF::ParseRecords(): Skipping ";
    cout << " zero-length record -" << fn << "...\n";
    fclose(fp);
    return;
  }


  if(Fseek64(fp, (FOFF)RecStart, SEEK_SET) == -1) {
    cout << "SOIF::ParseRecords(): Seek failed - " << fn << "\n";
    fclose(fp);
    return;	
  }

  RecLength = RecEnd - RecStart;

  RecBuffer = new CHR[RecLength + 2];
  if(!RecBuffer) {
    cout << "SOIF::ParseRecords(): Failed to allocate ";
    cout << RecLength + 1 << " bytes - " << fn << "\n";
    fclose(fp);
    return;
  }

  ActualLength = (GPTYPE)fread(RecBuffer, 1, RecLength, fp);
  if(ActualLength == 0) {
    cout << "SOIF::ParseRecords(): Failed to fread\n";
    delete [] RecBuffer;
    fclose(fp);
    return;
  }
  fclose(fp);
  if(ActualLength != RecLength) {
    cout << "SOIF::ParseRecords(): Failed to fread ";
    cout << RecLength << " bytes.  Actually read " << ActualLength;
    cout << " bytes - " << fn << "\n";
    delete [] RecBuffer;
    return;
  }

  RecBuffer[ActualLength]='\0'; // NULL-terminate the buffer for strfns

  Record.SetRecordStart(Start);
  // Record ends are inclusive: the offset of the last byte, not the length.
  Record.SetRecordEnd(ActualLength - 1);
  Db->DocTypeAddRecord(Record);

  // BUGFIX #1 (docs/BUG_CATALOG.md#doctypesoifcxx): RecBuffer was freed
  // on the early-error paths above (failed/short fread()) but never
  // here, on the normal success path -- a straightforward memory leak
  // on every file this function successfully processes. Same bug
  // already fixed in doctype/para.cxx's BUGFIX #2, confirmed there via
  // ASan and fixed identically here without re-deriving.
  delete [] RecBuffer;
}


// Reads NewRecord's bytes off disk (or, if RecordEnd is unset, treats
// the whole file as a single record), and parses either a leading
// "@FILE { <url>\n" line (mapped to a "url" field) or "name{len}:\t"
// attribute headers followed by exactly len bytes of value and a
// trailing '\n', up to the closing "}\n", adding one DF field per
// attribute to NewRecord's DFT.
void
SOIF::ParseFields(PRECORD NewRecord) {
  FILE 	*fp;
  STRING 	fn;
  GPTYPE 	RecStart;
  GPTYPE        RecEnd;
  GPTYPE        RecLength;
  GPTYPE        ActualLength;
  CHR 	*RecBuffer;
  CHR 	*file;


  // Open the file
  NewRecord->GetFullFileName(&fn);
  fp = fopen(fn, "rb");
  if (!fp) {
    cout << "SOIF::ParseRecords(): Failed to open file\n\t";
    // BUGFIX #3 (docs/BUG_CATALOG.md#doctypesoifcxx): `file` used to be
    // allocated unconditionally at the top of the function (before
    // this, now-removed, line) via `fn.NewCString()`, but was only
    // ever read here and at the other perror() call below -- and never
    // freed anywhere in the function, leaking on every single call.
    // Allocated lazily right where it's needed instead, and freed
    // immediately after use.
    file = fn.NewCString();
    perror(file);
    delete [] file;
    return;
  }

  // Determine the start and size of the record
  RecStart = NewRecord->GetRecordStart();
  RecEnd = NewRecord->GetRecordEnd();

  if (RecEnd == 0) {
    if(Fseek64(fp, 0L, SEEK_END) == -1) {
      cout << "SOIF::ParseRecords(): Seek failed - ";
      cout << fn << "\n";
      fclose(fp);
      return;	
    }
    RecStart = 0;
    RecEnd = Ftell64(fp);
    if(RecEnd == 0) {
      cout << "SOIF::ParseRecords(): Skipping ";
      cout << " zero-length record -" << fn << "...\n";
      fclose(fp);
      return;
    }
    RecEnd -= 1;
  }

  // Make two copies of the record in memory
  if(Fseek64(fp, (FOFF)RecStart, SEEK_SET) == -1) {
    cout << "SOIF::ParseRecords(): Seek failed - " << fn << "\n";
    fclose(fp);
    return;	
  }
  RecLength = RecEnd - RecStart + 1;

  RecBuffer = new CHR[RecLength + 1];
  if(!RecBuffer) {
    cout << "SOIF::ParseRecords(): Failed to allocate ";
    cout << RecLength + 1 << " bytes - " << fn << "\n";
    fclose(fp);
    return;
  }

  ActualLength = (GPTYPE)fread(RecBuffer, 1, RecLength, fp);
  if(ActualLength == 0) {
    cout << "SOIF::ParseRecords(): Failed to fread\n\t";
    file = fn.NewCString();
    perror(file);
    delete [] file;
    delete [] RecBuffer;
    fclose(fp);
    return;
  }
  fclose(fp);
  if(ActualLength != RecLength) {
    cout << "SOIF::ParseRecords(): Failed to fread ";
    cout << RecLength << " bytes.  Actually read " << ActualLength;
    cout << " bytes - " << fn << "\n";
    delete [] RecBuffer;
    return;
  }
  RecBuffer[RecLength]='\0';


  // Parse the record and add fields to record structure
  STRING FieldName;
  FC   fc;
  FCT *pfct;
  DF   df;
  DFT *pdft;
  CHR *p, *q;
  INT  val_start;
  INT  val_end=0;
  INT  val_len;
  DFD  dfd;

  pdft = new DFT();
  if(!pdft) {
    cout << "SOIF::ParseRecords(): Failed to allocate DFT - ";
    cout << fn << "\n";
    delete [] RecBuffer;
    return;
  }

  p = RecBuffer;
  while (*p != '\0') {
    CHR name[128], c;

    FieldName = "";
    if (strncmp(p, "@FILE { ", 8) == 0) {
      if ( (q = strchr(p, '\n')) == nullptr) {
        cout << "SOIF::ParseRecords(): Badly started record - ";
        cout << fn << "\n";
        // BUGFIX #2 (docs/BUG_CATALOG.md#doctypesoifcxx): this and the
        // two other early returns below this point freed RecBuffer but
        // never pdft (allocated above the loop via `new DFT()`) -- a
        // memory leak on malformed input reaching any of these three
        // error paths.
        delete pdft;
        delete [] RecBuffer;
        return;
      }
      val_start = (p - RecBuffer) + 8;
      val_end = q - RecBuffer;
      val_len = val_end - val_start;
      strcpy (name, "url");
    }
    else if (sscanf(p, "%127[^{:\n \t]{%u}:%c", name, &val_len, &c) == 3 &&
	     c == '\t' && val_len >= 0 &&
	     val_len < (RecBuffer + RecLength) - strchr(p, '\t')) {
      // BUGFIX #4 (docs/BUG_CATALOG.md#doctypesoifcxx): a length of 2^31 or
      // more became negative, and passed the check.
      name[127] = '\0';
      val_start = strchr(p, '\t') - RecBuffer + 1;
      val_end = val_start + val_len;
    }
    else {
      if (strcmp (p, "}\n") != 0) {
        cout << "SOIF::ParseRecords(): Badly ended record - ";
        cout << fn << "\n";
        delete pdft;
        delete [] RecBuffer;
        return;
      }
      break;
    }

    // We have a attr/val pair
#define UnifiedName(tag) (tag) /* for now */
    const CHR *unified_name = UnifiedName(name);
    FieldName = unified_name ? unified_name: "Misc";
    dfd.SetFieldName(FieldName);
    Db->DfdtAddEntry(dfd);
    // val_end is one past the value; field ends are inclusive.
    fc.SetFieldStart(val_start);
    fc.SetFieldEnd(val_end - 1);
    pfct = new FCT();
    pfct->AddEntry(fc);
    df.SetFct(*pfct);
    df.SetFieldName(FieldName);
    if (val_end > val_start) {  // an empty value has no extent to index
      pdft->AddEntry(df);
    }
    delete pfct;

    if (RecBuffer[val_end] != '\n') {
      cout << "SOIF::ParseRecords(): Badly formatted record (missing nl) - ";
      cout << fn << "\n";
      delete pdft;
      delete [] RecBuffer;
      return;
    }

    p = RecBuffer + val_end + 1;

    // cout << "Added attr[" << FieldName << "]/val[" << val_start << "," << val_end << "]\n";

  }

  NewRecord->SetDft(*pdft);
  delete pdft;
  delete [] RecBuffer;

}


void 
SOIF::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		     STRING* StringBufferPtr) {
  *StringBufferPtr = "";

  // rationale:  If an F present, dump the whole buffer.
  // Otherwise, if there are fields, then on any othjer present
  // return the "title" field value.

  if (ElementSet.Equals("F")) {
    ResultRecord.GetRecordData(StringBufferPtr);
    return;
  }
  if (!ElementSet.Equals("B")) {
    DOCTYPE::Present(ResultRecord, ElementSet, StringBufferPtr);
    return;
  }
  if (Db->DfdtGetTotalEntries() == 0) {
    return;
  }
  STRING FieldName;
  FieldName = "title";

  Db->GetFieldData(ResultRecord, FieldName, StringBufferPtr);
}


SOIF::~SOIF() {
}
