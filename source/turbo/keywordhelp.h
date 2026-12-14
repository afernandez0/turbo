#ifndef TURBO_KEYWORDHELP_H
#define TURBO_KEYWORDHELP_H

#include <string_view>

// Short built-in descriptions of the C and C++ keywords and preprocessor
// directives, for Help > Topic Search (as Turbo C++ had).
struct KeywordHelp
{
    const char *summary; // One sentence.
    const char *details; // More sentences, or null.
    const char *example; // Lines of code, or null.
};

// 'word' is a keyword (e.g. "while") or a directive with its '#' (e.g.
// "#include"). Returns null if there is no description for it.
const KeywordHelp *findKeywordHelp(std::string_view word) noexcept;

#endif // TURBO_KEYWORDHELP_H
