#ifndef API_JSON_HXX
#define API_JSON_HXX

#include <ctype.h>
#include <string.h>

#include <string>

#include "common.hxx"
#include "gdt.h"
#include "string.hxx"

/// Reads a JSON text from left to right, for the bodies of POST requests.
/// Each method reads one thing if it comes next.
class JsonReader {
public:
  /// A reader for a JSON text, which has to stay in memory.
  explicit JsonReader(const CHR *text)
    : p(text != nullptr ? text : ""), pos(0), len(strlen(p))
  {
  }

  /// Goes past spaces and line ends.
  void SkipWs()
  {
    while (pos < len && isspace((unsigned char)p[pos])) {
      pos++;
    }
  }

  /// Goes past c if it comes next. False if it does not.
  bool Consume(CHR c)
  {
    SkipWs();
    if (pos < len && p[pos] == c) {
      pos++;
      return true;
    }
    return false;
  }

  /// Whether c comes next.
  bool Peek(CHR c)
  {
    SkipWs();
    return pos < len && p[pos] == c;
  }

  /// Reads a string with its escapes. False if there is none here.
  bool ParseString(STRING *out)
  {
    if (out == nullptr) return false;
    SkipWs();
    if (pos >= len || p[pos] != '"') return false;
    pos++;

    std::string result;
    while (pos < len) {
      CHR c = p[pos++];
      if (c == '"') {
        *out = result.c_str();
        return true;
      }
      if (c == '\\') {
        if (pos >= len) return false;
        CHR e = p[pos++];
        switch (e) {
          case '"': result.push_back('"'); break;
          case '\\': result.push_back('\\'); break;
          case '/': result.push_back('/'); break;
          case 'b': result.push_back('\b'); break;
          case 'f': result.push_back('\f'); break;
          case 'n': result.push_back('\n'); break;
          case 'r': result.push_back('\r'); break;
          case 't': result.push_back('\t'); break;
          // BUGFIX #2 and #7 (docs/BUG_CATALOG.md#isearch-cgiapi_requesthxx-isearch-cgiapi_requestcxx):
          // this put a '?' for every one of these, and later refused those
          // that are not in ISO 8859-1.
          case 'u': {
            const INT read = ReadJsonEscape(p + pos, len - pos, &result);
            if (read == 0) return false;
            pos += read;
            break;
          }
          default:
            return false;
        }
      } else {
        result.push_back(c);
      }
    }
    return false;
  }

  /// Reads true or false. False if neither is here.
  bool ParseBool(bool *out)
  {
    if (out == nullptr) return false;
    SkipWs();
    if (pos + 4 <= len && strncmp(p + pos, "true", 4) == 0) {
      pos += 4;
      *out = true;
      return true;
    }
    if (pos + 5 <= len && strncmp(p + pos, "false", 5) == 0) {
      pos += 5;
      *out = false;
      return true;
    }
    return false;
  }

  /// Reads a number as text. False if there is none here.
  bool ParseNumberToken(STRING *out)
  {
    if (out == nullptr) return false;
    SkipWs();
    size_t start = pos;
    if (pos < len && (p[pos] == '-' || p[pos] == '+')) pos++;
    bool have_digits = false;
    while (pos < len && isdigit((unsigned char)p[pos])) {
      have_digits = true;
      pos++;
    }
    if (pos < len && p[pos] == '.') {
      pos++;
      while (pos < len && isdigit((unsigned char)p[pos])) {
        have_digits = true;
        pos++;
      }
    }
    if (!have_digits) return false;
    if (pos < len && (p[pos] == 'e' || p[pos] == 'E')) {
      pos++;
      if (pos < len && (p[pos] == '+' || p[pos] == '-')) pos++;
      bool exp_digits = false;
      while (pos < len && isdigit((unsigned char)p[pos])) {
        exp_digits = true;
        pos++;
      }
      if (!exp_digits) return false;
    }
    *out = STRING(p + start, pos - start);
    return true;
  }

  /// Whether nothing is left but spaces.
  bool AtEnd()
  {
    SkipWs();
    return pos >= len;
  }

private:
  const CHR *p;
  size_t pos;
  size_t len;
};

#endif
