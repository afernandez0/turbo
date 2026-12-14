#ifndef TURBO_FILEFINDER_H
#define TURBO_FILEFINDER_H

#include <string>
#include <vector>

class TGroup;

namespace filefinder
{

// The files in 'root' and its subdirectories, as paths relative to it,
// sorted. In a git repository, these are the files git knows about
// (tracked or untracked, but not ignored). Otherwise, all of them except
// those in hidden directories and in usual build and dependency
// directories (e.g. 'build', 'node_modules').
std::vector<std::string> listFiles(const std::string &root);

// Shows the 'Go to File' popup over 'owner', for picking one of 'paths'
// (relative to 'root') by typing some of its letters. 'paths' are shown in
// their order until something is typed. Returns the absolute path of the
// chosen file, or an empty string if cancelled.
std::string execute(TGroup &owner, const std::string &root, const std::vector<std::string> &paths);

} // namespace filefinder

#endif // TURBO_FILEFINDER_H
