/*@@@
File:		xmltext.hxx
Description:	Class XMLTEXT - reads XML and XHTML piece by piece
@@@*/

#ifndef XMLTEXT_HXX
#define XMLTEXT_HXX

#include <map>
#include <string>

#include "defs.hxx"

// Reads XML from its start to its end, and does not stop at mistakes: what is
// not a tag is text. Names come in small letters and without what is before
// their ":", so "w:pStyle" is "pstyle".
class XMLTEXT {
public:
  enum KIND { DONE, OPEN, CLOSE, TEXT };

  /// Reads from Data, in the code that it says it is in.
  XMLTEXT(const std::string& Data);
  /// Goes to the next piece. "<br/>" gives OPEN and then CLOSE.
  KIND Next();
  /// The name of the tag.
  const std::string& GetName() const { return Name; }
  /// The text, or that of an attribute of the tag, in UTF-8. An attribute that
  /// is not there is empty.
  const std::string& GetText() const { return Text; }
  std::string GetAttribute(const char* Attribute) const;

  /// Data in UTF-8. It may be in UTF-16 or an 8-bit code.
  static std::string ToUtf8(const std::string& Data);
  /// Text with the letters that entities such as "&eacute;" or "&#233;" stand
  /// for.
  static std::string Decoded(const std::string& Text);

private:
  /// Reads the tag that begins at Next. Returns false if it is not one.
  bool ReadTag();

  std::string Data;		// UTF-8
  size_t      At;		// the next piece
  std::string Name, Text;
  std::map<std::string, std::string> Attributes;
  bool        IsClosing, IsEmpty;
};

#endif
