/*@@@
File:		stemfts.cxx
Description:	The FTS5 tokenizer that adds stems, for Iindex -stem
@@@*/

#include <algorithm>
#include <sstream>
#include <string.h>
#include <string>
#include <vector>

#include "stem.hxx"
#include "stemfts.hxx"

struct STEMTOKENIZER {
  fts5_tokenizer Functions;
  Fts5Tokenizer* Words;
  std::vector<std::string> Languages;
  int Plain;			// words have no accents
};

struct STEMCALL {
  const STEMTOKENIZER* Tokenizer;
  void* Context;
  int (*Token)(void*, int, const char*, int, int, int);
  bool InQuery;
};


/// FTS5 calls this to make a tokenizer, with the arguments of the table.
static int StemCreate(void* Api, const char** Arguments, int Count,
		      Fts5Tokenizer** Out) {
  // The languages, and then the arguments for FTS5's tokenizer
  if (Count < 1)
    return SQLITE_ERROR;
  STEMTOKENIZER* This = new STEMTOKENIZER();
  std::istringstream Codes(Arguments[0]);
  std::string Code;
  while (std::getline(Codes, Code, ','))
    if (StemKnown(Code.c_str()))
      This->Languages.push_back(Code);
  This->Plain = 1;
  for (int x = 1; x + 1 < Count; x += 2)
    if (strcmp(Arguments[x], "remove_diacritics") == 0)
      This->Plain = strcmp(Arguments[x+1], "0") != 0;
  void* Data = nullptr;
  int Error = ((fts5_api*)Api)->xFindTokenizer((fts5_api*)Api, "unicode61",
					       &Data, &This->Functions);
  if (Error == SQLITE_OK)
    Error = This->Functions.xCreate(Data, Arguments + 1, Count - 1, &This->Words);
  if (Error != SQLITE_OK) {
    delete This;
    return Error;
  }
  *Out = (Fts5Tokenizer*)This;
  return SQLITE_OK;
}


/// FTS5 calls this to free a tokenizer.
static void StemDelete(Fts5Tokenizer* Tokenizer) {
  STEMTOKENIZER* This = (STEMTOKENIZER*)Tokenizer;
  This->Functions.xDelete(This->Words);
  delete This;
}


/// The stem of Word in a language, or Word itself if it has none.
static std::string StemOf(const STEMTOKENIZER* Tokenizer,
			  const std::string& Language, const std::string& Word) {
  char Stem[StemSize];
  const int Length = StemWord(Language.c_str(), Word.data(), (int)Word.size(),
			      Tokenizer->Plain, Stem);
  return Length > 0 ? std::string(Stem, Length) : Word;
}


/// FTS5's own tokenizer calls this for each word. Gives FTS5 the word and its
/// stems, or, in a query for other forms, only the stems.
static int StemToken(void* Data, int Flags, const char* Word, int Length,
		     int Start, int End) {
  const STEMCALL& Call = *(const STEMCALL*)Data;
  std::vector<std::string> Tokens;
  const std::string Self(Word, Length);
  if (!Call.InQuery)
    Tokens.push_back(Self);
  for (const std::string& Language : Call.Tokenizer->Languages) {
    const std::string Stem = StemOf(Call.Tokenizer, Language, Self);
    if (Call.InQuery || Stem != Self)
      Tokens.push_back(StemMark + Language + ":" + Stem);
    // A word that is its own stem is in the index without the mark.
    if (Call.InQuery && StemOf(Call.Tokenizer, Language, Stem) == Stem &&
	std::find(Tokens.begin(), Tokens.end(), Stem) == Tokens.end())
      Tokens.push_back(Stem);
  }
  int Error = SQLITE_OK;
  for (size_t x = 0; x < Tokens.size() && Error == SQLITE_OK; x++)
    Error = Call.Token(Call.Context, x == 0 ? Flags : FTS5_TOKEN_COLOCATED,
		       Tokens[x].data(), (int)Tokens[x].size(), Start, End);
  return Error;
}


/// FTS5 calls this to split a text or a query into words.
static int StemTokenize(Fts5Tokenizer* Tokenizer, void* Context, int Flags,
			const char* Value, int Length,
			int (*Token)(void*, int, const char*, int, int, int)) {
  const STEMTOKENIZER* This = (const STEMTOKENIZER*)Tokenizer;
  STEMCALL Call = { This, Context, Token, (Flags & FTS5_TOKENIZE_QUERY) != 0 };
  if (Call.InQuery && (Length == 0 || Value[0] != StemMark))
    return This->Functions.xTokenize(This->Words, Context, Flags, Value, Length,
				     Token);
  return This->Functions.xTokenize(This->Words, &Call, Flags, Value, Length,
				   StemToken);
}


int AddStemTokenizer(fts5_api* Api) {
  static fts5_tokenizer Functions = { StemCreate, StemDelete, StemTokenize };
  return Api->xCreateTokenizer(Api, STEM_TOKENIZER, Api, &Functions, nullptr);
}
