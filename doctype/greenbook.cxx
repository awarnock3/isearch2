/*@@@
File:		greenbook.cxx
Description:	Class GREENBOOK - US patents of 1976 to 2001
@@@*/

#include <ctype.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <set>

#include "greenbook.hxx"

static const char* const Blanks = " \t\r\n";


/// Text without the blanks around it.
static std::string
Trimmed(const std::string& Text) {
  const size_t Start = Text.find_first_not_of(Blanks);
  if (Start == std::string::npos) return "";
  return Text.substr(Start, Text.find_last_not_of(Blanks) + 1 - Start);
}


/// Whether all of Text, and at least one, are digits.
static bool
IsNumber(const std::string& Text) {
  return !Text.empty() &&
    Text.find_first_not_of("0123456789") == std::string::npos;
}


bool
GREENBOOK::IsPatent(const std::string& Text) {
  return Text.size() > 4 && Text.compare(0, 4, "PATN") == 0 &&
    strchr(Blanks, Text[4]);
}


std::vector<GREENBOOK::ENTRY>
GREENBOOK::Read(const std::string& Text, const bool IsPart) {
  std::vector<ENTRY> Result;
  std::string Section;
  if (IsPart) Result.push_back({ "", "", 0, 0 });
  for (size_t At = 0; At < Text.size(); ) {
    const size_t End = std::min(Text.find('\n', At), Text.size());
    const size_t Last = Text.find_last_not_of(Blanks, End);
    const size_t Size =
      (Last == std::string::npos || Last < At) ? 0 : Last + 1 - At;
    size_t Name = 0;
    while (Name < Size && (isupper((UCHR)Text[At+Name]) ||
			   (Name > 0 && isdigit((UCHR)Text[At+Name])))) Name++;
    if (At == 0 && !Result.empty()) Name = 0;	// it begins within an entry
    if (Size == 4 && Name == 4) {
      Section = Text.substr(At, 4);
    } else if ((Name == 3 || Name == 4) &&
	       (Size == Name || Text[At+Name] == ' ')) {
      const size_t Start = At + std::min(Size, (size_t)5);
      Result.push_back({ Section, Text.substr(At, Name), Start, At + Size });
    } else if (Size > 0 && !Result.empty()) {
      Result.back().End = At + Size;
    }
    At = End + 1;
  }
  return Result;
}


/// Whether a formula goes on after what is below the line, as in "CO.sub.2 H".
/// The blank before the H only says that the 2 has ended. In "CO.sub.2 gas",
/// it says that, too, but there it is also one.
static bool
GoesOn(const std::string& Text, const size_t Base, const size_t Low,
       const size_t Blank, size_t Next, const size_t End) {
  static const std::set<std::string> Symbols = {
    "H", "B", "C", "N", "O", "F", "P", "S", "K", "R", "X", "Cl", "Br", "Na", "Si",
    "Li", "Mg", "Ca", "Al", "Fe", "Cu", "Zn", "Ti", "Zr", "Mn", "Ni", "Co", "Cr",
    "Ag", "Ba", "Sr", "Ga", "Ge", "Se", "Te", "Pt", "Pd", "Sn", "Pb", "Me", "Et",
    "Ph", "Pr", "Bu"
  };
  if (Low == 0 || Low == Blank ||
      (!isalpha((UCHR)Text[Base]) && Text[Base] != ')') ||
      Text.find_first_not_of("0123456789mnxyz", Low) < Blank)
    return false;
  // All letters up to the next digit or sign have to be symbols of elements.
  const size_t First = Next;
  while (Next < End && isalpha((UCHR)Text[Next])) {
    const size_t Size =
      (Next + 1 < End && islower((UCHR)Text[Next+1])) ? 2 : 1;
    if (Symbols.count(Text.substr(Next, Size)) == 0) return false;
    Next += Size;
  }
  return Next > First;
}


std::vector<GREENBOOK::PIECE>
GREENBOOK::FindPieces(const std::string& Text, const ENTRY& Entry) {
  static const std::map<std::string, const char*> Signs = {
    { "ALPHA", "\xCE\x91" }, { "BETA", "\xCE\x92" }, { "GAMMA", "\xCE\x93" },
    { "DELTA", "\xCE\x94" }, { "EPSILON", "\xCE\x95" }, { "ZETA", "\xCE\x96" },
    { "ETA", "\xCE\x97" }, { "THETA", "\xCE\x98" }, { "IOTA", "\xCE\x99" },
    { "KAPPA", "\xCE\x9A" }, { "LAMBDA", "\xCE\x9B" }, { "MU", "\xCE\x9C" },
    { "NU", "\xCE\x9D" }, { "XI", "\xCE\x9E" }, { "OMICRON", "\xCE\x9F" },
    { "PI", "\xCE\xA0" }, { "RHO", "\xCE\xA1" }, { "SIGMA", "\xCE\xA3" },
    { "TAU", "\xCE\xA4" }, { "UPSILON", "\xCE\xA5" }, { "PHI", "\xCE\xA6" },
    { "CHI", "\xCE\xA7" }, { "PSI", "\xCE\xA8" }, { "OMEGA", "\xCE\xA9" },
    { "alpha", "\xCE\xB1" }, { "beta", "\xCE\xB2" }, { "gamma", "\xCE\xB3" },
    { "delta", "\xCE\xB4" }, { "epsilon", "\xCE\xB5" }, { "zeta", "\xCE\xB6" },
    { "eta", "\xCE\xB7" }, { "theta", "\xCE\xB8" }, { "iota", "\xCE\xB9" },
    { "kappa", "\xCE\xBA" }, { "lambda", "\xCE\xBB" }, { "mu", "\xCE\xBC" },
    { "nu", "\xCE\xBD" }, { "xi", "\xCE\xBE" }, { "omicron", "\xCE\xBF" },
    { "pi", "\xCF\x80" }, { "rho", "\xCF\x81" }, { "sigma", "\xCF\x83" },
    { "tau", "\xCF\x84" }, { "upsilon", "\xCF\x85" }, { "phi", "\xCF\x86" },
    { "chi", "\xCF\x87" }, { "psi", "\xCF\x88" }, { "omega", "\xCF\x89" },
    { "degree", "\xC2\xB0" }, { "times", "\xC3\x97" }, { "div", "\xC3\xB7" },
    { "ltoreq", "\xE2\x89\xA4" }, { "gtoreq", "\xE2\x89\xA5" },
    { "ltorsim", "\xE2\x89\xB2" }, { "gtorsim", "\xE2\x89\xB3" },
    { "noteq", "\xE2\x89\xA0" }, { "ident", "\xE2\x89\xA1" },
    { "about", "\xE2\x89\x88" }, { "apprxeq", "\xE2\x89\x85" },
    { "congruent", "\xE2\x89\x85" }, { "varies", "\xE2\x88\x9D" },
    { "TM", "\xE2\x84\xA2" }, { "RTM", "\xC2\xAE" }, { "COPYRGT", "\xC2\xA9" },
    { "sctn", "\xC2\xA7" }, { "paragraph", "\xC2\xB6" }, { "cent", "\xC2\xA2" },
    { "Yen", "\xC2\xA5" }, { "ANG", "\xE2\x84\xAB" }, { "ang", "\xE2\x88\xA0" },
    { "angle", "\xE2\x88\xA0" }, { "multidot", "\xC2\xB7" },
    { "cndot", "\xC2\xB7" }, { "vertline", "|" },
    { "parallel", "\xE2\x88\xA5" }, { "perp", "\xE2\x8A\xA5" },
    { "dbd", "=" }, { "tbd", "\xE2\x89\xA1" }, { "fwdarw", "\xE2\x86\x92" },
    { "rarw", "\xE2\x86\x92" }, { "larw", "\xE2\x86\x90" },
    { "uparw", "\xE2\x86\x91" }, { "dwnarw", "\xE2\x86\x93" },
    { "revreaction", "\xE2\x87\x8C" }, { "backslash", "\\" },
    { "sqroot", "\xE2\x88\x9A" }, { "intg", "\xE2\x88\xAB" },
    { "infin", "\xE2\x88\x9E" }, { "increment", "\xE2\x88\x86" },
    { "gradient", "\xE2\x88\x87" }, { "differential", "\xE2\x88\x82" },
    { "function", "\xC6\x92" }, { "dagger", "\xE2\x80\xA0" },
    { "largecircle", "\xE2\x97\x8B" }, { "smallcircle", "\xE2\x88\x98" },
    { "circle", "\xE2\x97\x8B" }, { "quadrature", "\xE2\x96\xA1" },
    { "square", "\xE2\x96\xA1" }, { "diamond", "\xE2\x97\x87" },
    { "sym", "\xE2\x88\xBC" }, { "male", "\xE2\x99\x82" },
    { "female", "\xE2\x99\x80" }, { "andgate", "\xE2\x88\xA7" },
    { "orgate", "\xE2\x88\xA8" }, { "sym", "\xE2\x88\xBC" },
    { "thrfore", "\xE2\x88\xB4" }, { "quot", "\"" },
    // Marks around what has changed in a patent that was issued again.
    { "Iadd", "" }, { "Iaddend", "" }, { "Badd", "" }, { "Baddend", "" }
  };
  std::vector<PIECE> Result;
  bool Off = false;		// not on the line
  size_t Base = 0, Low = 0;	// the letter before what is low, and its start
  for (size_t At = Entry.Start; At < Entry.End; At++) {
    if (Off && strchr(Blanks, Text[At])) {
      const size_t Next =
	std::min(Text.find_first_not_of(Blanks, At), Entry.End);
      const size_t End =
	GoesOn(Text, Base, Low, At, Next, Entry.End) ? Next : At;
      Result.push_back({ PIECE::BACK, At, End, "" });
      Off = false;
    }
    if (Text[At] != '.') continue;
    size_t End = At + 1;
    while (End < Entry.End && isalpha((UCHR)Text[End])) End++;
    if (End >= Entry.End || Text[End] != '.') continue;
    const std::string Name = Text.substr(At + 1, End - At - 1);
    // With four letters it is below or above something that is so already.
    const bool IsLow = Name == "sub" || Name == "sbsb" || Name == "spsb";
    const bool IsHigh = Name == "sup" || Name == "sbsp" || Name == "spsp";
    if (IsLow || IsHigh) {
      if (Off) Result.push_back({ PIECE::BACK, At, At, "" });
      Off = true;
      Base = At > 0 ? At - 1 : 0;
      Low = IsLow ? End + 1 : 0;
      Result.push_back({ IsLow ? PIECE::LOW : PIECE::HIGH, At, End + 1, "" });
    } else {
      const auto Sign = Signs.find(Name);
      if (Sign == Signs.end()) continue;
      Result.push_back({ PIECE::SIGN, At, End + 1, Sign->second });
    }
    At = End;
  }
  if (Off) Result.push_back({ PIECE::BACK, Entry.End, Entry.End, "" });
  return Result;
}


std::vector<TEXTESCAPE>
GREENBOOK::FindCodes(const std::string& Text, const bool IsPart) {
  std::vector<TEXTESCAPE> Result;
  auto Add = [&](const size_t Start, const size_t End, const std::string& New) {
    if (Start < End) Result.push_back({ (INT)Start, (INT)(End - Start), New });
  };
  const std::vector<ENTRY> Entries = Read(Text, IsPart);
  std::string Series;
  if (!Entries.empty()) Add(0, Entries[0].Start, " ");
  for (size_t x = 0; x < Entries.size(); x++) {
    const ENTRY& Entry = Entries[x];
    const size_t Next =
      x + 1 < Entries.size() ? Entries[x+1].Start : Text.size();
    const std::string Written = Text.substr(Entry.Start, Entry.End - Entry.Start);
    std::string New;		// if all of it is another text
    if (Entry.Name == "SRC") Series = Written;
    else if (Entry.Name == "WKU") New = Number(Written);
    else if (Entry.Name == "APN" && Entry.Section == "PATN")
      New = Application(Written, Series);
    else if (Entry.Name == "OCL" || Entry.Name == "XCL") New = UsClass(Written);
    else if (Entry.Name == "ICL") New = WorldClass(Written);
    else if (Entry.Name == "CNT" && Written.size() == 3) New = Written.substr(0, 2);
    // It can be longer than before. The blanks and the next name leave space
    // for that.
    if (!New.empty() && New != Written && New.size() < Next - Entry.Start) {
      Add(Entry.Start, Next, New + " ");
      continue;
    }
    for (const PIECE& Piece : FindPieces(Text, Entry))
      Add(Piece.Start, Piece.End, Piece.Kind == PIECE::HIGH ? "^" : Piece.Text);
    Add(Entry.End, Next, " ");
  }
  return Result;
}


std::string
GREENBOOK::Number(const std::string& Wku) {
  std::string Text = Trimmed(Wku), Result;
  if (Text.size() == 9) Text.pop_back();
  size_t At = 0;
  while (At < Text.size() && isalpha((UCHR)Text[At])) Result += Text[At++];
  while (At + 1 < Text.size() && Text[At] == '0') At++;
  return Result + Text.substr(At);
}


std::string
GREENBOOK::Application(const std::string& Apn, const std::string& Src) {
  const std::string Text = Trimmed(Apn), Series = Trimmed(Src);
  if (Text.size() != 7 || !IsNumber(Text.substr(0, 6)) || Series.size() != 1)
    return Text;
  if (Series == "D") return "29" + Text.substr(0, 6);
  return IsNumber(Series) ? "0" + Series + Text.substr(0, 6) : Text;
}


std::string
GREENBOOK::UsClass(const std::string& Written) {
  // Three places for the class, three for the subclass, and what is after its
  // point. The point is only there in some of them.
  if (Written.size() < 4 || Written.find('/') != std::string::npos)
    return Trimmed(Written);
  std::string Class;
  for (const char c : Written.substr(0, 3))
    if (!strchr(Blanks, c)) Class += c;
  const std::string Rest = Trimmed(Written.substr(3));
  if (Class.empty() || Rest.empty()) return Trimmed(Written);
  const std::string Whole = Trimmed(Written.substr(3, 3));
  const std::string Part = Written.size() > 6 ? Trimmed(Written.substr(6)) : "";
  if (IsNumber(Whole) && IsNumber(Part)) return Class + "/" + Whole + "." + Part;
  return Class + "/" + Rest;
}


std::string
GREENBOOK::WorldClass(const std::string& Written) {
  const std::string Text = Trimmed(Written);
  if (Text.size() < 8 || !isalpha((UCHR)Text[0]) ||
      !IsNumber(Text.substr(1, 2)) || !isalpha((UCHR)Text[3]) ||
      Text.find('/') != std::string::npos)
    return Text;
  const std::string Group = Trimmed(Text.substr(4, 3)),
    Subgroup = Trimmed(Text.substr(7));
  if (!IsNumber(Group) || !IsNumber(Subgroup)) return Text;
  return Text.substr(0, 4) + " " + Group + "/" + Subgroup;
}
