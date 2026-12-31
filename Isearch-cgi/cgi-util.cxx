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
#include <limits>
#include <sstream>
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

/*
# Class: CGIAPP
# Method: GetInput
# Comments: Reads Forms data from standard input, parses out arguments.
*/

void CGIAPP::GetInput() {
  INT x, y, z, len, nn;
  CHR temp1[256], temp2[256], temp3[256];
  CHR EmptyQuery[1] = "";
  CHR *meth, *query=nullptr;

  if ((meth = (char *)getenv("REQUEST_METHOD"))==nullptr) {
    cout << "Unable to get request_method" << endl;
    exit(1);
  }
  if (!strcmp(meth,"POST")) {
    Method=POST;
  } else {
    if (!strcmp(meth,"GET")) {
      query = (char *)getenv("QUERY_STRING");
      if (query == nullptr) {
        // BUGFIX #3: this pointed query at a string-literal "" instead
        // of a mutable buffer, but plustospace()/unescape_url() just
        // below both write through their argument unconditionally
        // (unescape_url() always writes a '\0' terminator even for an
        // already-empty string) -- a write to read-only literal memory,
        // undefined behavior that crashes on a typical modern OS.
        // Confirmed with a standalone repro under ASan before fixing:
        // AddressSanitizer: SEGV ... WRITE ... in unescape_url ... in
        // CGIAPP::GetInput -- triggered by simply not having a
        // QUERY_STRING set for a GET request. See
        // docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx.
        query = EmptyQuery;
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
    std::istringstream body(text);
    for (x = 0; body.peek() != EOF; x++) {
      if (x >= CGI_MAXENTRIES) {
        break;
      }
      // BUGFIX #1: this told getline the buffer was ContentLen+1 bytes
      // -- the *remaining POST body length*, entirely attacker-
      // controlled via the Content-Length header -- when temp1 is
      // actually a fixed 256-byte stack array. A POST body over 255
      // bytes with no '&' in the first 255 overflowed the stack.
      // Confirmed with a standalone repro under ASan before fixing:
      // AddressSanitizer: stack-buffer-overflow ... in
      // std::istream::getline ... in CGIAPP::GetInput. Capping the
      // read at the buffer's real size fixes the overflow; a field
      // that doesn't fit is then truncated (getline sets failbit
      // without extracting the delimiter), so the remainder up to the
      // real '&' is discarded here to keep the parser aligned with the
      // stream instead of misreading the leftover bytes as the next
      // field. See docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx.
      body.getline(temp1,sizeof(temp1),'&');
      // An empty field ("a=1&&b=2") sets no error flag here.
      if (body.fail()) {
        if (body.eof())
          break;
        body.clear();
        body.ignore(std::numeric_limits<std::streamsize>::max(), '&');
      }
      entry_count++;
      len=strlen(temp1);
      for (y=0;temp1[y]!='=' && y<len;y++) {
        temp2[y]=temp1[y];
      }
      temp2[y]='\0';
      y++;
      for (z=0;y<len;y++) {
        temp3[z]=temp1[y];
        z++;
      }
      temp3[z]='\0';
      plustospace(temp3);
      unescape_url(temp3);
      name[x]=new CHR[strlen(temp2)+1];
      strcpy(name[x],temp2);

      // Trim trailing blanks off the string before we stick it into Value
      for (nn=(INT)strlen(temp3)-1;nn>=0;nn--) {
	if(temp3[nn] == ' ')
	  temp3[nn]='\0';
	else
	  break;
      }

      value[x]=new CHR[strlen(temp3)+1];
      strcpy(value[x],temp3);
    }
  } else {  // Get
    entry_count=0;
    y=0;
    z=0;
    len=strlen(query);
    for (x=0;y<len;x++) {
      if (x >= CGI_MAXENTRIES) {
        break;
      }
      // BUGFIX #2: these two loops copied one query-string byte per
      // iteration into temp1/temp2 (each a fixed 256-byte stack array)
      // with no bound on z at all -- QUERY_STRING is the entire URL
      // query, fully attacker-controlled with no length limit enforced
      // before this code runs, so a single name or value segment over
      // 255 bytes overflowed the stack. Confirmed with a standalone
      // repro under ASan before fixing (a 400-byte field name):
      // AddressSanitizer: stack-buffer-overflow ... in
      // CGIAPP::GetInput. Unlike the POST case above, this is plain
      // in-memory array iteration (not a stream), so capping the write
      // -- while still advancing y through the whole field -- keeps y
      // correctly aligned with the '='/'&' delimiters; only the
      // written copy is truncated. See
      // docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx.
      while ((query[y]!='=') && (query[y]!='&') && (y<len)) {
        if (z < (INT)sizeof(temp1)-1)
          temp1[z++]=query[y];
        y++;
      }
      temp1[z]='\0';
      z=0;
      if (query[y]=='=') {
        y++;
        while ((query[y]!='&') && (y<len)) {
          if (z < (INT)sizeof(temp2)-1)
            temp2[z++]=query[y];
          y++;
        }
      }
      y++;
      temp2[z]='\0';
      // BUGFIX #5: the whole query string used to be decoded before it was
      // split, so an encoded '&' or '=' inside a value was taken for a
      // separator: "term=AT%26T" searched for "AT". Split first, then
      // decode each part, as the POST branch does. See
      // docs/BUG_CATALOG.md#isearch-cgicgi-utilhxx.
      plustospace(temp1);
      unescape_url(temp1);
      plustospace(temp2);
      unescape_url(temp2);
      z = 0;  // dtw patch for GET ?
      if (temp2[0]=='\0') {
        name[x]=new CHR[1];
        strcpy(name[x],"");

	// Trim trailing blanks off the string before we stick it into Value
	for (nn=(INT)strlen(temp1)-1;nn>=0;nn--) {
	  if(temp1[nn] == ' ')
	    temp1[nn]='\0';
	  else
	    break;
	}

        value[x]=new CHR[strlen(temp1)+1];
        strcpy(value[x],temp1);
      } else {
        name[x]=new CHR[strlen(temp1)+1];
        strcpy(name[x],temp1);

	// Trim trailing blanks off the string before we stick it into Value
	for (nn=(INT)strlen(temp2)-1;nn>=0;nn--) {
	  if(temp2[nn] == ' ')
	    temp2[nn]='\0';
	  else
	    break;
	}

        value[x]=new CHR[strlen(temp2)+1];
        strcpy(value[x],temp2);
      }
      entry_count++;
      z=0;
    }
    entry_count = x;  // dtw patch for GET ?
  }  // Get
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
