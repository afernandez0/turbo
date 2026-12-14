#ifndef TURBO_COMPILERMESSAGES_H
#define TURBO_COMPILERMESSAGES_H

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace turbo {

// What a line of compiler output says, as far as it can be told.
struct CompilerMessage
{
    enum Kind : unsigned char
    {
        Other,   // Including locations of unknown kind, e.g. in a Python traceback.
        Error,
        Warning,
        Note,    // Including 'In file included from' lines.
    };

    Kind kind {Other};
    std::string path; // Absolute. Empty if the line has no location.
    int line {0};     // 1-based.
    int column {0};   // 1-based, or 0 if unknown.

    bool hasLocation() const noexcept { return !path.empty(); }
    // Whether 'Next Error' and 'Previous Error' stop at it.
    bool isError() const noexcept { return hasLocation() && kind != Note; }
};

// Reads compiler output line by line. It understands the formats of GCC,
// Clang, Go, Rust ('--> file:line:col') and Python tracebacks, and follows
// the directory changes reported by 'make -w'.
class CompilerOutputParser
{
public:

    // Relative paths are resolved against 'dir'.
    explicit CompilerOutputParser(std::string dir) noexcept;

    // Only locations of existing files are recognized, so that other
    // 'something:123:' text is not taken for one. Replaceable in tests.
    std::function<bool (const std::string &path)> fileExists;

    CompilerMessage parse(std::string_view line);

private:

    std::vector<std::string> dirs;

    bool makeLocation(std::string_view path, std::string_view line, std::string_view column, CompilerMessage &msg) const;
};

// Removes terminal escape sequences (e.g. colors) and carriage returns.
std::string stripTerminalCodes(std::string_view line);

} // namespace turbo

#endif // TURBO_COMPILERMESSAGES_H
