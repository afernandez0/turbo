#include <turbo/includes.h>

#include <sys/stat.h>

namespace turbo {

static void skipBlanks(std::string_view &s)
{
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
        s.remove_prefix(1);
}

static bool consume(std::string_view &s, std::string_view word)
{
    if (s.substr(0, word.size()) != word)
        return false;
    s.remove_prefix(word.size());
    return true;
}

std::optional<IncludeDirective> parseIncludeDirective(std::string_view line)
{
    skipBlanks(line);
    if (!consume(line, "#"))
        return std::nullopt;
    skipBlanks(line);
    if (!consume(line, "include_next") && !consume(line, "include") && !consume(line, "import"))
        return std::nullopt;
    skipBlanks(line);
    if (line.empty() || (line.front() != '"' && line.front() != '<'))
        return std::nullopt;
    bool angled = line.front() == '<';
    line.remove_prefix(1);
    size_t end = line.find(angled ? '>' : '"');
    if (end == std::string_view::npos || end == 0)
        return std::nullopt;
    return IncludeDirective {std::string(line.substr(0, end)), angled};
}

static bool isFile(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

static std::string join(std::string_view dir, std::string_view name)
{
    std::string path(dir);
    if (!path.empty() && path.back() != '/')
        path.push_back('/');
    path.append(name);
    return path;
}

std::string findIncludeFile( const IncludeDirective &include, std::string_view includingDir,
                             const std::vector<std::string> &searchDirs )
{
    if (include.name.empty())
        return {};
    if (include.name.front() == '/')
        return isFile(include.name) ? include.name : std::string();
    if (!include.angled)
        if (auto path = join(includingDir, include.name); isFile(path))
            return path;
    for (auto &dir : searchDirs)
        if (auto path = join(dir, include.name); isFile(path))
            return path;
    return {};
}

std::vector<std::string> defaultIncludeDirs(std::string_view fileDir)
{
    std::vector<std::string> dirs;
    std::string dir(fileDir);
    while (!dir.empty() && dir.back() == '/' && dir.size() > 1)
        dir.pop_back();
    // Projects usually include their headers relative to the project's root
    // or to its 'include' directory.
    for (int depth = 0; depth < 16 && !dir.empty(); ++depth)
    {
        dirs.push_back(dir);
        dirs.push_back(join(dir, "include"));
        if (dir == "/")
            break;
        size_t slash = dir.find_last_of('/');
        dir = slash == 0 ? "/" : slash == std::string::npos ? std::string() : dir.substr(0, slash);
    }
    for (const char *system : {
             "/usr/local/include",
             "/opt/homebrew/include",
             "/usr/include",
             "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1",
             "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include",
         })
        dirs.emplace_back(system);
    return dirs;
}

} // namespace turbo
