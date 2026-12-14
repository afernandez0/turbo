#ifndef TURBO_LSPCONFIG_H
#define TURBO_LSPCONFIG_H

#include <turbo/lsp/protocol.h>
#include <turbo/styles.h>
#include <string>
#include <string_view>
#include <vector>

struct Settings;

struct LspServerConfig
{
    std::string key; // Name of the entry in 'lsp.servers' of 'settings.json' (e.g. "cpp").
    std::vector<std::string> languageIds;
    // Candidate commands. The first one whose executable is found is used.
    std::vector<std::vector<std::string>> commands;
    std::vector<std::string> rootMarkers;
    turbo::lsp::json initializationOptions;
    // Whether it is started with turbo, rather than when the first file
    // of its languages is opened.
    bool startsWithTurbo {false};
};

struct LspConfig
{
    bool enabled {true};
    // Whether the completion popup opens by itself while typing identifiers
    // (it always does on the server's trigger characters, e.g. '.').
    bool autoCompletion {true};
    std::vector<LspServerConfig> servers;

    // Built-in servers, overridden by 'lsp' in 'settings'. Problems found
    // in it are appended to 'warnings'.
    static LspConfig load(const Settings &settings, std::vector<std::string> &warnings);

    const LspServerConfig *findForLanguage(std::string_view languageId) const noexcept;
};

// The LSP language identifier for a file, or an empty string if unknown.
std::string_view lspLanguageId(const turbo::Language *language, std::string_view path) noexcept;

// The first command in 'config' whose executable exists, or null.
const std::vector<std::string> *findServerCommand(const LspServerConfig &config) noexcept;

// The closest ancestor directory of 'filePath' that contains one of
// 'markers', or the directory of 'filePath' if there is none.
std::string findWorkspaceRoot(std::string_view filePath, const std::vector<std::string> &markers);

#endif // TURBO_LSPCONFIG_H
