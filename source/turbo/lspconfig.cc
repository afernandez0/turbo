#include <tvision/tv.h>

#include "lspconfig.h"
#include "apputils.h"
#include "settings.h"
#include <turbo/lsp/process.h>
#include <turbo/tpath.h>
#include <stdlib.h>
#include <sys/stat.h>

using turbo::lsp::json;
using turbo::Language;

static std::vector<LspServerConfig> builtInServers()
{
    return {
        {
            "cpp", {"c", "cpp", "objective-c", "objective-cpp"},
            {{"clangd"}},
            {"compile_commands.json", "compile_flags.txt", ".clangd", ".git"},
            nullptr,
        },
        {
            "python", {"python"},
            {{"pylsp"}, {"pyright-langserver", "--stdio"}, {"basedpyright-langserver", "--stdio"}},
            {"pyproject.toml", "setup.py", "setup.cfg", "requirements.txt", ".git"},
            nullptr,
            true,
        },
        {
            "rust", {"rust"},
            {{"rust-analyzer"}},
            {"Cargo.toml", ".git"},
            nullptr,
        },
    };
}

static std::string expandHome(std::string path)
{
    if (path == "~" || path.rfind("~/", 0) == 0)
        if (const char *home = getenv("HOME"))
            path.replace(0, 1, home);
    return path;
}

static bool readStringArray(const json &j, std::vector<std::string> &out)
{
    if (!j.is_array())
        return false;
    std::vector<std::string> result;
    for (auto &e : j)
    {
        if (!e.is_string())
            return false;
        result.push_back(e.get<std::string>());
    }
    out = std::move(result);
    return true;
}

static void applyOverrides(LspConfig &config, const json &j, std::vector<std::string> &warnings)
{
    if (!j.is_object())
    {
        warnings.push_back("settings.json: 'lsp' must be an object");
        return;
    }
    if (auto it = j.find("enabled"); it != j.end())
    {
        if (it->is_boolean())
            config.enabled = it->get<bool>();
        else
            warnings.push_back("settings.json: 'lsp.enabled' must be a boolean");
    }
    if (auto it = j.find("autoCompletion"); it != j.end())
    {
        if (it->is_boolean())
            config.autoCompletion = it->get<bool>();
        else
            warnings.push_back("settings.json: 'lsp.autoCompletion' must be a boolean");
    }
    auto servers = j.find("servers");
    if (servers == j.end())
        return;
    if (!servers->is_object())
    {
        warnings.push_back("settings.json: 'lsp.servers' must be an object");
        return;
    }
    for (auto &[key, value] : servers->items())
    {
        if (!value.is_object())
        {
            warnings.push_back("settings.json: 'lsp.servers." + key + "' must be an object");
            continue;
        }
        LspServerConfig *server = nullptr;
        for (auto &s : config.servers)
            if (s.key == key)
                server = &s;
        bool isNew = !server;
        LspServerConfig newServer {key, {}, {}, {".git"}, nullptr};
        if (isNew)
            server = &newServer;

        if (auto it = value.find("command"); it != value.end())
        {
            std::vector<std::string> command;
            if (readStringArray(*it, command) && !command.empty())
            {
                command[0] = expandHome(command[0]);
                server->commands = {command};
                if (turbo::lsp::Process::findExecutable(command[0]).empty())
                    warnings.push_back("settings.json: 'lsp.servers." + key + ".command': '" + command[0] + "' not found");
            }
            else
                warnings.push_back("settings.json: 'lsp.servers." + key + ".command' must be a non-empty array of strings");
        }
        if (auto it = value.find("languages"); it != value.end())
            if (!readStringArray(*it, server->languageIds))
                warnings.push_back("settings.json: 'lsp.servers." + key + ".languages' must be an array of strings");
        if (auto it = value.find("rootMarkers"); it != value.end())
            if (!readStringArray(*it, server->rootMarkers))
                warnings.push_back("settings.json: 'lsp.servers." + key + ".rootMarkers' must be an array of strings");
        if (auto it = value.find("initializationOptions"); it != value.end())
            server->initializationOptions = *it;
        if (auto it = value.find("enabled"); it != value.end() && *it == false)
        {
            // Disabled servers are kept with no commands, so that they are never started.
            server->commands.clear();
        }

        if (isNew)
        {
            if (newServer.languageIds.empty() || newServer.commands.empty())
                warnings.push_back("settings.json: new server 'lsp.servers." + key + "' needs 'command' and 'languages'");
            else
                config.servers.push_back(std::move(newServer));
        }
    }
}

LspConfig LspConfig::load(const Settings &settings, std::vector<std::string> &warnings)
{
    LspConfig config;
    config.servers = builtInServers();
    if (!settings.lsp.is_null())
        applyOverrides(config, settings.lsp, warnings);
    return config;
}

const LspServerConfig *LspConfig::findForLanguage(std::string_view languageId) const noexcept
{
    if (!enabled || languageId.empty())
        return nullptr;
    for (auto &server : servers)
        for (auto &id : server.languageIds)
            if (id == languageId)
                return &server;
    return nullptr;
}

std::string_view lspLanguageId(const Language *language, std::string_view path) noexcept
{
    if (language == &Language::CPP)
    {
        auto ext = TPath::extname(path);
        if (ext == ".c")
            return "c";
        if (ext == ".m")
            return "objective-c";
        if (ext == ".mm")
            return "objective-cpp";
        return "cpp";
    }
    static const struct { const Language *language; std::string_view id; } ids[] =
    {
        {&Language::Python, "python"},
        {&Language::Rust, "rust"},
        {&Language::Go, "go"},
        {&Language::JavaScript, "javascript"},
        {&Language::JSON, "json"},
        {&Language::HTML, "html"},
        {&Language::XML, "xml"},
        {&Language::CSS, "css"},
        {&Language::Bash, "shellscript"},
        {&Language::Lua, "lua"},
        {&Language::Ruby, "ruby"},
        {&Language::PHP, "php"},
        {&Language::CSharp, "csharp"},
        {&Language::YAML, "yaml"},
        {&Language::Markdown, "markdown"},
        {&Language::SQL, "sql"},
        {&Language::Perl, "perl"},
        {&Language::Makefile, "makefile"},
        {&Language::LaTex, "latex"},
        {&Language::Pascal, "pascal"},
        {&Language::Erlang, "erlang"},
    };
    for (auto &e : ids)
        if (e.language == language)
            return e.id;
    return {};
}

const std::vector<std::string> *findServerCommand(const LspServerConfig &config) noexcept
{
    for (auto &command : config.commands)
        if (!command.empty() && !turbo::lsp::Process::findExecutable(command[0]).empty())
            return &command;
    return nullptr;
}

static bool exists(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

std::string findWorkspaceRoot(std::string_view filePath, const std::vector<std::string> &markers)
{
    std::string fileDir {TPath::dirname(filePath)};
    std::string dir = fileDir;
    while (true)
    {
        for (auto &marker : markers)
            if (exists(dir + "/" + marker))
                return dir;
        auto slash = dir.find_last_of('/');
        if (slash == std::string::npos || dir == "/")
            break;
        dir = slash == 0 ? "/" : dir.substr(0, slash);
    }
    return fileDir;
}
