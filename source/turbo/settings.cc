#include "settings.h"
#include "apputils.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <ctype.h>

namespace fs = std::filesystem;
using json = nlohmann::json;

static std::string settingsPath() noexcept
{
    auto dir = getConfigDir();
    return dir.empty() ? std::string() : dir + "/settings.json";
}

static json defaultSettings()
{
    return {
        {"theme", "lightplus"},
        {"editor", {
            {"lineNumbers", true}, {"lineWrapping", true}, {"autoIndent", true},
            {"tabWidth", 4}, {"indentWidth", 4}, {"useSpaces", true},
        }},
        {"lsp", {{"enabled", true}, {"autoCompletion", true}, {"servers", json::object()}}},
        {"run", {{"compileCommand", "make"}, {"makeCommand", "make"}, {"runCommand", ""}, {"arguments", ""}}},
    };
}

// Reads the items of 'run' in 'j' that are set. 'file' is for warnings.
static void readRun( const json &j, Settings::Run &run, const std::string &file,
                     std::vector<std::string> &warnings )
{
    auto it = j.find("run");
    if (it == j.end())
        return;
    if (!it->is_object())
    {
        warnings.push_back(file + ": 'run' must be an object");
        return;
    }
    const std::pair<const char *, std::string *> items[] =
    {
        {"compileCommand", &run.compileCommand},
        {"makeCommand", &run.makeCommand},
        {"runCommand", &run.runCommand},
        {"arguments", &run.arguments},
    };
    for (auto [name, value] : items)
        if (auto item = it->find(name); item != it->end())
        {
            if (item->is_string())
                *value = item->get<std::string>();
            else
                warnings.push_back(file + ": 'run." + name + "' must be a string");
        }
}

std::string Settings::path() noexcept
{
    return settingsPath();
}

static void readEditor( const json &j, Settings::Editor &editor,
                        std::vector<std::string> &warnings )
{
    auto it = j.find("editor");
    if (it == j.end())
        return;
    if (!it->is_object())
    {
        warnings.push_back("settings.json: 'editor' must be an object");
        return;
    }
    const std::pair<const char *, bool *> flags[] =
    {
        {"lineNumbers", &editor.lineNumbers},
        {"lineWrapping", &editor.lineWrapping},
        {"autoIndent", &editor.autoIndent},
        {"useSpaces", &editor.useSpaces},
    };
    for (auto [name, value] : flags)
        if (auto item = it->find(name); item != it->end())
        {
            if (item->is_boolean())
                *value = item->get<bool>();
            else
                warnings.push_back(std::string("settings.json: 'editor.") + name + "' must be a boolean");
        }
    const std::pair<const char *, int *> widths[] =
    {
        {"tabWidth", &editor.tabWidth},
        {"indentWidth", &editor.indentWidth},
    };
    for (auto [name, value] : widths)
        if (auto item = it->find(name); item != it->end())
        {
            if (item->is_number_integer() && 1 <= item->get<int>() && item->get<int>() <= 16)
                *value = item->get<int>();
            else
                warnings.push_back(std::string("settings.json: 'editor.") + name + "' must be a number from 1 to 16");
        }
}

Settings Settings::load(std::vector<std::string> &warnings)
{
    Settings settings;
    auto path = settingsPath();
    if (path.empty())
        return settings;
    std::error_code ec;
    if (!fs::exists(path, ec))
    {
        fs::create_directories(fs::path(path).parent_path(), ec);
        std::ofstream f(path);
        f << defaultSettings().dump(4) << '\n';
        return settings;
    }
    std::ifstream f(path);
    if (!f)
        return settings;
    try
    {
        auto j = json::parse(f, nullptr, true, true);
        if (!j.is_object())
        {
            warnings.push_back("settings.json: the top-level value must be an object");
            return settings;
        }
        if (auto it = j.find("theme"); it != j.end())
        {
            if (it->is_string())
                settings.theme = it->get<std::string>();
            else
                warnings.push_back("settings.json: 'theme' must be a string");
        }
        readEditor(j, settings.editor, warnings);
        if (auto it = j.find("lsp"); it != j.end())
            settings.lsp = *it;
        readRun(j, settings.run, "settings.json", warnings);
    }
    catch (const std::exception &e)
    {
        warnings.push_back(std::string("settings.json: ") + e.what());
    }
    return settings;
}

void Settings::applyProject(const std::string &path, std::vector<std::string> &warnings)
{
    std::ifstream f(path);
    if (!f)
        return;
    std::string name = fs::path(path).filename().string();
    try
    {
        auto j = json::parse(f, nullptr, true, true);
        if (!j.is_object())
        {
            warnings.push_back(name + ": the top-level value must be an object");
            return;
        }
        readRun(j, run, name, warnings);
    }
    catch (const std::exception &e)
    {
        warnings.push_back(name + ": " + e.what());
    }
}

/////////////////////////////////////////////////////////////////////////
// Editing the file as text, so that comments are kept.

// Skips whitespace and comments. Returns false on an unterminated comment.
static bool skipSpace(std::string_view s, size_t &i) noexcept
{
    while (i < s.size())
    {
        if (isspace((unsigned char) s[i]))
            ++i;
        else if (s.substr(i, 2) == "//")
            i = std::min(s.find('\n', i), s.size());
        else if (s.substr(i, 2) == "/*")
        {
            size_t end = s.find("*/", i + 2);
            if (end == std::string_view::npos)
                return false;
            i = end + 2;
        }
        else
            break;
    }
    return true;
}

// Skips the string literal at 'i'.
static bool skipString(std::string_view s, size_t &i) noexcept
{
    for (++i; i < s.size(); ++i)
        if (s[i] == '\\')
            ++i;
        else if (s[i] == '"')
            return ++i, true;
    return false;
}

// Skips the value at 'i', which may contain objects, arrays and comments,
// up to the ',' or '}' that follows it. 'end' receives where the value
// itself ends, before any spaces or comments.
static bool skipValue(std::string_view s, size_t &i, size_t &end) noexcept
{
    int depth = 0;
    end = i;
    while (i < s.size())
    {
        char c = s[i];
        if (isspace((unsigned char) c) || c == '/')
        {
            size_t j = i;
            if (!skipSpace(s, i) || i == j) // A '/' that doesn't start a comment.
                return false;
            continue;
        }
        if ((c == ',' || c == '}' || c == ']') && depth == 0)
            break;
        if (c == '"')
        {
            if (!skipString(s, i))
                return false;
        }
        else
        {
            if (c == '{' || c == '[')
                ++depth;
            else if (c == '}' || c == ']')
                --depth;
            ++i;
        }
        end = i;
    }
    return depth == 0;
}

// Finds the value of the top-level 'key' in 's'. If it is missing,
// 'begin' == 'end' is where a new member can be inserted, and 'empty'
// tells whether the object has no members.
static bool findMember( std::string_view s, std::string_view key,
                        size_t &begin, size_t &end, bool &empty ) noexcept
{
    size_t i = 0;
    if (!skipSpace(s, i) || i == s.size() || s[i] != '{')
        return false;
    size_t open = ++i;
    empty = true;
    while (true)
    {
        if (!skipSpace(s, i) || i == s.size())
            return false;
        if (s[i] == '}')
            break;
        if (s[i] != '"')
            return false;
        size_t keyBegin = i;
        if (!skipString(s, i))
            return false;
        bool found;
        try
        {
            found = json::parse(s.substr(keyBegin, i - keyBegin)).get<std::string>() == key;
        }
        catch (const std::exception &)
        {
            return false;
        }
        if (!skipSpace(s, i) || i == s.size() || s[i] != ':')
            return false;
        ++i;
        if (!skipSpace(s, i))
            return false;
        size_t valueBegin = i, valueEnd;
        if (!skipValue(s, i, valueEnd) || valueEnd == valueBegin)
            return false;
        if (found)
        {
            begin = valueBegin;
            end = valueEnd;
            return true;
        }
        empty = false;
        if (!skipSpace(s, i) || i == s.size())
            return false;
        if (s[i] == ',')
            ++i;
        else if (s[i] != '}')
            return false;
    }
    begin = end = open;
    return true;
}

// Sets the item at 'keys' to 'value' in the JSON text, keeping the rest
// as it is. Missing objects along the way are added.
static bool setMember(std::string &text, const std::vector<std::string> &keys, const json &value)
{
    size_t base = 0;
    for (size_t i = 0; i < keys.size(); ++i)
    {
        size_t begin, end;
        bool empty;
        if (!findMember(std::string_view(text).substr(base), keys[i], begin, end, empty))
            return false;
        begin += base;
        end += base;
        if (begin != end && i + 1 < keys.size())
        {
            base = begin; // Into the object.
            continue;
        }
        if (begin != end)
            text.replace(begin, end - begin, value.dump());
        else
        {
            // The missing objects, with the value innermost. New members go
            // first, so that comments stay where they are.
            json member = value;
            for (size_t j = keys.size(); j-- > i + 1;)
                member = json {{keys[j], member}};
            std::string indent((i + 1) * 4, ' ');
            std::string dumped;
            for (char c : member.dump(4))
                dumped += c == '\n' ? "\n" + indent : std::string(1, c);
            text.insert( begin, "\n" + indent + json(keys[i]).dump() + ": " + dumped +
                                (empty ? "\n" + std::string(i * 4, ' ') : ",") );
        }
        return true;
    }
    return false;
}

// Writes 'text' to 'path' as a whole new file, so that a failure doesn't
// leave half of it.
static bool replaceFile(const std::string &path, const std::string &text)
{
    auto tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << text;
        if (!f.flush())
            return false;
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    return !ec;
}

bool Settings::setIn(const std::string &path, const std::vector<std::string> &keys, const json &value) noexcept
{
    try
    {
        std::ifstream f(path);
        if (!f)
            return false;
        std::string text {std::istreambuf_iterator<char>(f), {}};
        // Only valid files are edited, so that nothing is lost.
        const auto parsed = json::parse(text, nullptr, true, true);
        (void) parsed;
        return setMember(text, keys, value) && replaceFile(path, text);
    }
    catch (const std::exception &)
    {
        return false;
    }
}

bool Settings::set(std::string_view key, const json &value) noexcept
{
    auto path = settingsPath();
    if (path.empty())
        return false;
    try
    {
        std::error_code ec;
        std::string text;
        if (fs::exists(path, ec))
        {
            std::ifstream f(path);
            if (!f)
                return false;
            text.assign(std::istreambuf_iterator<char>(f), {});
            // Only valid files are edited, so that nothing is lost.
            const auto parsed = json::parse(text, nullptr, true, true);
            (void) parsed;
        }
        else
        {
            fs::create_directories(fs::path(path).parent_path(), ec);
            text = defaultSettings().dump(4) + '\n';
        }
        return setMember(text, {std::string(key)}, value) && replaceFile(path, text);
    }
    catch (const std::exception &)
    {
        return false;
    }
}
