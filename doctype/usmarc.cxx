// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*
File:        usmarc.cxx
Version:     1
Description: class USMARC - MARC records for library use
Author:      Erik Scott, Scott Technologies, Inc.

Modified by Bjorn L. Thordarson
  Added more fine grained indexing support. We can now index agains $t fields and specific subfields

*/

#include <ctype.h>
#include "isearch.hxx"
#include "common.hxx"
#include "marc.hxx"
#include "usmarc.hxx"
#include "defs.hxx"  // to get record syntaxes

#define EOL "\n";

#define END_OF_RECORD 0x1d
#define END_OF_FIELD 0x1e
#define START_OF_SUBFIELD 0x1f
#define MARC_LEADER_LENGTH 24

CHR *RecBuffer;
GPTYPE marcNumDirEntries;
GPTYPE marcRecordLength;
GPTYPE marcBaseAddr;
static GPTYPE RecBufferLength;	// without the 0 at the end

marc_dir_entry *marcDir;

USMARC::USMARC(PIDBOBJ DbParent) 
  : DOCTYPE(DbParent) 
{
}

struct ParseEntry
{
  const char *field;
  const char *subfield;
  const char *tag;
  const char *name;
};

// Maps a character string representation of a marc field
// number to a field name that would be sensible to ordinary,
// unsophisticated users.  These users have a bibliographic vocabulary that
// contains "author", "subject", "title", and little else.  They couldn't
// care less if the author was a 110 corporate author or a 111 meeting name
// author, especially since something like proceedings of the world wide web
// consortium, for example, could very easily go either way.
// Real Librarians(TM) will want to do some hacking in here. :-)
const ParseEntry ParseData[] = 
{
  // Ordaleit
  { "11*", "**", "*", "Ordaleit" },
  { "3**", "**", "*", "Ordaleit" },
  { "5**", "**", "*", "Ordaleit" },
  { "6**", "**", "*", "Ordaleit" },
  { "71*", "**", "*", "Ordaleit" },
  { "8**", "**", "*", "Ordaleit" },

  // Title
  { "24*", "**", "a", "title" },
  { "24*", "**", "b", "title" },
  { "24*", "**", "h", "title" },
  { "24*", "**", "i", "title" },
  { "24*", "**", "j", "title" },
  { "24*", "**", "k", "title" },
  { "4**", "**", "a", "title" },
  { "4**", "**", "b", "title" },
  { "4**", "**", "l", "title" },
  { "505", "**", "t", "title" },
  { "74*", "**", "a", "title" },

  // Adfong/ferill/thydingar
  { "700", "*1", "a", "Adfong" },
  { "700", "*1", "b", "Adfong" },
  { "700", "*1", "h", "Adfong" },
  { "700", "*1", "y", "Adfong" },

  // Author
  { "100", "*0", "a", "author" },
  { "100", "*0", "b", "author" },
  { "100", "*0", "h", "author" },
  { "700", "*0", "a", "author" },
  { "700", "*0", "b", "author" },
  { "700", "*0", "h", "author" },
  // The second indicator is blank in today's records.
  { "100", "* ", "a", "author" },
  { "700", "* ", "a", "author" },
  
  // Efnisord
  { "655", "00", "*", "subject" },
  { "655", "09", "*", "subject" },
  { "659", "00", "*", "subject" },
  { "600", "**", "*", "subject" },
  { "610", "**", "*", "subject" },
  { "650", "**", "*", "subject" },
  { "651", "**", "*", "subject" },

  // Bokmenntaform
  { "655", "09", "*", "Bokmenntaform" },

  { "001", "**", "*", "Control-number-local" },
  { "010", "**", "*", "lccn" },
  { "020", "**", "*", "isbn" },
  { "022", "**", "*", "issn" },
  { "082", "**", "*", "dewey" },
  { "260", "**", "*", "publisher" },
  { "500", "**", "*", "note" },
  { "535", "**", "*", "Identifier-authority/format" },
  { "593", "**", "*", "Author-name" },
  { "972", "**", "*", "Classification-local" }
};

int ParseEntries = sizeof(ParseData) / sizeof(ParseEntry);

// Splits FileRecord's underlying file into one RECORD per MARC record,
// using each record's own 5-byte leading length field (the MARC21
// "Leader") to jump straight to the next one, and adds each to Db via
// DocTypeAddRecord().
void
USMARC::ParseRecords(const RECORD& FileRecord)
{
  // Finding the range of a MARC record is easy:  The first five bytes of any
  // record MARC record contains a zero-filled representation of the record
  // length.  We assume that your files will consist of a bunch of MARC
  // records concatenated into one big file, so we:
  //   while not end of file do
  //       read five bytes
  //       make an int out of them
  //       indicate that range as a record
  //       increment the file pointer to the start of the next record.
  //   done

  STRING fn;
  FileRecord.GetFullFileName (&fn);
  PFILE fp = fopen (fn, "rb");
  if (!fp) {
      cout << "Could not access '" << fn << "'" << EOL;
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

  FOFF RS = 0;         // we also know the first record will begin @ 0.
  
  if(Fseek64(fp, 0, SEEK_END) == -1) {
    cout << "USMARC::ParseRecords(): Seek failed - " << fn << "\n";
    fclose(fp);
    return;
  }
  const FOFF FileLength = Ftell64(fp);
  if(Fseek64(fp, 0, SEEK_SET) == -1) {
    cout << "USMARC::ParseRecords(): Seek failed - " << fn << "\n";
    fclose(fp);
    return;
  }

  int marcLength;
  char LenBuff[6];
  LenBuff[5] = '\0';

  while(fread(LenBuff, sizeof(char), 5, fp) == 5) {
    marcLength = atoi(LenBuff);

    if (marcLength < MARC_LEADER_LENGTH) {
      cout << "Something went awry trying to read MARC record Length in "
	   << fn << " \n";
      // BUGFIX #4 (docs/BUG_CATALOG.md#doctypeusmarccxx): fp was never
      // closed anywhere in this function -- not on this or the other
      // early-return error path, and not on the normal end-of-loop
      // completion either. A real file-descriptor leak on every call.
      fclose(fp);
      return;
    }

    // else we must have a valid marcLength now, so lets burn some characters
    if (Fseek64(fp, marcLength - 5, SEEK_CUR) < 0) {
      cout << "Something went awry trying to read MARC record"
	   << fn << " \n";
      fclose(fp);
      return;
    }

    // BUGFIX #11 (docs/BUG_CATALOG.md#doctypeusmarccxx): a last record that is
    // cut off ended the whole run of Iindex. Take what there is of it.
    if (RS + marcLength > FileLength) {
      cout << "The last MARC record in " << fn << " is cut off." << endl;
      marcLength = (int)(FileLength - RS);
    }

    Record.SetRecordStart(RS);
    Record.SetRecordEnd ((RS+marcLength)-1);

    Db->DocTypeAddRecord(Record);
    RS = RS+marcLength;
  }
  fclose(fp);
}

// Reads NewRecord's bytes off disk (or, if RecordEnd is unset, treats
// the whole file as a single record) into the global RecBuffer, ready
// for readMarcStructure() to parse the MARC directory out of.
void
USMARC::readFileContents(PRECORD NewRecord)
{
  STRING fn;
  PCHR   file;
  PFILE  fp;

  // BUGFIX #3 (docs/BUG_CATALOG.md#doctypeusmarccxx): RecBuffer is a
  // global (see its declaration in doctype/usmarc.hxx). Freeing any
  // previous allocation and marking it invalid up front, before any of
  // this function's several early-return paths below can run, fixes
  // two distinct problems at once:
  //  - A leak across any multi-record MARC batch (the normal case for
  //    this DOCTYPE): ParseFields() runs once per record while
  //    ParseWords() (which frees RecBuffer) may not run again until
  //    much later, for a different record, by which time the next
  //    ParseFields() call used to have already overwritten the global
  //    pointer with no free in between.
  //  - readMarcStructure() (this function's only caller) used to
  //    proceed unconditionally after calling this, even when it failed
  //    and left RecBuffer pointing at stale data from an earlier call
  //    (or nothing at all) -- confirmed via a real crash: a
  //    before-this-fix test with a nonexistent file segfaulted in
  //    readRecordLength() dereferencing a null RecBuffer. Setting
  //    RecBuffer to nullptr here first, and *only* replacing it with a
  //    real allocation on the success path further down, gives
  //    readMarcStructure() a reliable "did this actually work" signal
  //    to check for that crash's real fix (see there).
  // `delete [] RecBuffer;` on an already-null global (its zero-
  // initialized starting value, or after a previous call's own
  // ParseWords() cleanup) is a well-defined no-op either way.
  delete [] RecBuffer;
  RecBuffer = nullptr;

  NewRecord->GetFullFileName(&fn);
  fp = fopen(fn, "rb");
  if (!fp) {
    cout << "USMARC::ParseRecords(): Failed to open file\n\t";
    // BUGFIX #5 (docs/BUG_CATALOG.md#doctypeusmarccxx): `file` (a
    // NewCString() copy of the path, used only for perror()) used to be
    // allocated unconditionally at the top of the function but never
    // freed anywhere -- leaking on every single call. Same bug already
    // fixed in doctype/soif.cxx's BUGFIX #3; fixed identically here:
    // allocated lazily right where it's needed, freed immediately after.
    file = fn.NewCString();
    perror(file);
    delete [] file;
    return;
  }
  // Determine the start and size of the record
  GPTYPE RecStart = NewRecord->GetRecordStart();
  GPTYPE RecEnd = NewRecord->GetRecordEnd();
  GPTYPE RecLength;

  if (RecEnd == 0) {
    if(Fseek64(fp, 0L, SEEK_END) == -1) {
      cout << "USMARC::ParseRecords(): Seek failed - ";
      cout << fn << "\n";
      fclose(fp);
      return;
    }
    RecStart = 0;
    RecEnd = Ftell64(fp);
    if(RecEnd == 0) {
      cout << "USMARC::ParseRecords(): Skipping ";
      cout << " zero-length record -" << fn << "...\n";
      fclose(fp);
      return;
    }
    //RecEnd -= 1;
  }
  if(Fseek64(fp, (FOFF)RecStart, SEEK_SET) == -1) {
    cout << "USMARC::ParseRecords(): Seek failed - " << fn << "\n";
    fclose(fp);
    return;
  }
  RecLength = RecEnd - RecStart;

  RecBuffer = new CHR[RecLength + 1];
  if(!RecBuffer) {
    cout << "USMARC::ParseRecords(): Failed to allocate ";
    cout << RecLength + 1 << " bytes - " << fn << "\n";
    fclose(fp);
    return;
  }

  GPTYPE ActualLength = (GPTYPE)fread(RecBuffer, 1, RecLength, fp);
  if(ActualLength == 0) {
    cout << "USMARC::ParseRecords(): Failed to fread\n\t";
    cout << "RecLength is: " << RecLength << endl;
    file = fn.NewCString();
    perror(file);
    delete [] file;
    delete [] RecBuffer;
    RecBuffer = nullptr;
    fclose(fp);
    return;
  }
  fclose(fp);
  if(ActualLength != RecLength) {
    cout << "USMARC::ParseRecords(): Failed to fread ";
    cout << RecLength << " bytes.  Actually read " << ActualLength;
    cout << " bytes - " << fn << "\n";
    delete [] RecBuffer;
    RecBuffer = nullptr;
    return;
  }

  RecBuffer[RecLength]='\0';
  RecBufferLength = RecLength;
}


int
USMARC::readRecordLength(void) 
{
  char lenstr[6];
  for (int i = 0; i < 5; i++) lenstr[i] = RecBuffer[i];
  lenstr[5] = '\0';
  return atoi(lenstr);
}

int
USMARC::readBaseAddr(void) 
{
  char lenstr[6];
  for (int i = 12; i < 17; i++) lenstr[i-12] = RecBuffer[i];
  lenstr[5] = '\0';
  return atoi(lenstr);
}

// Calls readFileContents() to load the record, then parses the MARC21
// directory (the fixed-width field/length/offset entries between the
// leader and the base address) into the global marcDir array, one
// entry per field present in the record, including each field's
// subfield-indicator letters when it has any.
void
USMARC::readMarcStructure(PRECORD NewRecord)
{
  // Same leak fixed for RecBuffer inside readFileContents() (BUGFIX
  // #3): marcDir is also a global, reassigned below without freeing
  // the prior allocation unless done up front here, before any early
  // return (including the one right after readFileContents(), just
  // below) can skip past the reallocation further down. `delete []` on
  // a still-null global is a safe no-op.
  delete [] marcDir;
  marcDir = nullptr;

  readFileContents(NewRecord);
  // BUGFIX #3, continued: readFileContents() has several early-return
  // paths (file won't open, seek fails, empty file, allocation fails,
  // short read) and used to leave no way to tell them apart from
  // success -- this function proceeded regardless, and
  // readRecordLength()/readBaseAddr() immediately dereferenced
  // RecBuffer, which readFileContents() now leaves reliably nullptr on
  // any failure. Confirmed via a real crash before this check existed:
  // a test with a nonexistent file segfaulted right here.
  // marcNumDirEntries = 0 makes every caller's own directory loop
  // (ParseFields(), ParseWords()) safely do nothing for a record that
  // couldn't be read.
  if (RecBuffer == nullptr) {
    marcNumDirEntries = 0;
    return;
  }
  marcNumDirEntries = 0;
  if (RecBufferLength < MARC_LEADER_LENGTH) return;
  marcRecordLength = readRecordLength(); // set global "marcRecordLength"
  marcBaseAddr = readBaseAddr();         // set global "marcBaseAddr"

  // BUGFIX #10 (docs/BUG_CATALOG.md#doctypeusmarccxx): the numbers in the
  // record were believed. One that says that its fields begin at 99999 has
  // thousands of directory entries behind its end, and one that says 0 had
  // more than there is memory for. Entries outside the record are left out,
  // and fields that go beyond its end are cut there.
  if (marcBaseAddr <= MARC_LEADER_LENGTH || marcBaseAddr > RecBufferLength) return;
  const GPTYPE Entries = (marcBaseAddr - MARC_LEADER_LENGTH - 1) / 12;
  marcDir = new marc_dir_entry[Entries];

  for (GPTYPE i = 0; i < Entries; i++) {
    // An entry has the field (3 bytes), its length (4 bytes), and where it
    // starts, relative to marcBaseAddr (5 bytes).
    const CHR* Entry = RecBuffer + MARC_LEADER_LENGTH + i*12;
    marc_dir_entry& Dir = marcDir[marcNumDirEntries];
    memcpy(Dir.field, Entry, 3);
    Dir.field[3] = '\0';
    memcpy(Dir.length, Entry + 3, 4);
    Dir.length[4] = '\0';
    memcpy(Dir.offset, Entry + 7, 5);
    Dir.offset[5] = '\0';

    const int Length = atoi(Dir.length), Offset = atoi(Dir.offset);
    if (Length < 1 || Offset < 0 || marcBaseAddr + Offset >= RecBufferLength) continue;
    const GPTYPE Start = marcBaseAddr + Offset;
    if (Start + Length > RecBufferLength)
      snprintf(Dir.length, sizeof(Dir.length), "%d", (int)(RecBufferLength - Start));

    // We now read the subfield... There is only a subfield if it has the following format digit, digit, 0x1f
    Dir.subfield[0] = '\0';
    Dir.subfield[1] = '\0';
    Dir.subfield[2] = '\0';
    if (Start + 2 < RecBufferLength && RecBuffer[Start + 2] == START_OF_SUBFIELD) {
      Dir.subfield[0] = RecBuffer[Start];
      Dir.subfield[1] = RecBuffer[Start + 1];
    }
    marcNumDirEntries++;
  }
}


// The function usefulMarcField is used to decide if you want to index a given
// field. It should be used by both ParseFields and ParseWords, since it's
// a bad idea to have a field with no words or words without a field.
// The idea is that we will pass in a field as a null-terminated string, 
// like "110", and the function will return 0 is we should ignore it and non-0
// if we should index it.  For now, I'm going to say "index everything" even
// though that isn't the best policy.

int 
USMARC::usefulMarcField(const char *fieldStr)
{
  return 1;
}

int
USMARC::compareReg(const char *s1 , const char *s2) {
  if (s1 == nullptr || s2 == nullptr) { // FIXME: Think out behavior if this happens
  }

  if (*s2 == '\0')
    return 1;      // An empty match string matches everything

  if (*s1 == '\0') {
    for (unsigned int i = 0; i < strlen(s2); i++) {
      if (s2[i] != '*')
	return 0;  // Return false, empty string does not match a specified tag
    }
    return 1;      // Empty string matches all * strings though
  }

  for (unsigned int i = 0; i < strlen(s2); i++) {
    if (s2[i] != '*' && s2[i] != s1[i])
      return 0;    // No match
  }

  return 1;         // We have a match!
}

// Scans forward from pos (updated in place) within one MARC field's
// bytes for the next START_OF_SUBFIELD-delimited subfield tag, filling
// tagPos/tagLength with that subfield's content span and returning its
// one-character tag letter, or 0x00 if the field's END_OF_FIELD (or,
// defensively, RecBuffer's own null terminator -- see BUGFIX #6) is
// reached first.
char
USMARC::findNextTag(char *RecBuffer, int &pos, int &tagPos, int &tagLength)
{
  char tag;

  if (RecBuffer[pos] == END_OF_FIELD) // End of field marker?
    return 0x00;

  // BUGFIX #6 (docs/BUG_CATALOG.md#doctypeusmarccxx): neither scan loop
  // here checked for the buffer's own null terminator
  // (readFileContents() always sets RecBuffer[RecLength] = '\0'), only
  // for END_OF_FIELD/START_OF_SUBFIELD -- for a malformed/corrupted MARC
  // record missing one of those delimiters where expected, the scan ran
  // straight past the end of the allocated buffer with no bound at all,
  // a real heap-buffer-overflow read. Stopping at '\0' too keeps the
  // scan within the buffer's real allocation; a field that runs into the
  // terminator without a proper delimiter is treated as ending there,
  // the same safe fallback as running into a genuine END_OF_FIELD.
  while (RecBuffer[pos] != END_OF_FIELD && RecBuffer[pos] != START_OF_SUBFIELD &&
	 RecBuffer[pos] != '\0')
    pos++;

  if (RecBuffer[pos] != START_OF_SUBFIELD) {
    pos++;
    return 0x00;
  }
  else {            // We have found a tag
    pos++;
    tag = RecBuffer[pos];
    if (tag == '\0') return 0x00;	// BUGFIX #10: the end of the record
    pos++;
    tagPos = pos;
                    // Calculate length of field
    tagLength = 0;
    while (RecBuffer[pos] != START_OF_SUBFIELD && RecBuffer[pos] != END_OF_FIELD &&
	   RecBuffer[pos] != '\0') {
      tagLength++;
      pos++;
    }

    return tag;
  }
}

void
USMARC::addSearchEntry(PDFT pdft, STRING fieldName, int fieldStart, int fieldEnd)
{
  // The following three data items can be static at the cost of a little
  // more memory giving increased speed because we will only call the
  // constructor once in that case.
  static FC fc;
  static DF df;
  static DFD dfd;

  PFCT pfct;
  dfd.SetFieldName(fieldName);
  Db->DfdtAddEntry(dfd);
  fc.SetFieldStart(fieldStart);
  fc.SetFieldEnd(fieldEnd);
  pfct = new FCT();
  pfct->AddEntry(fc);
  df.SetFct(*pfct);
  df.SetFieldName(fieldName);
  pdft->AddEntry(df);
  delete pfct;
}

// Builds NewRecord's DFT from the MARC directory (readMarcStructure()):
// every field is indexed once under its raw MARC tag (e.g. "245"), and
// again under each friendlier name ParseData[] maps it to (matching on
// field number, subfield, and optionally a specific subfield tag
// letter), e.g. "title". RecBuffer/marcDir stay allocated for the
// ParseWords() call expected to follow for this same record.
void
USMARC::ParseFields(PRECORD NewRecord)
{
  // Right now, we're just going to call readMarcStructure()
  // and use this to debug that.  Joy joy.
  readMarcStructure(NewRecord);

  // Now the strategy is:
  // for each dir entry,
  //    check to see if we should add this field
  //    if so, add it as its MARC field number (like 110 for corp author)
  //    check to see if that field has been given a name (like "author").
  //      if so, then add it again using the name we give it.
  PDFT pdft = new DFT();
  if(!pdft) {
    cout << "USMARC::ParseRecords(): Failed to allocate DFT \n";
    delete [] RecBuffer;
    delete [] marcDir;
    RecBuffer = nullptr;
    marcDir = nullptr;
    return;
  }

  for (unsigned int i = 0; i < marcNumDirEntries; i++) {
    if (usefulMarcField(marcDir[i].field)) { // is it a field we're interested in?
      int fieldLength = atoi(marcDir[i].length);
      int fieldOffset = atoi(marcDir[i].offset);
      int fieldPos = fieldOffset+marcBaseAddr;
      int tagPos, tagLength;
      char tag;
 
      // We always index the first by the field name (ie. 100, 245 and soforth).
      addSearchEntry(pdft, marcDir[i].field, fieldPos, fieldPos + fieldLength-1);

      for (int j = 0; j < ParseEntries; j++) {
	if ( compareReg(marcDir[i].field, ParseData[j].field) &&
	     compareReg(marcDir[i].subfield, ParseData[j].subfield)) {
	  // Ok we have matched the field and subfield... We are now searching for a specific tag
	  // First we need to see if that tag exists and if so we find the span of it.

	  if (*ParseData[j].tag == '*')
	    addSearchEntry(pdft, ParseData[j].name, fieldPos, fieldPos + fieldLength-1);
	  else {
	    // BUGFIX #9 (docs/BUG_CATALOG.md#doctypeusmarccxx): this used
	    // to pass fieldPos itself (by reference) to findNextTag(),
	    // which mutates it -- so once one ParseData[] entry's subfield
	    // search advanced fieldPos, the *next* matching entry's search
	    // (many fields match several entries at once, e.g. all six
	    // "24*"/title entries for subfield letters a/b/h/i/j/k) resumed
	    // from wherever the previous search left off, not from the
	    // field's own true start. Confirmed via a real ASan heap-
	    // buffer-overflow: with BUGFIX #6 alone (bounding each
	    // individual findNextTag() scan), a malformed field could still
	    // walk `pos` one byte further past the buffer on each
	    // successive j-iteration's call, eventually exceeding even that
	    // per-call safety net. Fixed with a fresh scan cursor, reset to
	    // the field's real start for every ParseData[] entry, leaving
	    // fieldPos itself (used by the wildcard-tag addSearchEntry()
	    // call above) untouched.
	    int scanPos = fieldPos;
	    // BUGFIX #13 (docs/BUG_CATALOG.md#doctypeusmarccxx): the loop stopped
	    // at the first other subfield, so only $a ever became a field with a
	    // name, and title/ did not find a word of the subtitle in $b.
	    while((tag = findNextTag(RecBuffer, scanPos, tagPos, tagLength)) != '\0')
	      if (tag == *ParseData[j].tag && tagLength > 0)
	      // BUGFIX #7 (docs/BUG_CATALOG.md#doctypeusmarccxx): this used
	      // to be `tagPos, tagPos + tagLength` -- an exclusive end,
	      // inconsistent with the other two addSearchEntry() call
	      // sites just above (both `fieldPos + fieldLength-1`,
	      // inclusive) and with FC's established inclusive-end
	      // convention elsewhere in this tree. tagLength is the
	      // subfield's real content length (findNextTag()'s own
	      // byte-counting loop), so the inclusive last index is
	      // tagPos + tagLength - 1; without the "-1", every subfield-
	      // tag-specific field (the common case -- most ParseData[]
	      // entries name a specific subfield letter) included one byte
	      // too many: the delimiter immediately following the content.
	      addSearchEntry(pdft, ParseData[j].name, tagPos, tagPos + tagLength - 1);
	  }
	}
      }
    }    // end of if usefulMarcField
  }       // end of for loop


  NewRecord->SetDft(*pdft);
  delete pdft;
}          // end of function


// BUGFIX #12 (docs/BUG_CATALOG.md#doctypeusmarccxx): takes out the leader, the
// directory, the indicators and the codes of the subfields too, none of which
// is part of the text. The code stood right
// before the first word of a subfield and became a part of it, so "Birds :
// $bhouse" was indexed as "birds" and "bhouse".
void
USMARC::ReplaceWithSpace(PCHR data, INT length)
{
  CHR* End = (CHR*)memchr(data, END_OF_FIELD, length);
  if (End)
    memset(data, ' ', End - data);
  for (INT i = 0; i < length; i++) {
    if (data[i] == START_OF_SUBFIELD && i + 1 < length)
      data[i + 1] = ' ';
    else if (data[i] == END_OF_FIELD && i + 3 < length &&
	     data[i + 3] == START_OF_SUBFIELD)
      data[i + 1] = data[i + 2] = ' ';
  }
  DOCTYPE::ReplaceWithSpace(data, length);
}


// Walks the same field ranges ParseFields() indexed (via marcDir, still
// populated from that call) for indexable words, skipping stop words
// and each field's leading two-character subfield indicator, filling
// GpBuffer with each word's start position. Frees the globals
// ParseFields() allocated (RecBuffer/marcDir) once done, since this is
// expected to be the last call for this record -- see BUGFIX #3.
GPTYPE
USMARC::ParseWords(CHR* DataBuffer, INT DataLength, INT DataOffset,
			  GPTYPE* GpBuffer, INT GpLength)
{
  INT GpListSize = 0;
  INT Position = 0;
  INT fieldLength, fieldOffset;
  INT endingPosition;

  for (unsigned int i = 0; i < marcNumDirEntries; i++) {
    fieldLength = atoi(marcDir[i].length);
    fieldOffset = atoi(marcDir[i].offset);

    Position = marcBaseAddr + fieldOffset; // beginning of marc field

    if (fieldLength > 2 && RecBuffer[Position + 2] == START_OF_SUBFIELD)
      Position += 2;                // the +2 is to skip the two-character "indicator" at the front of some USMARC fields.

    endingPosition = fieldOffset + marcBaseAddr + fieldLength -2;  // we don't need the trailer field delimiter, either.

    while (Position < endingPosition) {
      if (RecBuffer[Position] == START_OF_SUBFIELD) {
	Position += 2; // skip over the subfield indicator
      }

      while ( (Position < endingPosition) && 
	      (!IsAlnum(DataBuffer[Position])) ) {
	Position++;
      }

      // BUGFIX #2 (docs/BUG_CATALOG.md#doctypeusmarccxx): this passed
      // DataLength (the full buffer length), not DataLength - Position
      // (the remaining length from here) -- every sibling ParseWords()
      // (doctype.cxx, taglist.cxx) correctly subtracts Position.
      // INDEX::IsStopWord() (src/index.cxx) uses this as a hard read
      // bound for its own alphanumeric scan, *and* temporarily writes a
      // '\0' at WordStart[WordLength] partway through -- so passing too
      // large a bound here meant both an out-of-bounds read and a
      // potential out-of-bounds write, confirmed by reading that
      // function's actual implementation rather than assuming.
      if ( (Position < endingPosition) &&
	   (!(Db->IsStopWord(DataBuffer + Position, DataLength - Position))) ) {
	// BUGFIX #1 (docs/BUG_CATALOG.md#doctypeusmarccxx): GpLength (the
	// caller-provided capacity of GpBuffer) was never checked before
	// this write -- confirmed unused anywhere in this function via
	// -Wunused-parameter. Every sibling ParseWords() (doctype.cxx,
	// taglist.cxx) guards the equivalent write with `GpListSize >=
	// GpLength`; this one had no guard at all, an unconditional
	// heap-buffer-overflow write on any record with more indexable
	// words than the caller's buffer could hold. Fixed with the same
	// guard and (GPTYPE)-1 sentinel return already established in
	// doctype.cxx's BUGFIX #1 and taglist.cxx's BUGFIX #4 -- the
	// caller, INDEX::BuildGpList() (src/index.cxx), already knows how
	// to recover from it.
	if (GpListSize >= GpLength) {
	  // The record stays in memory: INDEX calls again with more room.
	  return (GPTYPE)-1;
	}
	GpBuffer[GpListSize++] = DataOffset + Position;
      }

      /*      int s = Position;
	      int e;*/

      while ( (Position < endingPosition) &&
	      (IsAlnum(DataBuffer[Position])) ) {
	Position++;
      }

      /*      e = Position;

       char *tmp = new char[e - s + 1];
       strncpy(tmp, DataBuffer + s, e - s);
       tmp[e - s] = 0x00;
       cerr << "DataBuffer: " << tmp << endl;
       delete []tmp;

       tmp = new char[e - s + 1];
       strncpy(tmp, RecBuffer + s, e - s);
       tmp[e - s] = 0x00;
       cerr << "RecBuffer:  " << tmp << endl;
       delete []tmp;*/

    } // end of while loop;
  } // end of for i in dir entries
   
  // before we leave, we should free some leaks (er, I mean, "blocks of memory")
  delete [] RecBuffer;
  delete [] marcDir;
  // BUGFIX #3 (docs/BUG_CATALOG.md#doctypeusmarccxx): nulling these
  // globals after freeing them (here and at the overflow return above)
  // is what makes readFileContents()'s/readMarcStructure()'s own
  // BUGFIX #3 fix safe -- see there for the full explanation.
  RecBuffer = nullptr;
  marcDir = nullptr;

  return GpListSize;
}	// Return # of GP's added to GpBuffer

void 
USMARC::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		STRING* StringBufferPtr) 
{
  STRING RecSyntax;
  RecSyntax = SutrsRecordSyntax;
  Present(ResultRecord, ElementSet, RecSyntax, StringBufferPtr);
}

void 
USMARC::Present(const RESULT& ResultRecord, const STRING& ElementSet,
		     const STRING& RecordSyntax, STRING* StringBufferPtr) 
{
  STRING myBuff;
  ResultRecord.GetRecordData(&myBuff);
  // The file is gone, which GetRecordData() has said. This is no bad record.
  if (myBuff.GetLength() == 0) {
    *StringBufferPtr = "";
    return;
  }

  MARC *m;
  STRING outputBuff;

  if (RecordSyntax == UsmarcRecordSyntax) {
    // hey, if they want MARC, just shove it at 'em.  They'll figure it out.
    *StringBufferPtr = myBuff;
    return;  // don't forget to bail out now.

  } else if (RecordSyntax == HtmlRecordSyntax) {
    m = new MARC(myBuff);
    if (ElementSet.Equals("B")) {
      m->SetDisplayFormat(MARC_FORMAT_TITLE);         // = 4
      m->Print(&outputBuff);
      delete m;
      *StringBufferPtr = HtmlText(Readable(myBuff, outputBuff).c_str());

    } else {
	m->Print(&outputBuff);
	delete m;
	*StringBufferPtr = "<pre>\n";
	StringBufferPtr->Cat(HtmlText(Readable(myBuff, outputBuff).c_str()));
	StringBufferPtr->Cat("</pre>");
    }

  } else { // default to SUTRS, the Z39.50-compliant way to say "ASCII".
    m = new MARC(myBuff);
    if (ElementSet.Equals("B")) {
      m->SetDisplayFormat(MARC_FORMAT_TITLE);         // = 4
    }
    m->Print(&outputBuff);
    delete m;
    *StringBufferPtr = Readable(myBuff, outputBuff).c_str();
  }

  return;
} 

USMARC::~USMARC() {
}


/// The accent of a MARC-8 byte, as AccentedLetter() wants it, or 0 if it has
/// another one.
static char
MarcAccent(const UCHR c) {
  static const char Signs[] = "`'^~=u.\"vr";		// from 0xE1
  if (c >= 0xE1 && c <= 0xEA) return Signs[c - 0xE1];
  switch (c) {
    case 0xEE: return 'H';
    case 0xF0: return 'c';
    case 0xF1: return 'k';
    case 0xF2: return 'd';
    case 0xF6: return 'b';
  }
  return '\0';
}


/// The text for a MARC-8 byte that is a letter or a sign of its own. The signs
/// that stand for letters of other alphabets, such as the Russian soft sign,
/// are left out: nobody types them. The others are no part of a word.
static std::string
MarcLetter(const UCHR c) {
  static const UINT4 Letters[] = {			// from 0xA1
    0x141, 0xD8, 0x110, 0xDE, 0xC6, 0x152, 0, ' ', ' ', ' ', ' ', 0x1A0, 0x1AF,
    0, ' ', 0, 0x142, 0xF8, 0x111, 0xFE, 0xE6, 0x153, 0, 0x131, ' ', 0xF0, ' ',
    0x1A1, 0x1B0 };
  std::string Result;
  UINT4 Letter = ' ';
  if (c == 0xC7) Letter = 0xDF;
  else if (c >= 0xA1 && c < 0xA1 + sizeof(Letters) / sizeof(Letters[0]))
    Letter = Letters[c - 0xA1];
  if (Letter != 0) AppendUtf8(Letter, &Result);
  return Result;
}


// BUGFIX #14 (docs/BUG_CATALOG.md#doctypeusmarccxx): library records that are
// not in UTF-8 are in MARC-8, where the accent comes before its letter. These
// were taken for ISO 8859-1, so neither "bibliotheque" nor the word with its
// accent found "Biblioth\xE1eque".
/// Finds the letters in a text that is in MARC-8.
static void
FindMarcLetters(const CHR* Text, const INT Length,
		std::vector<TEXTESCAPE>* Escapes) {
  const UCHR* const p = (const UCHR*)Text;
  std::vector<TEXTESCAPE> Found;
  // Some records are in ISO 8859-1 all the same. The bytes for its letters with
  // accents are then before a blank as well, or before a letter that does not
  // have the accent that they stand for here.
  size_t Right = 0, Wrong = 0;
  for (INT x = 0; x < Length; x++) {
    if (p[x] < 0x80) continue;
    const INT Bytes = Utf8Length(Text + x, (size_t)(Length - x));
    if (Bytes > 0) return;	// this is UTF-8
    if (p[x] < 0xE0) {
      if (p[x] < 0xA1 || p[x] > 0xC8) Wrong++;
      else Found.push_back({ x, 1, MarcLetter(p[x]) });
      continue;
    }
    // The first of several accents counts.
    const INT Start = x;
    const char Accent = MarcAccent(p[x]);
    while (x < Length && p[x] >= 0xE0) x++;
    if (x >= Length || !isalpha(p[x]) || p[x] >= 0x80) {
      Wrong++;
      x--;
      continue;
    }
    const UINT4 Letter = AccentedLetter(Accent, (char)p[x]);
    if (Accent != '\0' && Letter == 0) Wrong++;
    else Right++;
    std::string Meaning;
    AppendUtf8(Letter != 0 ? Letter : p[x], &Meaning);
    Found.push_back({ Start, x + 1 - Start, Meaning });
  }
  if (Wrong * 4 <= Right || (Wrong == 0 && !Found.empty()))
    Escapes->insert(Escapes->end(), Found.begin(), Found.end());
}


void
USMARC::FindEscapes(const CHR* Text, const INT Length,
		    std::vector<TEXTESCAPE>* Escapes) {
  // An "a" here says that the record is in UTF-8.
  if (Length < MARC_LEADER_LENGTH || Text[9] == 'a') return;
  FindMarcLetters(Text, Length, Escapes);
}


std::string
USMARC::Readable(const STRING& Record, const STRING& Text) {
  const std::string Raw((const CHR*)Text, Text.GetLength());
  std::vector<TEXTESCAPE> Letters;
  FindEscapes(Record, (INT)Record.GetLength(), &Letters);
  if (Letters.empty()) return Raw;
  Letters.clear();
  FindMarcLetters(Raw.data(), (INT)Raw.length(), &Letters);
  std::string Result;
  size_t At = 0;
  for (const TEXTESCAPE& Letter : Letters) {
    Result.append(Raw, At, Letter.Start - At);
    Result += Letter.Text;
    At = Letter.Start + Letter.Length;
  }
  return Result + Raw.substr(At);
}
