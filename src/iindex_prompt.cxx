/// @file iindex_prompt.cxx
/// @brief Implementation of the Iindex interactive prompts.
#include "iindex_prompt.hxx"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#endif

namespace iindex_prompt {

namespace {

bool ReadLine(FILE *in, std::string &line) {
  line.clear();
  int c;
  bool any = false;
  while ((c = fgetc(in)) != EOF) {
    any = true;
    if (c == '\n') break;
    line.push_back((char)c);
  }
  if (!any) return false;
  while (!line.empty() && (line.back() == '\r' || isspace((unsigned char)line.back())))
    line.pop_back();
  size_t b = 0;
  while (b < line.size() && isspace((unsigned char)line[b])) b++;
  line.erase(0, b);
  return true;
}

bool EqualsNoCase(const std::string &a, const std::string &b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++)
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
  return true;
}

std::string Quote(const std::string &s) {
  if (!s.empty() && s.find_first_of(" \t'\"\\$`;&|<>()") == std::string::npos)
    return s;
  std::string r = "'";
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '\'') r += "'\\''";
    else r.push_back(s[i]);
  }
  return r + "'";
}

} // namespace

bool IsInteractive() {
#ifdef _WIN32
  return false;
#else
  return isatty(STDIN_FILENO) && isatty(STDERR_FILENO);
#endif
}

bool PromptLine(FILE *in, FILE *out, const std::string &question,
                const std::string &def, std::string &answer) {
  fprintf(out, "%s", question.c_str());
  if (!def.empty()) fprintf(out, " [%s]", def.c_str());
  fprintf(out, ": ");
  fflush(out);
  std::string line;
  if (!ReadLine(in, line)) return false;
  answer = line.empty() ? def : line;
  return true;
}

bool PromptYesNo(FILE *in, FILE *out, const std::string &question,
                 bool def, bool &answer) {
  for (;;) {
    fprintf(out, "%s [%s]: ", question.c_str(), def ? "Y/n" : "y/N");
    fflush(out);
    std::string line;
    if (!ReadLine(in, line)) return false;
    if (line.empty()) { answer = def; return true; }
    if (EqualsNoCase(line, "y") || EqualsNoCase(line, "yes")) { answer = true; return true; }
    if (EqualsNoCase(line, "n") || EqualsNoCase(line, "no")) { answer = false; return true; }
    fprintf(out, "Please answer y or n.\n");
  }
}

bool PromptChoice(FILE *in, FILE *out, const std::string &title,
                  const std::vector<std::string> &choices,
                  const std::string &def, std::string &answer) {
  fprintf(out, "%s\n", title.c_str());
  for (size_t i = 0; i < choices.size(); i++)
    fprintf(out, "  %2zu) %s\n", i + 1, choices[i].c_str());
  for (;;) {
    fprintf(out, "Choose a number or name");
    if (!def.empty()) fprintf(out, " [%s]", def.c_str());
    fprintf(out, ": ");
    fflush(out);
    std::string line;
    if (!ReadLine(in, line)) return false;
    if (line.empty()) {
      if (def.empty()) { answer.clear(); return true; }
      answer = def;
      return true;
    }
    char *end = nullptr;
    long n = strtol(line.c_str(), &end, 10);
    if (*end == '\0' && n >= 1 && (size_t)n <= choices.size()) {
      answer = choices[(size_t)n - 1];
      return true;
    }
    for (size_t i = 0; i < choices.size(); i++) {
      if (EqualsNoCase(line, choices[i])) { answer = choices[i]; return true; }
    }
    fprintf(out, "'%s' is not one of the choices.\n", line.c_str());
  }
}

std::string BuildCommandLine(const std::string &db, const std::string &doctype,
                             bool append, bool recursive,
                             const std::vector<std::string> &files) {
  std::string cmd = "Iindex";
  if (!db.empty()) cmd += " -d " + Quote(db);
  if (!doctype.empty()) cmd += " -t " + Quote(doctype);
  if (append) cmd += " -a";
  if (recursive) cmd += " -r";
  for (size_t i = 0; i < files.size(); i++) {
    // Leave wildcards unquoted so they read the way a user would type them.
    const std::string &f = files[i];
    if (f.find_first_of("*?") != std::string::npos &&
        f.find_first_of(" \t'\"") == std::string::npos)
      cmd += " " + f;
    else
      cmd += " " + Quote(f);
  }
  return cmd;
}

} // namespace iindex_prompt
