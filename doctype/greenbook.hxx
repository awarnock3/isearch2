/*@@@
File:		greenbook.hxx
Description:	Class GREENBOOK - US patents of 1976 to 2001
@@@*/

#ifndef GREENBOOK_HXX
#define GREENBOOK_HXX

#include <string>
#include <vector>

#include "defs.hxx"
#include "doctype.hxx"

// The patent office described this format in a book with a green cover. A patent
// looks like this:
//
//   PATN
//   WKU  058638741
//   APD  19970910
//   TTL  Alkyl ether amine conveyor lubricant
//   INVT
//   NAM  Person Hei; Kimberly L.
//   CTY  Oakdale
//   CLMS
//   NUM  1.
//   PAR  1. A lubricant with CO.sub.2 and .alpha.-olefins, which goes on in
//         the next line.
class GREENBOOK {
public:
  /// A line with a name in front, and those in which it goes on.
  struct ENTRY {
    std::string Section, Name;	// such as INVT and CTY
    size_t      Start, End;	// of the text after the name
  };
  /// A piece of a text that is written in another way than it is read.
  struct PIECE {
    enum KIND {
      SIGN,			// a letter or sign, such as .alpha.
      LOW, HIGH,		// what follows is below or above the line
      BACK			// and here it is on the line again
    } Kind;
    size_t      Start, End;	// where it is
    std::string Text;		// what the sign is, in UTF-8
  };

  /// Whether this is the text of a patent in this format.
  static bool IsPatent(const std::string& Text);
  /// All entries of a patent. If IsPart, Text is only a part of one and begins
  /// within an entry, which then has no name.
  static std::vector<ENTRY> Read(const std::string& Text,
				 const bool IsPart = false);
  /// The signs in one entry of Text.
  static std::vector<PIECE> FindPieces(const std::string& Text,
				       const ENTRY& Entry);
  /// All that is not read as it is written in a patent or in a part of one, and
  /// what it stands for.
  static std::vector<TEXTESCAPE> FindCodes(const std::string& Text,
					   const bool IsPart = false);

  /// The number of a patent without its zeros and the check digit at the end:
  /// 5863874 for 058638741.
  static std::string Number(const std::string& Wku);
  /// The number of an application like those of today: 08926958 for 9269584 in
  /// series 8.
  static std::string Application(const std::string& Apn, const std::string& Src);
  /// A US class as people write it: 508/521 for "508521", D1/101 for "D 1101",
  /// and 340/522.5 for "3405225". The XML of today has them like this, too.
  static std::string UsClass(const std::string& Written);
  /// An international class: "C10M 129/26" for "C10M12926".
  static std::string WorldClass(const std::string& Written);
};

#endif
