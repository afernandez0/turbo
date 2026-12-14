#include <turbo/compilermessages.h>

#include <ctype.h>
#include <sys/stat.h>

namespace turbo {

static bool regularFileExists(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

static std::string_view trimLeft(std::string_view s) noexcept
{
    while (!s.empty() && isspace((unsigned char) s.front()))
        s.remove_prefix(1);
    return s;
}

static bool startsWith(std::string_view s, std::string_view prefix) noexcept
{
    return s.substr(0, prefix.size()) == prefix;
}

// The number of leading digits in 's'.
static size_t digits(std::string_view s) noexcept
{
    size_t n = 0;
    while (n < s.size() && isdigit((unsigned char) s[n]))
        ++n;
    return n;
}

static int toInt(std::string_view s) noexcept
{
    int n = 0;
    for (char c : s)
        if (n < 100000000)
            n = n*10 + (c - '0');
    return n;
}

static CompilerMessage::Kind kindOf(std::string_view text) noexcept
{
    text = trimLeft(text);
    if (startsWith(text, "error") || startsWith(text, "fatal error"))
        return CompilerMessage::Error;
    if (startsWith(text, "warning"))
        return CompilerMessage::Warning;
    if (startsWith(text, "note"))
        return CompilerMessage::Note;
    return CompilerMessage::Other;
}

CompilerOutputParser::CompilerOutputParser(std::string dir) noexcept :
    fileExists(regularFileExists),
    dirs {std::move(dir)}
{
}

bool CompilerOutputParser::makeLocation( std::string_view path, std::string_view line,
                                         std::string_view column, CompilerMessage &msg ) const
{
    while (startsWith(path, "./"))
        path.remove_prefix(2);
    if (path.empty() || line.empty())
        return false;
    std::string full {path};
    if (full[0] != '/' && !dirs.back().empty())
        full = dirs.back() + "/" + full;
    if (!fileExists(full))
        return false;
    msg.path = std::move(full);
    msg.line = toInt(line);
    msg.column = toInt(column);
    return msg.line > 0;
}

CompilerMessage CompilerOutputParser::parse(std::string_view text)
{
    CompilerMessage msg;
    std::string_view s = trimLeft(text);

    // make[1]: Entering directory '/path'
    if (startsWith(s, "make"))
    {
        for (auto [what, entering] : {std::pair {": Entering directory ", true}, {": Leaving directory ", false}})
        {
            auto pos = s.find(what);
            if (pos == std::string_view::npos)
                continue;
            auto dir = s.substr(pos + std::string_view(what).size());
            // Quoted with '...' or `...'.
            if (dir.size() >= 2 && (dir.front() == '\'' || dir.front() == '`') && dir.back() == '\'')
            {
                dir = dir.substr(1, dir.size() - 2);
                if (entering)
                    dirs.emplace_back(dir);
                else if (dirs.size() > 1)
                    dirs.pop_back();
            }
            return msg;
        }
    }

    // Python: File "path", line 12, in function
    if (startsWith(s, "File \""))
    {
        auto end = s.find("\", line ", 6);
        if (end != std::string_view::npos)
        {
            auto rest = s.substr(end + 8);
            makeLocation(s.substr(6, end - 6), rest.substr(0, digits(rest)), {}, msg);
            return msg;
        }
    }

    // Rust: --> src/main.rs:3:5
    if (startsWith(s, "--> "))
        s.remove_prefix(4);

    // GCC: In file included from a.h:3,
    //                       from b.c:1:
    bool include = false;
    for (std::string_view prefix : {"In file included from ", "from "})
        if (startsWith(s, prefix))
        {
            s.remove_prefix(prefix.size());
            include = true;
        }

    // path:line[:column][:,] text
    for (size_t colon = s.find(':'); colon != std::string_view::npos; colon = s.find(':', colon + 1))
    {
        auto rest = s.substr(colon + 1);
        size_t n = digits(rest);
        if (n == 0)
            continue;
        auto line = rest.substr(0, n);
        rest.remove_prefix(n);
        std::string_view column;
        if (!rest.empty() && rest[0] == ':' && (n = digits(rest.substr(1))) > 0)
        {
            column = rest.substr(1, n);
            rest.remove_prefix(1 + n);
        }
        // Something must follow, so that e.g. timestamps are not mistaken for locations.
        if (!rest.empty() && rest[0] != ':' && rest[0] != ',')
            continue;
        if (rest.empty() && column.empty() && !include)
            continue;
        if (makeLocation(s.substr(0, colon), line, column, msg))
        {
            msg.kind = include ? CompilerMessage::Note : kindOf(rest.empty() ? rest : rest.substr(1));
            return msg;
        }
    }
    return msg;
}

std::string stripTerminalCodes(std::string_view line)
{
    std::string out;
    out.reserve(line.size());
    for (size_t i = 0; i < line.size(); ++i)
    {
        char c = line[i];
        if (c == '\x1B' && i + 1 < line.size() && line[i + 1] == '[')
        {
            // CSI: parameters, then a final byte in '@'..'~'.
            i += 2;
            while (i < line.size() && !(line[i] >= '@' && line[i] <= '~'))
                ++i;
        }
        else if (c != '\r')
            out.push_back(c);
    }
    return out;
}

} // namespace turbo
