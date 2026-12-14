#include "apputils.h"
#include <stdlib.h>

active_counter &FileCounter::operator[](std::string_view file) noexcept
{
    // We need to keep at least one copy of 'file' alive.
    // This is because I don't want to use a map of std::string.
    auto it = map.find(file);
    if (it == map.end())
    {
        // Allocate string for the filename. We use a forward_list to avoid
        // reference invalidation.
        const auto &s = strings.emplace_front(file);
        it = map.emplace(s, active_counter()).first;
    }
    return it->second;
}

std::string getConfigDir() noexcept
{
    std::string dir;
#ifdef _WIN32
    if (const char *appData = getenv("APPDATA"))
        dir = appData;
#else
    if (const char *xdg = getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        dir = xdg;
    else if (const char *home = getenv("HOME"))
        dir = std::string(home) + "/.config";
#endif
    if (dir.empty())
        return {};
    return dir + "/turbo";
}
