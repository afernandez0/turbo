#include "project.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace project
{

std::string normalize(std::string_view dir)
{
    std::error_code ec;
    fs::path p = fs::absolute(fs::path(dir), ec).lexically_normal();
    std::string s = p.string();
    while (s.size() > 1 && s.back() == '/')
        s.pop_back();
    return s;
}

std::string settingsPath(std::string_view dir)
{
    return (fs::path(dir) / fileName).string();
}

bool isProject(std::string_view dir) noexcept
{
    std::error_code ec;
    return fs::is_regular_file(settingsPath(dir), ec);
}

std::string find(std::string_view dir)
{
    for (fs::path p = dir; !p.empty(); p = p.parent_path())
    {
        if (isProject(p.string()))
            return p.string();
        if (p == p.parent_path())
            break;
    }
    return {};
}

bool create(std::string_view dir, const std::string &compileCommand, std::string &error)
{
    std::ofstream f(settingsPath(dir));
    f << json({{"run", {
        {"compileCommand", compileCommand},
        {"makeCommand", compileCommand},
        {"runCommand", ""},
        {"arguments", ""},
    }}}).dump(4) << '\n';
    if (!f.flush())
    {
        error = "cannot write '" + settingsPath(dir) + "'";
        return false;
    }
    return true;
}

} // namespace project
