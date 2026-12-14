#ifndef TURBO_SESSION_H
#define TURBO_SESSION_H

#include <string>
#include <vector>

// The files that were open when turbo was last closed, persisted in
// '<config dir>/last.json' (e.g. '~/.config/turbo/last.json'). The first
// file is the one that had the focus, followed by the others in most
// recently used order.
namespace session
{

std::vector<std::string> load() noexcept;
void save(const std::vector<std::string> &files) noexcept;

} // namespace session

#endif // TURBO_SESSION_H
