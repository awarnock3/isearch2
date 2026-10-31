/// @file iindex_prompt.hxx
/// @brief Plain line-oriented prompts used by Iindex to ask for missing options.
///
/// Dependency-free (stdio + std::string only) so it can be unit tested with
/// fmemopen() streams. Every prompt returns false on EOF (treated as cancel).
#ifndef IINDEX_PROMPT_HXX
#define IINDEX_PROMPT_HXX

#include <stdio.h>
#include <string>
#include <vector>

namespace iindex_prompt {

/// @brief True when both stdin and stderr are terminals.
bool IsInteractive();

/// @brief Ask a free-text question; empty input yields @p def.
bool PromptLine(FILE *in, FILE *out, const std::string &question,
                const std::string &def, std::string &answer);

/// @brief Ask a yes/no question; empty input yields @p def. Re-asks on junk.
bool PromptYesNo(FILE *in, FILE *out, const std::string &question,
                 bool def, bool &answer);

/// @brief Show a numbered list and accept a number or a (case-insensitive) name.
/// Empty input yields @p def (which may be empty, meaning "no choice").
/// Re-asks on invalid input.
bool PromptChoice(FILE *in, FILE *out, const std::string &title,
                  const std::vector<std::string> &choices,
                  const std::string &def, std::string &answer);

/// @brief Render the equivalent Iindex command line, shell-quoting as needed.
std::string BuildCommandLine(const std::string &db, const std::string &doctype,
                             bool append, bool recursive,
                             const std::vector<std::string> &files);

} // namespace iindex_prompt

#endif
