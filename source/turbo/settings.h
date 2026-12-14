#ifndef TURBO_SETTINGS_H
#define TURBO_SETTINGS_H

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

// The user's settings, in '<config dir>/settings.json'
// (e.g. '~/.config/turbo/settings.json'):
//
//     {
//         "theme": "lightplus",
//         "editor": {
//             "lineNumbers": true,
//             "lineWrapping": true,
//             "autoIndent": true,
//             "tabWidth": 4,
//             "indentWidth": 4,
//             "useSpaces": true
//         },
//         "lsp": {
//             "enabled": true,
//             "autoCompletion": true,
//             "servers": {
//                 "python": { "command": ["~/venv/bin/pylsp"] }
//             }
//         },
//         "run": {
//             "compileCommand": "make",
//             "makeCommand": "make",
//             "runCommand": "./main",
//             "arguments": "--verbose"
//         }
//     }
struct Settings
{
    // The id of the color theme (see 'themes.h'), or empty if not set.
    std::string theme;

    // The initial state of new editors (the toggles in Options can change
    // it for each one).
    struct Editor
    {
        bool lineNumbers {true}; // In source files (with a known language).
        bool lineWrapping {true};
        bool autoIndent {true};
        int tabWidth {4};
        int indentWidth {4};
        bool useSpaces {true}; // Whether indenting inserts spaces or tabs.
    } editor;

    // The language server configuration, as found in the file (null if
    // absent). It is interpreted by 'LspConfig::load'.
    nlohmann::json lsp;

    // Empty items are not set.
    struct Run
    {
        // Run by 'sh -c' for Run > Compile, Make and Run (which builds
        // first with the make command).
        std::string compileCommand;
        std::string makeCommand;
        // The program run by Run > Run, followed by 'arguments'.
        std::string runCommand;
        std::string arguments;
    } run;

    // If the file does not exist, it is created with the defaults.
    // Problems found in the file are appended to 'warnings'.
    static Settings load(std::vector<std::string> &warnings);
    // '<config dir>/settings.json', or empty if it cannot be determined.
    static std::string path() noexcept;
    // Overrides the items set in the project settings file 'path' (see
    // 'project.h'). Only 'run' is read from it.
    void applyProject(const std::string &path, std::vector<std::string> &warnings);
    // Sets the top-level 'key' to 'value' in the file, which is created if
    // needed. The rest of the file, including comments, is kept as is.
    // Fails if the file can't be read or parsed.
    static bool set(std::string_view key, const nlohmann::json &value) noexcept;
    // Likewise, for the item at 'keys' (e.g. {"run", "arguments"}) of the
    // JSON file 'path', which must exist (e.g. '.project.json').
    static bool setIn( const std::string &path, const std::vector<std::string> &keys,
                       const nlohmann::json &value ) noexcept;
};

#endif // TURBO_SETTINGS_H
