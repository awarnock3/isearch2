/*@@@
File:		stem.hxx
Description:	The stems of words, for Iindex -stem
@@@*/

#ifndef STEM_HXX
#define STEM_HXX

// Databases keep the stems, so a change of these rules needs another number in
// IDB::SetEngine(), and old databases must be indexed again.
//
// The Rust port in rust/ compiles this too, so there is only one version of
// the rules.
extern "C" {

// Room for any stem.
enum { StemSize = 128 };

/// 1 if there is a stemmer for this language: de, en, fr or it.
int StemKnown(const char* Language);

/// Writes the stem of a word to Stem and returns its length. Word is UTF-8 in
/// small letters. If Plain is not 0, its accents have been taken off, as FTS5
/// does it; the stem has none then either. Words with a digit in them, very long
/// ones, and those of a language without a stemmer are their own stem, and 0 is
/// returned for a word that does not fit in Stem.
int StemWord(const char* Language, const char* Word, int Length, int Plain,
	     char* Stem);

}

#endif
