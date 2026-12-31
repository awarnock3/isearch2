/*@@@
File:		nestedtags.hxx
Description:	Finds the ends of elements that have others of the same name
		inside them. For SGMLTAG, SGMLNORM and HTML.
@@@*/

#ifndef NESTEDTAGS_HXX
#define NESTEDTAGS_HXX

#include <ctype.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>

#include "gdt.h"

/// For each tag in Tags, a list that ends with a null pointer, the tag that
/// ends it. "/name" ends the last "name" that is still open. There is a null
/// pointer for all tags of a name if not each of them has an end, as "li" and
/// "p" in much HTML: then nobody can tell which one an end belongs to. NameOf
/// gives the name of a tag, without the "/", or "" for one that has no end.
template <class NAMEOF> std::vector<CHR*>
NestedEnds(CHR* const* Tags, NAMEOF NameOf) {
  struct NAME {
    std::vector<size_t> All, Open;
    bool Bad = false;
  };
  std::map<std::string, NAME> Names;
  std::vector<CHR*> Ends;
  bool AnyEnd = false;		// "</>" ends any element
  for (size_t x = 0; Tags[x]; x++) {
    Ends.push_back(nullptr);
    const bool IsEnd = (Tags[x][0] == '/');
    const std::string Key = NameOf(Tags[x] + (IsEnd ? 1 : 0));
    if (Key.empty()) {
      AnyEnd = AnyEnd || (IsEnd && Tags[x][1] == '\0');
      continue;
    }
    NAME& Name = Names[Key];
    if (!IsEnd) {
      Name.All.push_back(x);
      Name.Open.push_back(x);
    } else if (Name.Open.empty()) {
      Name.Bad = true;
    } else {
      Ends[Name.Open.back()] = Tags[x];
      Name.Open.pop_back();
    }
  }
  for (const auto& Entry : Names)
    if (AnyEnd || Entry.second.Bad || !Entry.second.Open.empty())
      for (const size_t x : Entry.second.All) Ends[x] = nullptr;
  return Ends;
}

/// Whether a tag is an element without content, as "br/" is in XML. The slash
/// at the end of an address without quotes belongs to the address.
inline bool
IsEmptyElement(const CHR* Tag) {
  const size_t Length = strlen(Tag);
  if (Length < 2 || Tag[Length - 1] != '/')
    return false;
  const char Before = Tag[Length - 2];
  return strchr(Tag, '=') == nullptr || isspace((UCHR)Before) ||
    Before == '"' || Before == '\'';
}

/// The name of a tag as it is compared: in small letters, up to the first
/// space.
inline std::string
TagName(const CHR* Tag) {
  std::string Name;
  for (; *Tag && !isspace((UCHR)*Tag); Tag++)
    Name += (char)tolower((UCHR)*Tag);
  return Name;
}

/// The same, but "" for a tag that has no end.
inline std::string
NameWithEnd(const CHR* Tag) {
  return IsEmptyElement(Tag) ? "" : TagName(Tag);
}

#endif
