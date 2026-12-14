#include "session.h"
#include "apputils.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace session
{

// Empty if it cannot be determined.
static std::string sessionPath() noexcept
{
    auto dir = getConfigDir();
    return dir.empty() ? std::string() : dir + "/last.json";
}

std::vector<std::string> load() noexcept
{
    std::vector<std::string> list;
    auto path = sessionPath();
    if (path.empty())
        return list;
    std::ifstream f(path);
    if (!f)
        return list;
    try
    {
        auto j = json::parse(f);
        auto files = j.find("files");
        if (files != j.end() && files->is_array())
            for (auto &file : *files)
                if (file.is_string())
                    list.push_back(file.get<std::string>());
    }
    catch (const std::exception &)
    {
        // A broken file is treated as an empty session.
    }
    return list;
}

void save(const std::vector<std::string> &files) noexcept
{
    auto path = sessionPath();
    if (path.empty())
        return;
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    try
    {
        std::ofstream f(path, std::ios::trunc);
        f << json({{"files", files}}).dump(4) << '\n';
    }
    catch (const std::exception &)
    {
    }
}

} // namespace session
