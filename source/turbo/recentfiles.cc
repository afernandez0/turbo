#include <tvision/tv.h>

#include "recentfiles.h"
#include "apputils.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

// Empty if it cannot be determined.
static std::string configPath() noexcept
{
    auto dir = getConfigDir();
    return dir.empty() ? std::string() : dir + "/recents.json";
}

void RecentFiles::load() noexcept
{
    list.clear();
    auto path = configPath();
    if (path.empty())
        return;
    std::ifstream f(path);
    if (!f)
        return;
    try
    {
        auto j = json::parse(f);
        auto files = j.find(key);
        if (files != j.end() && files->is_array())
            for (auto &file : *files)
                if ( file.is_string() && list.size() < maxFiles &&
                     std::find(list.begin(), list.end(), file.get<std::string>()) == list.end() )
                    list.push_back(file.get<std::string>());
    }
    catch (const std::exception &)
    {
        // A broken file is ignored, and replaced when the list changes.
    }
}

void RecentFiles::save() noexcept
{
    auto path = configPath();
    if (path.empty())
        return;
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    try
    {
        // The other lists in the file are kept.
        json j = json::object();
        if (std::ifstream in(path); in)
            try
            {
                j = json::parse(in);
                if (!j.is_object())
                    j = json::object();
            }
            catch (const std::exception &)
            {
            }
        j[key] = list;
        std::ofstream f(path, std::ios::trunc);
        f << j.dump(4) << '\n';
    }
    catch (const std::exception &)
    {
    }
}

void RecentFiles::add(const std::string &path) noexcept
{
    if (path.empty())
        return;
    load();
    list.erase(std::remove(list.begin(), list.end(), path), list.end());
    list.insert(list.begin(), path);
    if (list.size() > maxFiles)
        list.resize(maxFiles);
    save();
}

void RecentFiles::remove(const std::string &path) noexcept
{
    load();
    list.erase(std::remove(list.begin(), list.end(), path), list.end());
    save();
}
