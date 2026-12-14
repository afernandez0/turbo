#ifndef TURBO_RECENTFILES_H
#define TURBO_RECENTFILES_H

#include <string>
#include <vector>

// The most recently opened files (or projects), newest first, persisted in
// '<config dir>/recents.json' (e.g. '~/.config/turbo/recents.json'), under
// a key of their own ("files", "projects").
class RecentFiles
{
public:

    static constexpr size_t maxFiles = 5;

    explicit RecentFiles(std::string key) noexcept : key(std::move(key)) {}

    void load() noexcept;
    // Moves 'path' to the front, adding it if needed, and saves the list.
    // The file is read again first, so that turbo instances running at the
    // same time don't drop each other's entries.
    void add(const std::string &path) noexcept;
    void remove(const std::string &path) noexcept;

    const std::vector<std::string> &files() const noexcept { return list; }

private:

    std::string key;
    std::vector<std::string> list;

    void save() noexcept;
};

#endif // TURBO_RECENTFILES_H
