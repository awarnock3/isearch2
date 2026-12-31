/*@@@
File:		ftsindex.cxx
Description:	Class FTSINDEX - the word index kept in SQLite FTS5 (<stem>.fts)
@@@*/

#include <algorithm>
#include <map>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../vendor/sqlite/sqlite3.h"
#include "ftsindex.hxx"
#include "common.hxx"
#include "operator.hxx"
#include "sterm.hxx"
#include "stemfts.hxx"

// Changes whenever a database made before can no longer be read.
static const int FtsVersion = 1;

// A group "a near/5 b" becomes one search term: NearMark, the distance, and
// then each word or phrase after a NearSeparator.
static const char NearMark = '\002';
static const char NearSeparator = '\001';
// Before a word whose other forms will do too.
static const char FormsMark = '\003';

/// Prints what went wrong, and ends the program.
static void Fail(const char* What, sqlite3* Db) {
  fprintf(stderr, "FTS5 index: %s: %s\n", What, Db ? sqlite3_errmsg(Db) : "");
  exit(1);
}

/// The same text as a std::string.
static std::string Text(const STRING& Value) {
  CHR* Copy = Value.NewCString();
  std::string Result((const char*)Copy, (size_t)Value.GetLength());
  delete [] Copy;
  return Result;
}

/// Whether the text is valid UTF-8.
static GDT_BOOLEAN IsUtf8(const std::string& Value) {
  for (size_t x = 0; x < Value.size(); ) {
    const INT Bytes = Utf8Length(Value.data() + x, Value.size() - x);
    if (Bytes == 0) return GDT_FALSE;
    x += Bytes;
  }
  return GDT_TRUE;
}

/// FTS5 wants UTF-8. Text that is not is taken for Windows-1252, or ISO 8859-1,
/// in which many older documents are written. If Shift is given, it gets the
/// position of a character once for each byte that it takes more than before, so
/// that places can still be found.
static void MakeUtf8(std::string* Value, std::vector<int>* Shift = nullptr) {
  if (IsUtf8(*Value))
    return;
  std::string Result;
  Result.reserve(Value->size() + Value->size() / 8);
  for (size_t x = 0; x < Value->size(); x++) {
    const size_t Before = Result.size();
    AppendUtf8(Windows1252((UCHR)(*Value)[x]), &Result);
    if (Shift)
      Shift->insert(Shift->end(), Result.size() - Before - 1, (int)x);
  }
  Value->swap(Result);
}

/// Where a position is after MakeUtf8().
static INT8 Shifted(const std::vector<int>& Shift, const INT8 Position) {
  return Position +
    (std::lower_bound(Shift.begin(), Shift.end(), Position) - Shift.begin());
}

/// Puts the text that Escapes stand for in their place. Shift is from
/// MakeUtf8(). Removed gets the position of each byte that is left out, in the
/// text as it was before this.
static void PutEscapes(std::string* Value, const std::vector<TEXTESCAPE>& Escapes,
		       const std::vector<int>& Shift, std::vector<int>* Removed) {
  if (Escapes.empty())
    return;
  std::string Result;
  Result.reserve(Value->size());
  size_t Next = 0;
  for (const TEXTESCAPE& Escape : Escapes) {
    const size_t Start = (size_t)Shifted(Shift, Escape.Start);
    const size_t End = (size_t)Shifted(Shift, (INT8)Escape.Start + Escape.Length);
    Result.append(*Value, Next, Start - Next);
    Result += Escape.Text;
    for (size_t x = Start + Escape.Text.size(); x < End; x++)
      Removed->push_back((int)x);
    Next = End;
  }
  Result.append(*Value, Next, std::string::npos);
  Value->swap(Result);
}

/// Writes the letters that stand for two as those two, so that "soeur" and
/// "strasse" find them. FTS5 takes off accents, but does not do this. With
/// FOLD_STROKES, a letter with a stroke becomes the same letter with an accent.
/// Value is UTF-8, and no character moves: the new ones take as many bytes.
static void SplitLetters(std::string* Value, const LETTERFOLD Fold) {
  static const struct { const char *Letter, *New; LETTERFOLD Fold; } Letters[] = {
    { "\xC5\x93", "oe", FOLD_ACCENTS }, { "\xC5\x92", "OE", FOLD_ACCENTS },
    { "\xC3\xA6", "ae", FOLD_ACCENTS }, { "\xC3\x86", "AE", FOLD_ACCENTS },
    { "\xC3\x9F", "ss", FOLD_ACCENTS },
    // The capital sharp s takes three bytes: S, and an s with an accent.
    { "\xE1\xBA\x9E", "S\xC5\x9B", FOLD_ACCENTS },
    // The same letters as in WithoutStroke() in common.cxx: o, l, d, h, t, i
    // without a dot, eth and thorn.
    { "\xC3\xB8", "\xC3\xB3", FOLD_STROKES }, { "\xC3\x98", "\xC3\x93", FOLD_STROKES },
    { "\xC5\x82", "\xC4\xBA", FOLD_STROKES }, { "\xC5\x81", "\xC4\xB9", FOLD_STROKES },
    { "\xC4\x91", "\xC4\x8F", FOLD_STROKES }, { "\xC4\x90", "\xC4\x8E", FOLD_STROKES },
    { "\xC4\xA7", "\xC4\xA5", FOLD_STROKES }, { "\xC4\xA6", "\xC4\xA4", FOLD_STROKES },
    { "\xC5\xA7", "\xC5\xA5", FOLD_STROKES }, { "\xC5\xA6", "\xC5\xA4", FOLD_STROKES },
    { "\xC4\xB1", "\xC3\xAD", FOLD_STROKES },
    { "\xC3\xB0", "\xC4\x8F", FOLD_STROKES }, { "\xC3\x90", "\xC4\x8E", FOLD_STROKES },
    { "\xC3\xBE", "th", FOLD_STROKES }, { "\xC3\x9E", "TH", FOLD_STROKES }
  };
  for (size_t x = 0; x + 1 < Value->size(); x++) {
    const UCHR First = (UCHR)(*Value)[x];
    if (First != 0xC3 && First != 0xC4 && First != 0xC5 && First != 0xE1) continue;
    for (const auto& Entry : Letters) {
      const size_t Length = strlen(Entry.Letter);
      if (Entry.Fold > Fold || Value->compare(x, Length, Entry.Letter) != 0)
	continue;
      Value->replace(x, Length, Entry.New);
      x += Length - 1;
      break;
    }
  }
}

/// FTS5's own functions, such as its tokenizers.
static fts5_api* GetApi(sqlite3* Db) {
  fts5_api* Api = nullptr;
  sqlite3_stmt* Stmt = nullptr;
  if (sqlite3_prepare_v2(Db, "SELECT fts5(?1)", -1, &Stmt, 0) == SQLITE_OK) {
    sqlite3_bind_pointer(Stmt, 1, (void*)&Api, "fts5_api_ptr", nullptr);
    sqlite3_step(Stmt);
  }
  sqlite3_finalize(Stmt);
  if (!Api)
    Fail("FTS5 is missing in this SQLite", Db);
  return Api;
}


/// Value as a string in an FTS5 query. A * at the end stays outside of it.
static std::string Quoted(std::string Value) {
  const bool Truncated = (!Value.empty() && Value.back() == '*');
  if (Truncated)
    Value.pop_back();
  std::string Result = "\"";
  if (!Value.empty() && Value[0] == FormsMark) {
    Value.erase(0, 1);
    Result += StemMark;
  } else if (!Value.empty() && Value[0] == StemMark) {
    Value[0] = ' ';	// typed by the user
  }
  for (char c : Value) {
    if (c == '"') Result += ' ';
    else if (c != '\0') Result += c;
  }
  Result += Truncated ? "\" *" : "\"";
  return Result;
}


FTSINDEX::FTSINDEX(const PIDBOBJ DbParent, const STRING& NewFileName,
		   const LETTERFOLD Fold,
		   const STRING& StemLanguages)
  : INDEX(DbParent, NewFileName), Db(nullptr), Writing(GDT_FALSE),
    Letters(Fold), Stemming(Text(StemLanguages)),
    TokenizerArguments{"remove_diacritics", Fold ? "2" : "0",
		       "tokenchars", "_"},
    StmtText(nullptr), StmtExtent(nullptr) {
}


FTSINDEX::~FTSINDEX() {
  Close();
}


void
FTSINDEX::Close() {
  sqlite3_finalize(StmtText);
  sqlite3_finalize(StmtExtent);
  StmtText = StmtExtent = nullptr;
  if (Db && Writing && !sqlite3_get_autocommit(Db))
    Exec("COMMIT");
  sqlite3_close(Db);
  Db = nullptr;
  Writing = GDT_FALSE;
}


void
FTSINDEX::Exec(const char* Sql) {
  if (sqlite3_exec(Db, Sql, 0, 0, 0) != SQLITE_OK)
    Fail(Sql, Db);
}


sqlite3_stmt*
FTSINDEX::Prepare(const char* Sql) {
  sqlite3_stmt* Stmt = nullptr;
  if (sqlite3_prepare_v2(Db, Sql, -1, &Stmt, 0) != SQLITE_OK)
    Fail(Sql, Db);
  return Stmt;
}


// BUGFIX #2 (docs/BUG_CATALOG.md#srcftsindexcxx): without its file a search found
// nothing, and a damaged one ended the program without an answer.
sqlite3_stmt*
FTSINDEX::PrepareRead(const char* Sql) {
  sqlite3_stmt* Stmt = nullptr;
  if (sqlite3_prepare_v2(Db, Sql, -1, &Stmt, 0) != SQLITE_OK) ReadFailed();
  return Stmt;
}


bool
FTSINDEX::ReadRow(sqlite3_stmt* Stmt) {
  if (!Stmt) return false;
  const int Status = sqlite3_step(Stmt);
  if (Status != SQLITE_ROW && Status != SQLITE_DONE) ReadFailed();
  return Status == SQLITE_ROW;
}


void
FTSINDEX::ReadFailed() const {
  fprintf(stderr, "FTS5 index: %s: %s\n", Text(IndexFileName).c_str(),
	  sqlite3_errmsg(Db));
  SetDamaged("the list of words");
}


// Opens the index to change it, and makes it if there is none.
void
FTSINDEX::OpenWrite() {
  if (Db && Writing)
    return;
  Close();
  if (sqlite3_open(Text(IndexFileName).c_str(), &Db) != SQLITE_OK)
    Fail(Text(IndexFileName).c_str(), Db);
  if (!Stemming.empty() && AddStemTokenizer(GetApi(Db)) != SQLITE_OK)
    Fail("no tokenizer", Db);
  Writing = GDT_TRUE;
  sqlite3_busy_timeout(Db, 10000);
  // A power failure may damage the index, as it may the files of the other
  // engine. A program that stops half way does not.
  Exec("PRAGMA synchronous=OFF; PRAGMA cache_size=-32000; BEGIN IMMEDIATE");
  sqlite3_stmt* Stmt = Prepare("PRAGMA user_version");
  const int Version = (sqlite3_step(Stmt) == SQLITE_ROW)
    ? sqlite3_column_int(Stmt, 0) : 0;
  sqlite3_finalize(Stmt);
  if (Version == 0) {
    std::string Sql = "CREATE VIRTUAL TABLE words USING fts5(text, content='', "
      "contentless_delete=1, tokenize=\"";
    Sql += Stemming.empty() ? "unicode61" : STEM_TOKENIZER " '" + Stemming + "'";
    for (const char* Argument : TokenizerArguments)
      Sql += std::string(" '") + Argument + "'";
    Sql += "\")";
    Exec(Sql.c_str());
    Exec("CREATE TABLE field(id INTEGER PRIMARY KEY, name TEXT UNIQUE)");
    Exec("CREATE TABLE extent(field INTEGER, record INTEGER, words BLOB, "
	 "PRIMARY KEY(field, record)) WITHOUT ROWID");
    Exec(("PRAGMA user_version=" + std::to_string(FtsVersion)).c_str());
  } else if (Version != FtsVersion) {
    fprintf(stderr, "FTS5 index: made by another version of Isearch. "
	    "Index the documents again.\n");
    exit(1);
  }
  // Words are collected in memory before they are written.
  const INT8 Memory = Parent->GetIndexingMemory();
  if (Memory > 0)
    Exec(("INSERT INTO words(words, rank) VALUES('hashsize', " +
	  std::to_string(Memory) + ")").c_str());
}


GDT_BOOLEAN
FTSINDEX::OpenRead() {
  if (Db)
    return GDT_TRUE;
  if (sqlite3_open_v2(Text(IndexFileName).c_str(), &Db, SQLITE_OPEN_READONLY, 0)
      != SQLITE_OK) {
    ReadFailed();
    sqlite3_close(Db);
    Db = nullptr;
    return GDT_FALSE;
  }
  if (!Stemming.empty() && AddStemTokenizer(GetApi(Db)) != SQLITE_OK)
    Fail("no tokenizer", Db);
  sqlite3_busy_timeout(Db, 10000);
  sqlite3_stmt* Stmt = PrepareRead("PRAGMA user_version");
  const int Version = ReadRow(Stmt) ? sqlite3_column_int(Stmt, 0) : 0;
  sqlite3_finalize(Stmt);
  if (Version != FtsVersion) {
    fprintf(stderr, "FTS5 index: %s cannot be read by this version of Isearch. "
	    "Index the documents again.\n", Text(IndexFileName).c_str());
    SetDamaged("the list of words");
    Close();
    return GDT_FALSE;
  }
  // SQLite reads a last page that was cut off as if the rest of it were zeros,
  // and then finds nothing.
  Stmt = PrepareRead("PRAGMA page_size");
  const INT8 PageSize = ReadRow(Stmt) ? sqlite3_column_int64(Stmt, 0) : 0;
  sqlite3_finalize(Stmt);
  PFILE Fp = fopen(IndexFileName, "rb");
  if (Fp) {
    Fseek64(Fp, 0, SEEK_END);
    if (PageSize > 0 && Ftell64(Fp) % PageSize != 0)
      SetDamaged("the list of words");
    fclose(Fp);
  }
  if (!GetSearchError().empty()) {
    Close();
    return GDT_FALSE;
  }
  return GDT_TRUE;
}


// ---------------------------------------------------------------- Indexing

// The caller is about to turn everything but letters and digits into spaces
// and capitals into small letters. FTS5 does that itself, and better for
// languages other than English, so keep the text as it was.
void
FTSINDEX::KeepText(const RECORD& Record, const CHR* NewText, const INT Length) {
  Raw.assign((const char*)NewText, (size_t)Length);
  Escapes.clear();
  Parent->FindEscapes(Record, NewText, Length, &Escapes);
}


// Adds one record. Words has the positions, plus Offset, of the words that its
// document type wants to have indexed.
INT
FTSINDEX::AddText(const RECORD& Record, const GPTYPE Start, const CHR* Clean,
		  const INT Length, const GPTYPE* Words, const INT WordCount,
		  const GPTYPE Offset) {
  // The number of words that are kept in the caller's list: none.
  const INT Kept = 0;
  OpenWrite();
  if (Raw.size() > (size_t)sqlite3_limit(Db, SQLITE_LIMIT_LENGTH, -1) / 2) {
    fprintf(stderr, "FTS5 index: a record is too large (more than 500 MB).\n");
    exit(1);
  }

  // Take out the words that the document type left out, such as the tags of
  // some types. Words that are left out only for being very common stay: FTS5
  // has them too, and phrases need them. They go with the word before them.
  const CHARTABLE& Chars = CharTable();
  INT Next = 0;
  bool Keep = true;
  for (INT x = 0; x < Length; ) {
    if (!Chars.Alnum[(UCHR)Clean[x]]) {
      // DOCTYPE::ReplaceWithSpace() may have taken out letters.
      const UCHR c = (UCHR)Raw[x];
      if (!Keep || (c < 128 && isalnum(c))) Raw[x] = ' ';
      x++;
      continue;
    }
    INT End = x;
    while (End < Length && Chars.Alnum[(UCHR)Clean[End]])
      End++;
    while (Next < WordCount && Words[Next] < Offset + (GPTYPE)x)
      Next++;
    if (Next < WordCount && Words[Next] < Offset + (GPTYPE)End)
      Keep = true;
    else if (!IsStopWord((CHR*)Clean + x, End - x))
      Keep = false;
    if (!Keep)
      std::fill(Raw.begin() + x, Raw.begin() + End, ' ');
    x = End;
  }

  std::vector<int> Shift;
  std::vector<int> Removed;
  MakeUtf8(&Raw, &Shift);
  PutEscapes(&Raw, Escapes, Shift, &Removed);
  if (Letters)
    SplitLetters(&Raw, Letters);

  if (!StmtText)
    StmtText = Prepare("INSERT INTO words(rowid, text) VALUES(?1, ?2)");
  sqlite3_bind_int64(StmtText, 1, (sqlite3_int64)Start);
  sqlite3_bind_text(StmtText, 2, Raw.data(), (int)Raw.size(), SQLITE_STATIC);
  if (sqlite3_step(StmtText) != SQLITE_DONE)
    Fail("cannot add a record", Db);
  sqlite3_reset(StmtText);
  sqlite3_clear_bindings(StmtText);

  if (Record.DftRef().GetTotalEntries() > 0)
    AddExtents(Record, Start, Shift, Removed);
  return Kept;
}


/// Adds a number to a blob in as few bytes as it needs, seven bits in each.
static void PutNumber(std::string* Blob, unsigned Value) {
  while (Value >= 0x80) {
    *Blob += (char)(Value | 0x80);
    Value >>= 7;
  }
  *Blob += (char)Value;
}


/// Reads a number that PutNumber() has written, and moves p behind it.
static unsigned GetNumber(const unsigned char** p, const unsigned char* End) {
  unsigned Value = 0;
  for (int Bits = 0; *p < End && Bits < 32; Bits += 7) {
    const unsigned char c = *(*p)++;
    Value |= (unsigned)(c & 0x7F) << Bits;
    if (c < 0x80) break;
  }
  return Value;
}


/// The tokenizer calls this for each word. It notes where the word starts.
static int CollectWord(void* Starts, int, const char*, int, int Start, int) {
  ((std::vector<int>*)Starts)->push_back(Start);
  return SQLITE_OK;
}


// Stores where the text fields of the record in Raw are.
void
FTSINDEX::AddExtents(const RECORD& Record, const GPTYPE Start,
		     const std::vector<int>& Shift,
		     const std::vector<int>& Removed) {
  // Where each word begins, in bytes. The same tokenizer as in the table.
  std::vector<int> Starts;
  fts5_api* Api = GetApi(Db);
  fts5_tokenizer Functions;
  void* Data = nullptr;
  Fts5Tokenizer* Tokenizer = nullptr;
  if (Api->xFindTokenizer(Api, "unicode61", &Data, &Functions) != SQLITE_OK ||
      Functions.xCreate(Data, TokenizerArguments,
			sizeof(TokenizerArguments) / sizeof(char*),
			&Tokenizer) != SQLITE_OK)
    Fail("no tokenizer", Db);
  Functions.xTokenize(Tokenizer, &Starts, FTS5_TOKENIZE_DOCUMENT, Raw.data(),
		      (int)Raw.size(), CollectWord);
  Functions.xDelete(Tokenizer);

  // The number of the first word at or after a position in the document.
  auto WordAt = [&](const INT8 Position) {
    INT8 Moved = Shifted(Shift, Position);
    Moved -= std::lower_bound(Removed.begin(), Removed.end(), Moved) -
      Removed.begin();
    return (int)(std::lower_bound(Starts.begin(), Starts.end(), Moved) -
		 Starts.begin());
  };

  const DFT& Fields = Record.DftRef();
  std::vector<FC> Places;
  // First word and number of words, by field. A field can have several entries.
  std::map<std::string, std::vector<std::pair<int, int>>> FieldExtents;
  for (INT x = 1; x <= Fields.GetTotalEntries(); x++) {
    const STRING& Name = Fields.EntryRef(x).FieldNameRef();
    STRING Type;
    Parent->FieldTypes.GetValue(Name, &Type);
    if (Type.GetLength() > 0 && !Type.CaseEquals("text") &&
	!Type.CaseEquals("code"))
      continue;		// a number or a date; INDEX has those
    Fields.EntryRef(x).FctRef().GetAll(&Places);
    std::vector<std::pair<int, int>>& Extents = FieldExtents[Text(Name)];
    for (FC& Place : Places) {
      const int First = WordAt(Place.GetFieldStart());
      const int Count = WordAt((INT8)Place.GetFieldEnd() + 1) - First;
      if (Count > 0)
	Extents.push_back(std::make_pair(First, Count));
    }
  }

  std::string Blob;
  for (auto& Field : FieldExtents) {
    std::vector<std::pair<int, int>>& Extents = Field.second;
    if (Extents.empty())
      continue;
    std::sort(Extents.begin(), Extents.end());
    Blob.clear();
    int Last = 0;
    for (const auto& Extent : Extents) {
      PutNumber(&Blob, (unsigned)(Extent.first - Last));
      PutNumber(&Blob, (unsigned)Extent.second);
      Last = Extent.first;
    }
    if (!StmtExtent)
      StmtExtent = Prepare("INSERT OR REPLACE INTO extent VALUES(?1, ?2, ?3)");
    sqlite3_bind_int64(StmtExtent, 1, FieldNumber(Field.first.c_str(), GDT_TRUE));
    sqlite3_bind_int64(StmtExtent, 2, (sqlite3_int64)Start);
    sqlite3_bind_blob(StmtExtent, 3, Blob.data(), (int)Blob.size(), SQLITE_STATIC);
    if (sqlite3_step(StmtExtent) != SQLITE_DONE)
      Fail("cannot add a field", Db);
    sqlite3_reset(StmtExtent);
    sqlite3_clear_bindings(StmtExtent);
  }
}


// The number of a field in the table "extent", or 0 if there is no such field.
INT8
FTSINDEX::FieldNumber(const STRING& FieldName, const GDT_BOOLEAN Create) {
  STRING Upper = FieldName;
  Upper.UpperCase();
  const std::string Name = Text(Upper);
  if (Create) {
    sqlite3_stmt* Stmt = Prepare("INSERT OR IGNORE INTO field(name) VALUES(?1)");
    sqlite3_bind_text(Stmt, 1, Name.data(), (int)Name.size(), SQLITE_STATIC);
    if (sqlite3_step(Stmt) != SQLITE_DONE)
      Fail("cannot add a field", Db);
    sqlite3_finalize(Stmt);
  }
  sqlite3_stmt* Stmt = PrepareRead("SELECT id FROM field WHERE name=?1");
  sqlite3_bind_text(Stmt, 1, Name.data(), (int)Name.size(), SQLITE_STATIC);
  const INT8 Number = ReadRow(Stmt)
    ? (INT8)sqlite3_column_int64(Stmt, 0) : 0;
  sqlite3_finalize(Stmt);
  return Number;
}


// Called when INDEX would write a part of its index, and at the end.
void
FTSINDEX::FlushIndexFiles(CHR*, INT, GPTYPE*, INT, GPTYPE) {
  if (Db && Writing && !sqlite3_get_autocommit(Db))
    Exec("COMMIT; BEGIN IMMEDIATE");
}


void
FTSINDEX::MergeIndexFiles(INT) {
  OpenWrite();
  Exec("INSERT INTO words(words) VALUES('optimize')");
  Close();
}


void
FTSINDEX::RemoveRecords(const std::vector<GPTYPE>& Starts) {
  if (Starts.empty())
    return;
  OpenWrite();
  for (const char* Sql : {"DELETE FROM words WHERE rowid=?1",
			  "DELETE FROM extent WHERE record=?1 AND field=?2"}) {
    // The key of "extent" begins with the field.
    const bool IsExtent = (strstr(Sql, "extent") != nullptr);
    std::vector<sqlite3_int64> Fields(1, 0);
    if (IsExtent) {
      Fields.clear();
      sqlite3_stmt* Names = Prepare("SELECT id FROM field");
      while (sqlite3_step(Names) == SQLITE_ROW)
	Fields.push_back(sqlite3_column_int64(Names, 0));
      sqlite3_finalize(Names);
    }
    sqlite3_stmt* Stmt = Prepare(Sql);
    for (const GPTYPE Start : Starts) {
      for (const sqlite3_int64 Field : Fields) {
	sqlite3_bind_int64(Stmt, 1, (sqlite3_int64)Start);
	if (IsExtent)
	  sqlite3_bind_int64(Stmt, 2, Field);
	if (sqlite3_step(Stmt) != SQLITE_DONE)
	  Fail("cannot remove a record", Db);
	sqlite3_reset(Stmt);
      }
    }
    sqlite3_finalize(Stmt);
  }
  Close();
}


// --------------------------------------------------------------- Searching

// "lois" is looked for with all words of the same stem, if the index has stems,
// but not if it is in quotes, or ends in a "*".
void
FTSINDEX::MarkForms(STRING* Term, const ATTRLIST& Attributes) const {
  if (Stemming.empty() || Attributes.AttrGetExact() ||
      Attributes.AttrGetRightTruncation() || Term->GetLength() == 0 ||
      Term->GetChr(1) == (UCHR)NearMark)
    return;
  const STRING Word = *Term;
  *Term = "";		// "= FormsMark" would write it as a number
  *Term += (UCHR)FormsMark;
  *Term += Word;
}


// Joins "a near b" and "a near b near c", which are operators between single
// words or phrases, into one term each. FALSE, with a message for the user, if
// something else stands beside a "near".
GDT_BOOLEAN
FTSINDEX::PrepareQuery(OPSTACK* Stack, STRING* Error) const {
  std::vector<POPOBJ> Done;	// the query so far, in the order of the stack
  POPOBJ Op;
  GDT_BOOLEAN Ok = GDT_TRUE;
  auto IsTerm = [](const POPOBJ Obj) {
    return Obj->GetOpType() == TypeOperand && Obj->GetOperandType() == TypeTerm;
  };
  while (*Stack >> Op) {
    if (!Ok || Op->GetOpType() != TypeOperator ||
	Op->GetOperatorType() != OperatorNear) {
      Done.push_back(Op);
      continue;
    }
    INT Distance = ((POPERATOR)Op)->GetDistance();
    delete Op;
    if (Done.size() < 2 || !IsTerm(Done[Done.size()-1]) ||
	!IsTerm(Done[Done.size()-2])) {
      *Error = "NEAR needs a word or a phrase on each side.";
      Ok = GDT_FALSE;
      continue;
    }
    std::string Parts, Terms[2];
    STRING Fields[2], Value;
    ATTRLIST Attributes;
    for (int x = 0; x < 2; x++) {
      const POPOBJ Side = Done[Done.size() - 2 + x];
      Side->GetTerm(&Value);
      Side->GetAttributes(&Attributes);
      MarkForms(&Value, Attributes);
      Terms[x] = Text(Value);
      Attributes.AttrGetFieldName(&Fields[x]);
      // BUGFIX #1 (docs/BUG_CATALOG.md#srcftsindexcxx): a date beside NEAR
      // was refused with an unreadable message, and with an area, the word
      // was left out.
      if (Ok && !HasWords(Value, Fields[x])) {
	*Error = "NEAR is for words, not for numbers, dates and areas.";
	Ok = GDT_FALSE;
      }
      if (Attributes.AttrGetRightTruncation())
	Terms[x] += '*';
      if (!Terms[x].empty() && Terms[x][0] == NearMark) {
	// It is a group already. All words must be within the larger distance.
	const size_t First = Terms[x].find(NearSeparator);
	Distance = std::max(Distance, atoi(Terms[x].c_str() + 1));
	Parts += Terms[x].substr(First);
      } else {
	Parts += NearSeparator + Terms[x];
      }
    }
    if (Ok && Fields[0].GetLength() > 0 && Fields[1].GetLength() > 0 &&
	!Fields[0].CaseEquals(Fields[1])) {
      *Error = "The words beside a NEAR must be in the same field.";
      Ok = GDT_FALSE;
    }
    if (!Ok) continue;
    // The first term becomes the group. "title/patent near office" looks for
    // both in the title.
    delete Done.back();
    Done.pop_back();
    Done.back()->GetAttributes(&Attributes);
    if (Fields[0].GetLength() == 0 && Fields[1].GetLength() > 0)
      Attributes.AttrSetFieldName(Fields[1]);
    // Each word in the group has its own * already.
    Attributes.AttrSetRightTruncation(GDT_FALSE);
    STERM* Group = new STERM();
    Group->SetTerm((NearMark + std::to_string(Distance) + Parts).c_str());
    Group->SetAttributes(Attributes);
    delete Done.back();
    Done.back() = Group;
  }
  for (size_t x = Done.size(); x > 0; x--)
    *Stack << Done[x-1];
  return Ok;
}


// An SQL function that FTS5 calls for each row that matches. It leaves what it
// learns about the row in Row.
void
FTSINDEX::RowFunction(const Fts5ExtensionApi* Api, Fts5Context* Fts,
		      sqlite3_context* Out, int, sqlite3_value**) {
  ROW& Row = *(ROW*)Api->xUserData(Fts);
  int Error = SQLITE_OK;
  if (Row.Rows < 0) {	// the first row of a search
    sqlite3_int64 Rows = 0, Words = 0;
    Error = Api->xRowCount(Fts, &Rows);
    if (Error == SQLITE_OK)
      Error = Api->xColumnTotalSize(Fts, 0, &Words);
    Row.Rows = Rows;
    Row.AverageLength = (Rows > 0) ? (double)Words / (double)Rows : 0;
    Row.PhraseLength.clear();
    for (int x = 0; x < Api->xPhraseCount(Fts); x++)
      Row.PhraseLength.push_back(Api->xPhraseSize(Fts, x));
  }
  int Count = 0;
  if (Error == SQLITE_OK)
    Error = Api->xColumnSize(Fts, 0, &Row.Length);
  if (Error == SQLITE_OK)
    Error = Api->xInstCount(Fts, &Count);
  Row.Matches.resize(Count);
  for (int x = 0; x < Count && Error == SQLITE_OK; x++) {
    int Column;
    Error = Api->xInst(Fts, x, &Row.Matches[x].Phrase, &Column,
		       &Row.Matches[x].Word);
  }
  if (Error != SQLITE_OK)
    sqlite3_result_error_code(Out, Error);
}


PIRSET
FTSINDEX::TermSearch(const STRING& SearchTerm, const STRING& FieldName, INT4) {
  PIRSET Result = new IRSET(Parent);
  if (!OpenRead())
    return Result;

  INT8 Field = 0;
  if (FieldName.GetLength() > 0) {
    Field = FieldNumber(FieldName, GDT_FALSE);
    if (Field == 0) {
      if (GetSearchError().empty())
	cerr << "Field " << FieldName << " not present in this index." << endl;
      return Result;
    }
  }

  std::string Term = Text(SearchTerm), Query;
  MakeUtf8(&Term);
  if (Letters)
    SplitLetters(&Term, Letters);
  if (!Term.empty() && Term[0] == NearMark) {
    size_t Position = Term.find(NearSeparator);
    Query = "NEAR(";
    while (Position != std::string::npos) {
      const size_t End = Term.find(NearSeparator, Position + 1);
      Query += Quoted(Term.substr(Position + 1, End == std::string::npos
				  ? End : End - Position - 1)) + " ";
      Position = End;
    }
    Query += ", " + std::to_string(atoi(Term.c_str() + 1)) + ")";
  } else {
    Query = Quoted(Term);
  }

  fts5_extension_function Function = RowFunction;
  fts5_api* Api = GetApi(Db);
  Api->xCreateFunction(Api, "isearch_row", &Row, Function, nullptr);
  Row.Rows = -1;

  struct HIT { GPTYPE Start; int Count; double Score; };
  std::vector<HIT> Hits;
  sqlite3_stmt* Stmt =
    PrepareRead("SELECT rowid, isearch_row(words) FROM words WHERE words MATCH ?1");
  sqlite3_bind_text(Stmt, 1, Query.data(), (int)Query.size(), SQLITE_STATIC);

  // The places of the field, in the same order as the records.
  sqlite3_stmt* Places = nullptr;
  bool HavePlace = false;
  int Skipped = 0;
  if (Field)
    Places = PrepareRead("SELECT record, words FROM extent "
		     "WHERE field=?1 AND record>=?2 ORDER BY record");

  std::vector<int> Counts;
  std::vector<std::pair<int, int>> Extents;
  while (ReadRow(Stmt)) {
    const sqlite3_int64 Record = sqlite3_column_int64(Stmt, 0);
    sqlite3_column_int(Stmt, 1);	// calls RowFunction()

    if (Field) {
      // Step to the record, or jump there if it is far.
      while (HavePlace && Skipped < 16 &&
	     sqlite3_column_int64(Places, 0) < Record) {
	HavePlace = ReadRow(Places);
	Skipped++;
	if (!HavePlace) break;
      }
      if (!HavePlace || sqlite3_column_int64(Places, 0) < Record) {
	sqlite3_reset(Places);
	sqlite3_bind_int64(Places, 1, Field);
	sqlite3_bind_int64(Places, 2, Record);
	HavePlace = ReadRow(Places);
	if (!HavePlace)
	  break;		// no more records with this field
      }
      Skipped = 0;
      if (sqlite3_column_int64(Places, 0) != Record)
	continue;
      Extents.clear();
      const unsigned char* p = (const unsigned char*)sqlite3_column_blob(Places, 1);
      const unsigned char* const End = p + sqlite3_column_bytes(Places, 1);
      int Last = 0;
      while (p < End) {
	Last += (int)GetNumber(&p, End);
	Extents.push_back(std::make_pair(Last, (int)GetNumber(&p, End)));
      }
    }

    Counts.assign(Row.PhraseLength.size(), 0);
    int Total = 0;
    for (const ROW::MATCH& Match : Row.Matches) {
      if (Field) {
	const int Length = std::max(1, Row.PhraseLength[Match.Phrase]);
	bool Inside = false;
	for (const auto& Extent : Extents) {
	  if (Extent.first > Match.Word)
	    break;
	  if (Match.Word + Length <= Extent.first + Extent.second) {
	    Inside = true;
	    break;
	  }
	}
	if (!Inside)
	  continue;
      }
      Counts[Match.Phrase]++;
      Total++;
    }
    // Each word of a NEAR has to be in the field.
    if (Total == 0 || std::count(Counts.begin(), Counts.end(), 0) > 0)
      continue;

    // BM25, with the constants of FTS5. The weight for rare words needs the
    // number of matches, and follows below.
    const double k = 1.2, b = 0.75;
    double Score = 0;
    for (const int Count : Counts)
      Score += Count * (k + 1) /
	(Count + k * (1 - b + b * Row.Length / std::max(Row.AverageLength, 1.0)));
    HIT Hit = { (GPTYPE)Record, Total, Score };
    Hits.push_back(Hit);
  }
  sqlite3_finalize(Stmt);
  sqlite3_finalize(Places);

  const double Matching = (double)Hits.size();
  // The "1 +" is not in FTS5's own bm25(), which gives a word that is in more
  // than half of the records no weight at all.
  const double Rarity =
    log(1 + ((double)Row.Rows - Matching + 0.5) / (Matching + 0.5));
  MDT* Mdt = Parent->GetMainMdt();
  Mdt->ExpectLookups(Hits.size());
  Result->Reserve((INT)Hits.size());
  MDTSPAN Span;
  IRESULT Entry;
  Entry.SetDbNum(0);
  Entry.SetMdt(*Mdt);
  for (const HIT& Hit : Hits) {
    const INT Index = (INT)Mdt->GetSpan(Hit.Start, &Span);
    if (Index == 0 || Span.Deleted == GDT_TRUE)
      continue;
    Entry.SetMdtIndex(Index);
    Entry.SetHitCount(Hit.Count);
    Entry.SetScore(Hit.Score * Rarity);
    Result->FastAddEntry(Entry, 0);
  }
  Result->SortByIndex();
  return Result;
}


// TermSearch() has computed the scores, unlike that of INDEX.
void
FTSINDEX::ScoreTerm(PIRSET Set, const INT TermWeight) const {
  Set->MultiplyScores(TermWeight);
}


// ------------------------------------------------------------- Other output

void
FTSINDEX::DumpIndex(INT DebugSkip) {
  if (!OpenRead())
    return;
  Exec("CREATE VIRTUAL TABLE temp.dump USING fts5vocab(main, words, row)");
  sqlite3_stmt* Stmt =
    Prepare("SELECT term, doc, cnt FROM temp.dump WHERE term<'=' OR term>='>' "
	    "ORDER BY term LIMIT -1 OFFSET ?1");	// not the stems
  sqlite3_bind_int(Stmt, 1, DebugSkip > 0 ? DebugSkip : 0);
  printf("Word, number of records, number of times\n");
  while (sqlite3_step(Stmt) == SQLITE_ROW)
    printf("%s\t%lld\t%lld\n", (const char*)sqlite3_column_text(Stmt, 0),
	   (long long)sqlite3_column_int64(Stmt, 1),
	   (long long)sqlite3_column_int64(Stmt, 2));
  sqlite3_finalize(Stmt);
  Exec("DROP TABLE temp.dump");
}


// The words with their numbers for the centroid, without the common ones, as
// INDEX does it.
void
FTSINDEX::WriteWords(FILE* fp) {
  if (!OpenRead())
    return;
  Exec("CREATE VIRTUAL TABLE temp.centroid USING fts5vocab(main, words, row)");
  sqlite3_stmt* Stmt = Prepare("SELECT term, cnt FROM temp.centroid "
    "WHERE term<'=' OR term>='>' ORDER BY term");
  while (sqlite3_step(Stmt) == SQLITE_ROW) {
    std::string Word((const char*)sqlite3_column_text(Stmt, 0));
    if (IsStopWord((CHR*)&Word[0], (INT)Word.size()))
      continue;
    fprintf(fp, "    <word freq=\"%i\">%s</word>\n",
	    sqlite3_column_int(Stmt, 1), Word.c_str());
  }
  sqlite3_finalize(Stmt);
  Exec("DROP TABLE temp.centroid");
}
