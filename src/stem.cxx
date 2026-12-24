/*@@@
File:		stem.cxx
Description:	The stems of words, for Iindex -stem
@@@*/

#include <initializer_list>
#include <string.h>

#include "stem.hxx"
#include "../vendor/snowball/runtime/api.h"
#include "../vendor/snowball/src_c/stem_UTF_8_english.h"
#include "../vendor/snowball/src_c/stem_UTF_8_french.h"
#include "../vendor/snowball/src_c/stem_UTF_8_german.h"
#include "../vendor/snowball/src_c/stem_UTF_8_italian.h"

typedef int (*STEMMER)(struct SN_env*);

/// The stemmer for a language, or null if there is none.
static STEMMER Find(const char* Language) {
  static const struct { const char* Code; STEMMER Function; } Stemmers[] = {
    { "de", german_UTF_8_stem }, { "en", english_UTF_8_stem },
    { "fr", french_UTF_8_stem }, { "it", italian_UTF_8_stem }
  };
  for (const auto& Entry : Stemmers)
    if (strcmp(Language, Entry.Code) == 0)
      return Entry.Function;
  return nullptr;
}


int StemKnown(const char* Language) {
  return Find(Language) ? 1 : 0;
}


/// Whether the last letters of Word are End.
static bool EndsWith(const char* Word, const int Length, const char* End) {
  const int EndLength = (int)strlen(End);
  return Length >= EndLength &&
    memcmp(Word + Length - EndLength, End, EndLength) == 0;
}


// The French stemmer takes many plurals for something else: "dangers" is not
// "danger" for it, nor "lois" "loi". These get their singular first. It is made by
// cutting letters off the end and adding others. Without accents, for all words.
static const struct { const char* Word; int Cut; const char* Add; }
FrenchForms[] = {
  // -oi. Most words in -ois are no plurals.
  { "beffrois", 1, "" }, { "convois", 1, "" }, { "desarrois", 1, "" },
  { "effrois", 1, "" }, { "emplois", 1, "" }, { "envois", 1, "" },
  { "lois", 1, "" }, { "octrois", 1, "" }, { "parois", 1, "" },
  { "renvois", 1, "" }, { "rois", 1, "" }, { "tournois", 1, "" },
  // -ai. Most words in -ais are verbs, or no plurals.
  { "balais", 1, "" }, { "deblais", 1, "" }, { "delais", 1, "" },
  { "essais", 1, "" }, { "minerais", 1, "" }, { "quais", 1, "" },
  { "remblais", 1, "" }, { "vrais", 1, "" },
  // -eu. Most words in -eux are adjectives, which have -euse.
  { "adieux", 1, "" }, { "aveux", 1, "" }, { "cheveux", 1, "" },
  { "dieux", 1, "" }, { "enjeux", 1, "" }, { "essieux", 1, "" },
  { "feux", 1, "" }, { "jeux", 1, "" }, { "lieux", 1, "" },
  { "milieux", 1, "" }, { "neveux", 1, "" }, { "voeux", 1, "" },
  // -au, -ail and -al
  { "boyaux", 1, "" }, { "joyaux", 1, "" }, { "materiaux", 1, "" },
  { "noyaux", 1, "" }, { "tuyaux", 1, "" }, { "baux", 2, "il" },
  { "coraux", 2, "il" },
  { "emaux", 2, "il" }, { "soupiraux", 2, "il" }, { "travaux", 2, "il" },
  { "vitraux", 2, "il" }, { "maux", 2, "l" }, { "boreaux", 2, "l" },
  { "ideaux", 2, "l" },
  // They look like "divers", "parlerons" and "suis".
  { "hivers", 1, "" }, { "bucherons", 1, "" }, { "forgerons", 1, "" },
  { "vignerons", 1, "" }, { "appuis", 1, "" }, { "ennuis", 1, "" },
  { "etuis", 1, "" },
  // Masculine and feminine
  { "etrangere", 3, "er" }, { "etrangeres", 4, "er" }, { "petit", 0, "e" },
  { "petits", 1, "e" }, { "precis", 0, "e" }
};

// Words whose stem would be that of another word, "foi" or "loi".
static const char* const FrenchStems[] = { "foyer", "loyer" };


/// Whether the last letters of Word are one of Ends.
static bool EndsWithOne(const char* Word, const int Length,
			std::initializer_list<const char*> Ends) {
  for (const char* End : Ends)
    if (EndsWith(Word, Length, End))
      return true;
  return false;
}


/// Makes a plural singular where the stemmer would not do so by itself. Returns
/// the new length.
static int SingularFrench(char* Word, const int Length) {
  char Plain[StemSize];
  int PlainLength = 0;
  for (int x = 0; x < Length; x++) {
    const unsigned char Next = (x + 1 < Length) ? Word[x+1] : 0;
    if ((unsigned char)Word[x] == 0xC3 && Next >= 0xA8 && Next <= 0xAB) {
      Plain[PlainLength++] = 'e';
      x++;
    } else {
      Plain[PlainLength++] = Word[x];
    }
  }
  for (const auto& Entry : FrenchForms)
    if ((int)strlen(Entry.Word) == PlainLength &&
	memcmp(Plain, Entry.Word, PlainLength) == 0) {
      int End = Length;
      for (int Cut = Entry.Cut; Cut > 0; Cut--)
	while (((unsigned char)Word[--End] & 0xC0) == 0x80)
	  ;			// a letter with an accent has two bytes
      const int AddLength = (int)strlen(Entry.Add);
      memcpy(Word + End, Entry.Add, AddLength);
      return End + AddLength;
    }

  if (Length < 5 || Word[Length-1] != 's')
    return (Length == 4 && memcmp(Word, "elus", 4) == 0) ? 3 : Length;
  // dangers, but not divers; commissions; loisirs; conflits, faits
  if ((EndsWith(Word, Length, "ers") && !EndsWith(Word, Length, "vers")) ||
      EndsWithOne(Word, Length, { "ions", "irs", "its" }))
    return Length - 1;
  // prevus, clous, but not refus, inclus and confus, which have -use
  if (EndsWith(Word, Length, "us") &&
      !EndsWithOne(Word, Length, { "fus", "inclus", "reclus", "andalous" }))
    return Length - 1;
  // numeros, but not enclos, dispos and gros
  if (EndsWith(Word, Length, "os") &&
      !EndsWithOne(Word, Length, { "clos", "pos", "gros" }))
    return Length - 1;
  return Length;
}


/// The stemmer takes "interdit", "satisfait" and "compris" for forms of verbs in
/// -ir and -er, and "divers" for a plural, but does well with "interdite",
/// "satisfaite", "comprise" and "diverse".
/// Returns the new length. Word has room for one letter more.
static int FeminineFrench(char* Word, const int Length) {
  // natif, natifs
  const int S = EndsWith(Word, Length, "s") ? 1 : 0;
  if (Length - S >= 5 && EndsWith(Word, Length - S, "if") &&
      !EndsWith(Word, Length - S, "tarif")) {
    memcpy(Word + Length - S - 1, "ve", 2);
    return Length - S + 1;
  }
  if (Length < 5 ||
      !EndsWithOne(Word, Length, { "crit", "dit", "fait", "trait", "pris",
	  "quis", "admis", "commis", "permis", "promis", "remis", "soumis",
	  "transmis", "vers" }))
    return Length;
  Word[Length] = 'e';
  return Length + 1;
}


/// The French stemmer needs the accents of some endings: without them, the
/// participle in -ee does not get the stem of the verb. This puts them back
/// where it is clear enough what the word was. Word has room for the longer one.
/// Returns the new length.
static int RestoreFrench(char* Word, int Length) {
  // Where the letter is that gets the accent, counted from the end.
  const char* Accent = "\xC3\xA9";	// e acute
  const int S = EndsWith(Word, Length, "s") ? 1 : 0;
  int Place = 0;
  if (EndsWith(Word, Length - S, "ee")) {
    Place = 2 + S;		// acceptee
  } else if (EndsWithOne(Word, Length - S, { "aye", "oye", "uye", "fie",
	       "ublie", "ecie", "encie", "ficie", "ocie", "arie", "copie",
	       "nitie", "oprie", "udie" })) {
    Place = 1 + S;		// employe, modifie, but not partie and energie
  } else if (EndsWith(Word, Length - S, "iere")) {
    Place = 3 + S;		// premiere
    Accent = "\xC3\xA8";	// e grave
  } else if (EndsWith(Word, Length, "ierement")) {
    Place = 7;			// premierement
    Accent = "\xC3\xA8";
  } else if (EndsWith(Word, Length - S, "ite") && Length - S > 4) {
    // activite, but not interdite, satisfaite, droite, gratuite, explicite
    const char Before = Word[Length - S - 4];
    if (!strchr("aoud", Before) || EndsWith(Word, Length - S, "idite"))
      if (!EndsWith(Word, Length - S, "licite"))
	Place = 1 + S;
  }
  if (Place == 0)
    return Length;
  const int At = Length - Place;
  memmove(Word + At + 2, Word + At + 1, Length - At - 1);
  memcpy(Word + At, Accent, 2);
  return Length + 1;
}


int StemWord(const char* Language, const char* Word, int Length, int Plain,
	     char* Stem) {
  if (Length <= 0 || Length > StemSize - 2)
    return 0;
  memcpy(Stem, Word, Length);
  const STEMMER Function = Find(Language);
  if (!Function || Length > 60)
    return Length;
  for (int x = 0; x < Length; x++)
    if (Word[x] >= '0' && Word[x] <= '9')
      return Length;

  int NewLength = Length;
  if (Function == french_UTF_8_stem) {
    NewLength = FeminineFrench(Stem, SingularFrench(Stem, Length));
    for (const char* Known : FrenchStems)
      if ((int)strlen(Known) == NewLength && memcmp(Stem, Known, NewLength) == 0)
	return NewLength;
    if (Plain)
      NewLength = RestoreFrench(Stem, NewLength);
  }

  // It is never freed: there is one for each thread that asks for stems.
  static thread_local struct SN_env* Env = SN_new_env_no_vars();
  if (!Env || SN_set_current(Env, NewLength, (const symbol*)Stem) < 0 ||
      Function(Env) < 0 || Env->l <= 0 || Env->l > StemSize) {
    memcpy(Stem, Word, Length);
    return Length;
  }
  NewLength = 0;
  for (int x = 0; x < Env->l; x++) {
    // What RestoreFrench() has put there
    if (Plain && x + 1 < Env->l && Env->p[x] == 0xC3 &&
	(Env->p[x+1] == 0xA8 || Env->p[x+1] == 0xA9)) {
      Stem[NewLength++] = 'e';
      x++;
    } else {
      Stem[NewLength++] = (char)Env->p[x];
    }
  }
  return NewLength;
}
