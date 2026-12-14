#ifndef TURBO_INCLUDES_H
#define TURBO_INCLUDES_H

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace turbo {

// A C/C++ '#include' (or '#include_next', or Objective-C's '#import').
struct IncludeDirective
{
    std::string name; // E.g. "turbo/editor.h".
    bool angled; // '<name>' rather than '"name"'.
};

// Parses a line of code. Returns nothing if it is not an include directive.
std::optional<IncludeDirective> parseIncludeDirective(std::string_view line);

// Looks for the included file and returns its path, or an empty string.
// Quoted includes are searched in 'includingDir' first; then both kinds
// are searched in 'searchDirs', in order.
std::string findIncludeFile( const IncludeDirective &include, std::string_view includingDir,
                             const std::vector<std::string> &searchDirs );

// Directories where includes are likely to be found when the compiler's
// include paths are unknown: 'fileDir' and its ancestors, each with its
// 'include' subdirectory, followed by the usual system directories.
std::vector<std::string> defaultIncludeDirs(std::string_view fileDir);

} // namespace turbo

#endif // TURBO_INCLUDES_H
