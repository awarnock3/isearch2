// $Id: cgi-util.cxx,v 1.9 1998/05/12 16:48:05 cnidr Exp $
/***********************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery and
Retrieval, 1996. 

Permission to use, copy, modify, distribute, and sell this software and
its documentation, in whole or in part, for any purpose is hereby granted
without fee, provided that

1. The above copyright notice and this permission notice appear in all
copies of the software and related documentation. Notices of copyright
and/or attribution which appear at the beginning of any file included in
this distribution must remain intact. 

2. Users of this software agree to make their best efforts (a) to return
to MCNC any improvements or extensions that they make, so that these may
be included in future releases; and (b) to inform MCNC/CNIDR of noteworthy
uses of this software. 

3. The names of MCNC and Clearinghouse for Networked Information Discovery
and Retrieval may not be used in any advertising or publicity relating to
the software without the specific, prior written permission of MCNC/CNIDR. 

THE SOFTWARE IS PROVIDED "AS-IS" AND WITHOUT WARRANTY OF ANY KIND,
EXPRESS, IMPLIED OR OTHERWISE, INCLUDING WITHOUT LIMITATION, ANY WARRANTY
OF MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE. 

IN NO EVENT SHALL MCNC/CNIDR BE LIABLE FOR ANY SPECIAL, INCIDENTAL,
INDIRECT OR CONSEQUENTIAL DAMAGES OF ANY KIND, OR ANY DAMAGES WHATSOEVER
RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER OR NOT ADVISED OF THE
POSSIBILITY OF DAMAGE, AND ON ANY THEORY OF LIABILITY, ARISING OUT OF OR
IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE. 
************************************************************************/

/*@@@
File:          	cgi-util.cxx
Version:        1.04
$Revision: 1.9 $
Description:    CGI utilities
Authors:        Kevin Gamiel, kgamiel@cnidr.org
		Tim Gemma, stone@k12.cnidr.org
@@@*/

// change record:
// reset z and initialized entry_point to fix "GET" method    9/25/96 dtw
// ISEARCH2-CLEANUP: processed 2026-08-16
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#include <string.h>
#include <ctype.h>
#include <algorithm>
#include "cgi-util.hxx"

using namespace std;

/// Reads a number of bytes from the environment. False if there is no such
/// variable, or if it is no number. One that is too long becomes the largest.
static bool ReadByteCount(const CHR* name, unsigned long long* count)
{
  const CHR *text = getenv(name);
  if (text == nullptr || text[0] == '\0' ||
      text[strspn(text, "0123456789")] != '\0') {
    return false;
  }
  *count = strtoull(text, nullptr, 10);
  return true;
}

// BUGFIX #9 (docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx): this read any number
// of bytes into memory, and a body that ended too early was used as it was.
INT ReadRequestBody(std::string* Body, STRING* Error)
{
  Body->clear();
  unsigned long long limit = 0, length = 0;
  if (!ReadByteCount("ISEARCH_MAX_BODY", &limit) || limit == 0) {
    limit = 1048576;
  }
  const CHR *length_text = getenv("CONTENT_LENGTH");
  const bool has_length = (length_text != nullptr && length_text[0] != '\0');
  if (has_length && !ReadByteCount("CONTENT_LENGTH", &length)) {
    *Error = "Content-Length must be a number.";
    return 400;
  }
  // One byte more than allowed shows that there are too many.
  const unsigned long long wanted = has_length ? length : limit + 1;
  if (wanted <= limit || !has_length) {
    CHR buffer[16384];
    while (Body->size() < wanted) {
      const unsigned long long left = wanted - Body->size();
      cin.read(buffer, left < sizeof(buffer) ? left : sizeof(buffer));
      if (cin.gcount() <= 0) break;
      Body->append(buffer, (size_t)cin.gcount());
    }
  }
  if (wanted > limit && (has_length || Body->size() > limit)) {
    Body->clear();
    *Error = "The request is too large.";
    return 413;
  }
  if (has_length && Body->size() < length) {
    *Error = "The request is shorter than its Content-Length.";
    return 400;
  }
  return 0;
}

/// Decodes a name or a value, and leaves out the blanks at its end if Trim.
static PCHR Decoded(const std::string& Text, const bool Trim) {
  PCHR Result = new CHR[Text.length() + 1];
  strcpy(Result, Text.c_str());
  plustospace(Result);
  unescape_url(Result);
  size_t Length = strlen(Result);
  while (Trim && Length > 0 && Result[Length-1] == ' ') Result[--Length] = '\0';
  return Result;
}


// BUGFIX #1, #2, #5 and #10 (docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx): the
// names and values went into buffers of 256 bytes. First they ran over them, and
// later they were cut there without a word, so a long query was another one. An
// encoded '&' is part of a value, so the text is split before it is decoded.
void CGIAPP::AddFields(const std::string& Text, const bool IsQuery) {
  entry_count = 0;
  for (size_t At = 0; At < Text.length() && entry_count < CGI_MAXENTRIES; ) {
    const size_t End = std::min(Text.find('&', At), Text.length());
    const size_t Sign = std::min(Text.find('=', At), End);
    const std::string Name = Text.substr(At, Sign - At);
    const std::string Value = Sign < End ? Text.substr(Sign + 1, End - Sign - 1) : "";
    // In a URL, a word by itself is a value without a name.
    const bool NoValue = IsQuery && Value.empty();
    name[entry_count] = Decoded(NoValue ? "" : Name, false);
    value[entry_count] = Decoded(NoValue ? Name : Value, true);
    entry_count++;
    At = End + 1;
  }
}


/*
# Class: CGIAPP
# Method: GetInput
# Comments: Reads Forms data from standard input, parses out arguments.
*/

void CGIAPP::GetInput() {
  const CHR *meth, *query=nullptr;

  if ((meth = getenv("REQUEST_METHOD"))==nullptr) {
    cout << "Unable to get request_method" << endl;
    exit(1);
  }
  if (!strcmp(meth,"POST")) {
    Method=POST;
  } else {
    if (!strcmp(meth,"GET")) {
      query = getenv("QUERY_STRING");
      if (query == nullptr) {
        query = "";
      }
      Method=GET;
    } else {
      cout << "This program is to be referenced with a METHOD of POST or GET.\n";
      cout << "If you don't understand this, see this ";
      cout << "<A HREF=\"http://www.ncsa.uiuc.edu/SDG/Software/Mosaic/";
      cout << "Docs/fill-out-forms/overview.html\">forms overview</A>" << endl;
      exit (1);
    }
  }
  // Build the list of cgi entries
  if (Method==POST) {
    entry_count=0;
    // BUGFIX #4: the fields were read straight from cin, up to the next
    // '&'. No '&' follows the last field, so that read went on past
    // CONTENT_LENGTH until the web server closed the pipe, which it need
    // not do (RFC 3875, section 4.2): the program and the browser then
    // waited for each other. Read exactly the body first, then split it.
    // See docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx.
    const CHR *length = getenv("CONTENT_LENGTH");
    std::string text;
    STRING error;
    const INT status = (length != nullptr && length[0] != '\0')
      ? ReadRequestBody(&text, &error) : 0;
    if (status != 0) {
      cout << "Status: " << status << "\nContent-Type: text/plain\n\n"
           << error << endl;
      exit(0);
    }
    AddFields(text, false);
  } else {  // Get
    AddFields(query, true);
  }
}


CGIAPP::CGIAPP() {
  INT i;
  for (i = 0; i < CGI_MAXENTRIES; i++) {
    name[i] = nullptr;
    value[i] = nullptr;
  }
  entry_count = 0;
  GetInput();
}

void CGIAPP::Display() {
  INT x;
  for (x=0;x<entry_count;x++) {
    cout << name[x] << " = " << value[x] << "<br>\n";
  }
}

// BUGFIX #6 (docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx): these did not check
// i. The API reads until it gets nullptr, so 100 fields made it read past the
// end of the arrays.
PCHR CGIAPP::GetName(INT4 i) {
  if (i < 0 || i >= entry_count) return nullptr;
  return name[i];
}

PCHR CGIAPP::GetValue(INT4 i) {
  if (i < 0 || i >= entry_count) return nullptr;
  return value[i];
}

PCHR CGIAPP::GetValueByName(const CHR *field) {
  if ((field==nullptr) || (field[0]=='\0'))
    return nullptr;
  INT i;
  for (i=0;i<entry_count;i++) {
    if ((name[i]==nullptr)||(value[i]==nullptr))
      return nullptr;
    if (!strcmp(name[i], field)) {
      if (value[i] != nullptr) {
        return value[i];
      }
      return nullptr;
    }
  }
  return nullptr;

}

CGIAPP::~CGIAPP() {
  INT i;
  for (i=0;i<entry_count;i++) {
    delete [] name[i];
    delete [] value[i];
  }
}


CHR x2c(PCHR what) {
    CHR digit;
    digit = (what[0] >= 'A' ? ((what[0] & 0xdf) - 'A')+10 : (what[0] - '0'));
    digit *= 16;
    digit += (what[1] >= 'A' ? ((what[1] & 0xdf) - 'A')+10 : (what[1] - '0'));
    return(digit);
}

/// Whether a character is a hexadecimal digit.
static INT ishex(CHR c) {
    return isdigit(static_cast<unsigned char>(c)) ||
           (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

void unescape_url(PCHR url) {
    INT x,y;
    for(x=0,y=0;url[y];++x,++y) {
      if((url[x] = url[y]) == '%' &&
         url[y+1] != '\0' &&
         url[y+2] != '\0' &&
         ishex(url[y+1]) &&
         ishex(url[y+2])) {
        url[x] = x2c(&url[y+1]);
        y+=2;
      }
    }
    url[x] = '\0';
}

void plustospace(PCHR str) {
  INT x;
  for(x=0;str[x];x++)
    if(str[x] == '+')
      str[x] = ' ';
}

void spacetoplus(PCHR str) {
  INT x;
  for(x=0;str[x];x++)
    if(str[x] == ' ')
      str[x] = '+';
}

void escape_url(PCHR url, PCHR out) {
  INT x, y = 0;
  for(x = 0; url[x]; ++x) {
    if (isalnum(static_cast<unsigned char>(url[x])) || (url[x] == ' ')) {
      out[y++] = url[x];
    } else {
      const unsigned char byte = static_cast<unsigned char>(url[x]);
      snprintf(&out[y], 4, "%%%02X", byte);
      y += 3;
    }
  }
  out[y] = '\0';
  spacetoplus(out);
}

STRING UrlEncode(const STRING& Text) {
  CHR *text = Text.NewCString();
  std::string out(3*strlen(text) + 1, '\0');
  escape_url(text, &out[0]);
  delete [] text;
  return STRING(out.c_str());
}

STRING UrlPath(const STRING& Text) {
  std::string out;
  const CHR *text = Text;
  for (STRINGINDEX i = 0; i < Text.GetLength(); i++) {
    const unsigned char byte = static_cast<unsigned char>(text[i]);
    if ((byte < 128 && isalnum(byte)) || strchr("-._~/", byte)) {
      out += text[i];
    } else {
      CHR code[4];
      snprintf(code, sizeof(code), "%%%02X", byte);
      out += code;
    }
  }
  return STRING(out.c_str());
}

INT NumberIn(const CHR *Text, INT Default, INT Lowest, INT Highest) {
  if (Text == nullptr) return Default;
  const long long Number = strtoll(Text, nullptr, 10);
  if (Number < Lowest) return Lowest;
  if (Number > Highest) return Highest;
  return static_cast<INT>(Number);
}

/// Writes a hidden field of a form.
static void PrintHidden(const CHR *Name, const STRING& Value) {
  cout << "<INPUT TYPE=\"HIDDEN\" NAME=\"" << Name << "\" VALUE=\""
       << HtmlText(Value) << "\">" << endl;
}

void PAGEBUTTON::Print() const {
  // "//name" at the start would be another web server.
  const CHR *dir = CgiDir;
  while (*dir == '/' || *dir == '\\') dir++;
  cout << "<FORM ACTION=\"/" << HtmlText(UrlPath(dir)) << "/" << Program
#if defined(_WIN32) || defined (MSDOS)
       << ".cmd"
#endif
       << "\" METHOD=\"POST\">" << endl;
  PrintHidden("CGI_BIN", CgiDir);
  PrintHidden("START", STRING(Start));
  PrintHidden("MAXHITS", STRING(MaxHits));
  PrintHidden("ISEARCH_TERM", Query);
  PrintHidden("SEARCH_TYPE", SearchType);
  if (All) PrintHidden("OPERATOR", "AND");
  PrintHidden("ELEMENT_SET", ElementSet);
  PrintHidden("DATABASE", Database);
  cout << "<INPUT TYPE=\"SUBMIT\" VALUE=\"" << HtmlText(Label) << "\">" << endl;
  cout << "</FORM>" << endl;
}

STRING ExtractPathParam(const CHR *pathInfo, INT paramIndex) {
  STRING result;
  if (!pathInfo) return result;
  
  const CHR *ptr = pathInfo;
  INT index = 0;
  
  // Skip leading slash if present
  if (*ptr == '/') ptr++;
  
  // Extract path segments separated by '/'
  while (*ptr && index <= paramIndex) {
    if (index == paramIndex) {
      // Found target segment, extract until next '/' or end
      const CHR *start = ptr;
      while (*ptr && *ptr != '/') ptr++;
      result = STRING(start, ptr - start);
      return result;
    }
    // Move to next segment
    while (*ptr && *ptr != '/') ptr++;
    if (*ptr == '/') ptr++;
    index++;
  }
  return result;
}

/// What is left of file after the folder root, with its "/", or null if the
/// file is not in there.
static const CHR *PathBelow(const CHR *file, const CHR *root)
{
  size_t length = strlen(root);
  while (length > 0 && root[length-1] == '/') length--;
  if (strncmp(file, root, length) != 0) return nullptr;
  file += length;
  return (*file == '/' || *file == '\\') ? file : nullptr;
}

// BUGFIX #7 (docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx): the programs looked
// for DOCUMENT_ROOT anywhere in the name of the file, so /var/www2/a.html got
// the link "2/a.html" if it was /var/www.
const CHR *UrlOfFile(const CHR *file)
{
  const CHR *root = getenv("DOCUMENT_ROOT");
  if (file == nullptr || root == nullptr || root[0] == '\0') return nullptr;
  const CHR *url = PathBelow(file, root);
#if !defined(_WIN32) && !defined(MSDOS)
  if (url == nullptr) {
    // The index may have the real name of a folder that is a link.
    CHR *real_root = realpath(root, nullptr);
    if (real_root != nullptr) {
      url = PathBelow(file, real_root);
      free(real_root);
    }
  }
#endif
  return url;
}
