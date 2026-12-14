#ifndef TURBO_PROJECT_H
#define TURBO_PROJECT_H

#include <string>
#include <string_view>

// A project is a directory with a '.project.json' file, which holds the
// project's settings. They override the same items of 'settings.json':
//
//     {
//         "run": {
//             "compileCommand": "make"
//         }
//     }
namespace project
{

constexpr std::string_view fileName = ".project.json";

// 'dir' as an absolute path, without '.', '..' or a trailing slash.
std::string normalize(std::string_view dir);
// '<dir>/.project.json'.
std::string settingsPath(std::string_view dir);
// Whether 'dir' has a '.project.json' file.
bool isProject(std::string_view dir) noexcept;
// The closest of 'dir' and its ancestors that is a project, or an empty
// string if there is none.
std::string find(std::string_view dir);
// Creates '.project.json' in 'dir', with 'compileCommand' as its compile
// and make commands. Returns false and fills 'error' if it cannot be
// written.
bool create(std::string_view dir, const std::string &compileCommand, std::string &error);

} // namespace project

#endif // TURBO_PROJECT_H
