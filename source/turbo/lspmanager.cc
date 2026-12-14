#define Uses_TEventQueue
#define Uses_TGroup
#define Uses_TProgram
#define Uses_TDeskTop
#define Uses_MsgBox
#include <tvision/tv.h>

#include "lspmanager.h"
#include "editwindow.h"
#include "listviews.h"
#include "tooltip.h"
#include "completionpopup.h"
#include "settings.h"
#include <turbo/lsp/hover.h>
#include <turbo/tpath.h>
#include <algorithm>
#include <fstream>
#include <unordered_map>
#include <stdio.h>
#include <stdlib.h>

using namespace turbo::lsp;
using turbo::call;

// Changes are sent once the user stops typing for this long.
static constexpr auto changeDelay = std::chrono::milliseconds(250);
static constexpr size_t maxLogLines = 5000;

static constexpr turbo::Indicator diagIndicators[] =
{
    turbo::idtrDiagError,
    turbo::idtrDiagWarning,
    turbo::idtrDiagInfo,
};

static turbo::Indicator indicatorForSeverity(int severity) noexcept
{
    switch (severity)
    {
        case 1: return turbo::idtrDiagError;
        case 2: return turbo::idtrDiagWarning;
        default: return turbo::idtrDiagInfo;
    }
}

static const char *severityName(int severity) noexcept
{
    switch (severity)
    {
        case 1: return "error";
        case 2: return "warning";
        case 3: return "info";
        default: return "hint";
    }
}

static std::string realPathOf(const std::string &path)
{
    if (char *p = realpath(path.c_str(), nullptr))
    {
        std::string result = p;
        free(p);
        return result;
    }
    return path;
}

// The name of the server's executable or, if it is run by an interpreter
// (e.g. 'python3 server.py'), the name of its script.
static std::string serverName(const std::vector<std::string> &command)
{
    static constexpr std::string_view interpreters[] =
        {"python", "python3", "node", "npx", "java", "sh", "bash", "env", "uv", "uvx"};
    std::string name {TPath::basename(command[0])};
    if (std::find(std::begin(interpreters), std::end(interpreters), name) != std::end(interpreters))
        for (size_t i = 1; i < command.size(); ++i)
            if (!command[i].empty() && command[i][0] != '-')
                return std::string(TPath::basename(command[i]));
    return name;
}

LspManager::LspManager() noexcept
{
}

LspManager::~LspManager()
{
    shutdown();
}

void LspManager::addLog(std::string line)
{
    // 'TURBO_LSP_LOG=<file>' mirrors the log to a file, for debugging.
    static FILE *mirror = [] () -> FILE * {
        const char *path = getenv("TURBO_LSP_LOG");
        return path && *path ? fopen(path, "a") : nullptr;
    }();
    if (mirror)
    {
        fprintf(mirror, "%s\n", line.c_str());
        fflush(mirror);
    }
    logLines.push_back(std::move(line));
    while (logLines.size() > maxLogLines)
        logLines.pop_front();
}

LspManager::Duplicate *LspManager::findDuplicate(EditorWindow &w) noexcept
{
    for (auto &d : duplicates)
        if (d.window == &w)
            return &d;
    return nullptr;
}

LspManager::Document *LspManager::findDocument(EditorWindow &w) noexcept
{
    for (auto &doc : documents)
        if (doc->window == &w)
            return doc.get();
    return nullptr;
}

LspManager::Document *LspManager::findDocument(uint64_t id) noexcept
{
    for (auto &doc : documents)
        if (doc->id == id)
            return doc.get();
    return nullptr;
}

/////////////////////////////////////////////////////////////////////////
// Servers

LspManager::Server &LspManager::getServer(const LspServerConfig &cfg, const std::string &root)
{
    for (auto &s : servers)
        if (s->config == &cfg && s->root == root)
            return *s;
    auto &s = *servers.emplace_back(new Server {&cfg, root, cfg.key, nullptr, {}});
    startServer(s);
    return s;
}

void LspManager::startServer(Server &s)
{
    s.error.clear();
    auto *command = findServerCommand(*s.config);
    if (!command)
    {
        std::string tried;
        for (auto &c : s.config->commands)
            if (!c.empty())
                tried += (tried.empty() ? "" : ", ") + c[0];
        s.error = tried.empty()
            ? "no language server configured for '" + s.config->key + "'"
            : "language server not found (tried: " + tried + ")";
        addLog("[" + s.config->key + "] " + s.error);
        return;
    }
    s.name = serverName(*command);

    Client::Options opts;
    opts.name = s.name;
    opts.command = *command;
    opts.rootPath = s.root;
    opts.initializationOptions = s.config->initializationOptions;
    opts.wakeUp = [] { TEventQueue::wakeUp(); };

    std::string error;
    addLog("[" + s.name + "] starting in " + s.root);
    s.client = Client::start(std::move(opts), error);
    if (!s.client)
    {
        s.error = error;
        addLog("[" + s.name + "] " + error);
        return;
    }
    auto *server = &s;
    s.client->onLog = [this, server] (const std::string &line) {
        addLog("[" + server->name + "] " + line);
    };
    s.client->onInitialized = [this, server] {
        for (auto &doc : documents)
            if (doc->server == server && !doc->opened)
                sendDidOpen(*doc);
        updateStatus(*server);
    };
    s.client->onNotification = [this, server] (const std::string &method, const json &params) {
        if (method == "textDocument/publishDiagnostics")
            handleDiagnostics(*server, params);
    };
    s.client->onApplyEdit = [this, server] (const json &edit, std::string &failure) {
        size_t files = 0;
        return applyWorkspaceEdit( parseWorkspaceEdit(edit), server->client->positionEncoding(),
                                   focusedWindow, failure, files );
    };
    s.client->onExit = [this, server] {
        server->error = "the language server exited (see Code > Language Server Log)";
        for (auto &doc : documents)
            if (doc->server == server)
            {
                doc->opened = false;
                clearDiagnostics(*doc);
            }
        updateStatus(*server);
    };
}

void LspManager::idle()
{
    for (auto *v : std::exchange(viewsToDestroy, {}))
        TObject::destroy(v);
    // By index: callbacks may open files, which may start new servers.
    for (size_t i = 0; i < servers.size(); ++i)
        if (servers[i]->client)
            servers[i]->client->processIncoming();
    auto now = Clock::now();
    for (auto &doc : documents)
        if (doc->opened && doc->sync.hasChanges() && now - doc->lastChange >= changeDelay)
            flushChanges(*doc);
    if (pendingAccept.doc && now >= pendingAccept.deadline)
        finishPendingAccept(); // The server didn't resolve the item in time.
    if (completionPendingDoc && !completionInFlight && now >= completionAfter)
    {
        auto *doc = findDocument(std::exchange(completionPendingDoc, 0));
        if (doc)
            requestCompletion(*doc, false);
    }
    if (signatureDoc && !signatureInFlight && now >= signatureAfter)
    {
        auto *doc = findDocument(std::exchange(signatureDoc, 0));
        if (doc)
            requestSignatureHelp(*doc, false);
    }
    // Deferred actions may run modal views, whose event loops invoke 'idle'
    // again: those nested invocations leave the deferred actions alone.
    if (!runningDeferred && !deferred.empty())
    {
        runningDeferred = true;
        auto actions = std::move(deferred);
        deferred.clear();
        for (auto &action : actions)
            action();
        runningDeferred = false;
    }
}

void LspManager::loadConfig()
{
    if (configLoaded)
        return;
    configLoaded = true;
    std::vector<std::string> warnings;
    auto settings = Settings::load(warnings);
    config = LspConfig::load(settings, warnings);
    for (auto &warning : warnings)
        addLog("[config] " + warning);
    if (!warnings.empty())
        messageBox( "There are problems in the configuration files. "
                    "See Code > Language Server Log for details.",
                    mfWarning | mfOKButton );
}

void LspManager::startServers(const std::string &dir)
{
    if (shuttingDown)
        return;
    loadConfig();
    if (!config.enabled)
        return;
    for (auto &cfg : config.servers)
        if (cfg.startsWithTurbo && !cfg.commands.empty())
            // 'findWorkspaceRoot' expects a file in the directory.
            getServer(cfg, findWorkspaceRoot(dir + "/.", cfg.rootMarkers));
}

void LspManager::shutdown()
{
    if (shuttingDown)
        return;
    shuttingDown = true;
    closeTooltip();
    closeCompletion();
    for (auto *v : std::exchange(viewsToDestroy, {}))
        TObject::destroy(v);
    for (auto &s : servers)
        if (s->client)
            s->client->stop(1000);
    documents.clear();
    duplicates.clear();
    servers.clear();
}

/////////////////////////////////////////////////////////////////////////
// Documents

void LspManager::openDocument(EditorWindow &w)
{
    if (shuttingDown || findDocument(w) || findDuplicate(w))
        return;
    loadConfig();
    auto &path = w.filePath();
    if (path.empty())
        return;
    auto languageId = lspLanguageId(w.getEditor().language, path);
    auto *cfg = config.findForLanguage(languageId);
    if (!cfg || cfg->commands.empty()) // Unknown language or disabled server.
        return;
    std::string realPath = realPathOf(path);
    for (auto &other : documents)
        if (other->realPath == realPath)
        {
            duplicates.push_back({&w, std::move(realPath)});
            if (onStatusChanged)
                onStatusChanged();
            return;
        }
    auto &server = getServer(*cfg, findWorkspaceRoot(path, cfg->rootMarkers));
    auto &doc = *documents.emplace_back(new Document {nextDocumentId++, &w, &server});
    doc.path = path;
    doc.realPath = std::move(realPath);
    doc.uri = pathToUri(path);
    doc.languageId = std::string(languageId);
    if (server.client && server.client->state() == Client::State::Running)
        sendDidOpen(doc);
    updateStatus(doc);
}

void LspManager::closeDocument(EditorWindow &w)
{
    if (focusedWindow == &w)
        focusedWindow = nullptr;
    duplicates.erase( std::remove_if( duplicates.begin(), duplicates.end(),
                                      [&] (auto &d) { return d.window == &w; } ),
                      duplicates.end() );
    auto it = std::find_if(documents.begin(), documents.end(), [&] (auto &doc) {
        return doc->window == &w;
    });
    if (it == documents.end())
        return;
    auto &doc = **it;
    auto *client = doc.server->client.get();
    if (doc.opened && client && client->state() == Client::State::Running)
        client->notify("textDocument/didClose", {{"textDocument", {{"uri", doc.uri}}}});
    std::string realPath = std::move(doc.realPath);
    // Nothing is redrawn here because the window may be being destroyed.
    if (tooltip && tooltipDoc == doc.id)
        closeTooltip(false);
    if (completion.doc == doc.id)
        closeCompletion(false);
    if (pendingAccept.doc == doc.id)
        pendingAccept = PendingAccept();
    documents.erase(it);
    // Another window showing the same file can now take over.
    for (auto it = duplicates.begin(); it != duplicates.end(); ++it)
        if (it->realPath == realPath)
        {
            auto *other = it->window;
            duplicates.erase(it);
            if (!shuttingDown)
                openDocument(*other);
            break;
        }
}

void LspManager::documentSaved(EditorWindow &w)
{
    auto *doc = findDocument(w);
    if (!doc || !doc->opened)
        return;
    if (doc->sync.hasChanges())
        flushChanges(*doc);
    doc->server->client->notify("textDocument/didSave", {{"textDocument", {{"uri", doc->uri}}}});
}

void LspManager::documentPathChanged(EditorWindow &w)
{
    if (auto *dup = findDuplicate(w))
    {
        if (realPathOf(w.filePath()) != dup->realPath)
        {
            closeDocument(w);
            openDocument(w);
        }
        return;
    }
    auto *doc = findDocument(w);
    auto &path = w.filePath();
    if (doc)
    {
        auto languageId = lspLanguageId(w.getEditor().language, path);
        if (doc->path == path && doc->languageId == languageId)
            return;
        clearDiagnostics(*doc);
        closeDocument(w);
        if (onStatusChanged)
            onStatusChanged();
    }
    openDocument(w);
}

void LspManager::sendDidOpen(Document &doc)
{
    auto &scintilla = doc.window->getEditor().scintilla;
    doc.sync = DocumentSync();
    doc.server->client->notify("textDocument/didOpen", {{"textDocument", {
        {"uri", doc.uri},
        {"languageId", doc.languageId},
        {"version", doc.sync.version},
        {"text", getText(scintilla)},
    }}});
    doc.opened = true;
}

void LspManager::flushChanges(Document &doc)
{
    auto &client = *doc.server->client;
    auto kind = getSyncKind(client.capabilities());
    if (kind == SyncKind::None)
    {
        doc.sync.clear();
        return;
    }
    auto changes = doc.sync.takeChanges(doc.window->getEditor().scintilla, kind);
    client.notify("textDocument/didChange", {
        {"textDocument", {{"uri", doc.uri}, {"version", doc.sync.version}}},
        {"contentChanges", std::move(changes)},
    });
}

void LspManager::handleNotification(EditorWindow &w, const SCNotification &scn)
{
    auto *doc = findDocument(w);
    if (!doc)
        return;
    switch (scn.nmhdr.code)
    {
        case SCN_MODIFIED:
            if (scn.modificationType & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT))
            {
                // Make the diagnostics follow the text, like the indicators do.
                Sci_Position p = scn.position, n = scn.length;
                bool insert = scn.modificationType & SC_MOD_INSERTTEXT;
                auto adjust = [&] (Sci_Position &pos, bool isStart) {
                    if (insert)
                    {
                        if (pos > p || (isStart && pos == p))
                            pos += n;
                    }
                    else if (pos >= p + n)
                        pos -= n;
                    else if (pos > p)
                        pos = p;
                };
                for (auto &d : doc->diagnostics)
                {
                    adjust(d.start, true);
                    adjust(d.end, false);
                }
            }
            if (doc->opened && (scn.modificationType & (SC_MOD_INSERTTEXT | SC_MOD_BEFOREDELETE)))
            {
                doc->sync.handleModification( w.getEditor().scintilla, scn,
                                              doc->server->client->positionEncoding() );
                doc->lastChange = Clock::now();
            }
            break;
        case SCN_CHARADDED:
            handleCompletionChar(*doc, scn.ch);
            if (doc->opened && scn.ch > 0 && scn.ch < 128)
            {
                auto &caps = doc->server->client->capabilities();
                auto provider = caps.find("signatureHelpProvider");
                if (provider != caps.end() && provider->is_object())
                {
                    std::string ch(1, (char) scn.ch);
                    bool open = tooltip && tooltipDoc == doc->id && tooltipKind == TooltipKind::Signature;
                    auto has = [&] (const char *key) {
                        auto list = provider->find(key);
                        return list != provider->end() && list->is_array() &&
                               std::find(list->begin(), list->end(), ch) != list->end();
                    };
                    if (has("triggerCharacters") || (open && has("retriggerCharacters")))
                        scheduleSignatureHelp(*doc, 2, ch);
                }
            }
            break;
        case SCN_UPDATEUI:
            updateStatus(*doc);
            if ( completion.doc == doc->id &&
                 (scn.updated & (SC_UPDATE_CONTENT | SC_UPDATE_SELECTION | SC_UPDATE_V_SCROLL | SC_UPDATE_H_SCROLL)) )
            {
                refilterCompletion(*doc);
                // An incomplete list must be requested again as the text changes.
                if (completion.doc == doc->id && completion.isIncomplete && (scn.updated & SC_UPDATE_CONTENT))
                    scheduleCompletion(*doc, 3, {}, 50);
            }
            if (tooltip && tooltipDoc == doc->id)
            {
                bool moved = scn.updated & (SC_UPDATE_CONTENT | SC_UPDATE_SELECTION);
                bool scrolled = scn.updated & (SC_UPDATE_V_SCROLL | SC_UPDATE_H_SCROLL);
                if (tooltipKind == TooltipKind::Hover && (moved || scrolled))
                    closeTooltip();
                else if (tooltipKind == TooltipKind::Signature && (moved || scrolled))
                    // The server tells whether the caret is still in a call,
                    // and which parameter is active.
                    scheduleSignatureHelp(*doc, 3, {});
            }
            break;
    }
}

/////////////////////////////////////////////////////////////////////////
// Diagnostics

void LspManager::handleDiagnostics(Server &s, const json &params)
{
    std::string uri = params.value("uri", "");
    std::string path = uriToPath(uri);
    std::string realPath = path.empty() ? std::string() : realPathOf(path);
    for (auto &doc : documents)
    {
        if (doc->server != &s || !doc->opened)
            continue;
        if (doc->uri != uri && (realPath.empty() || doc->realPath != realPath))
            continue;
        // Diagnostics computed for an older version of the document would be
        // misplaced. The server publishes new ones after each change anyway.
        auto version = params.find("version");
        if (version != params.end() && version->is_number_integer())
        {
            if (version->get<int>() != doc->sync.version)
                continue;
        }
        else if (doc->sync.hasChanges())
            continue;
        auto diagnostics = params.find("diagnostics");
        applyDiagnostics(*doc, diagnostics != params.end() ? *diagnostics : json::array());
    }
}

void LspManager::clearDiagnostics(Document &doc)
{
    auto &editor = doc.window->getEditor();
    auto &scintilla = editor.scintilla;
    Sci_Position length = call(scintilla, SCI_GETLENGTH, 0U, 0U);
    for (auto indicator : diagIndicators)
    {
        call(scintilla, SCI_SETINDICATORCURRENT, indicator, 0U);
        call(scintilla, SCI_INDICATORCLEARRANGE, 0, length);
    }
    doc.diagnostics.clear();
    editor.partialRedraw();
}

void LspManager::applyDiagnostics(Document &doc, const json &diagnostics)
{
    clearDiagnostics(doc);
    if (!diagnostics.is_array())
        return;
    auto &editor = doc.window->getEditor();
    auto &scintilla = editor.scintilla;
    auto enc = doc.server->client->positionEncoding();
    for (auto &d : diagnostics)
    {
        if (!d.is_object() || !d.contains("range") || !d["range"].is_object())
            continue;
        auto &range = d["range"];
        Sci_Position start = fromLsp(scintilla, positionFromJson(range.value("start", json())), enc);
        Sci_Position end = fromLsp(scintilla, positionFromJson(range.value("end", json())), enc);
        if (end <= start)
        {
            // Make empty ranges visible: mark the next character, or the
            // previous one at the end of a line.
            int line = (int) call(scintilla, SCI_LINEFROMPOSITION, start, 0U);
            Sci_Position lineStart = call(scintilla, SCI_POSITIONFROMLINE, line, 0U);
            Sci_Position lineEnd = call(scintilla, SCI_GETLINEENDPOSITION, line, 0U);
            if (start < lineEnd)
                end = call(scintilla, SCI_POSITIONAFTER, start, 0U);
            else if (start > lineStart)
            {
                end = start;
                start = call(scintilla, SCI_POSITIONBEFORE, start, 0U);
            }
            else
                continue; // Empty line: nothing to mark.
        }
        int severity = d.value("severity", 1);
        if (severity >= 4)
            continue; // Hints are mostly related information; showing them is just noise.
        std::string message = d.value("message", "");
        if (auto source = d.find("source"); source != d.end() && source->is_string())
            message += " [" + source->get<std::string>() + "]";
        doc.diagnostics.push_back({severity, std::move(message), start, end, d});
        call(scintilla, SCI_SETINDICATORCURRENT, indicatorForSeverity(severity), 0U);
        call(scintilla, SCI_INDICATORFILLRANGE, start, end - start);
    }
    editor.partialRedraw();
    updateStatus(doc);
}

std::vector<LspManager::DiagnosticRun> LspManager::diagnosticRuns(Document &doc, Sci_Position from, Sci_Position to)
{
    std::vector<DiagnosticRun> runs;
    for (size_t i = 0; i < doc.diagnostics.size(); ++i)
    {
        auto &d = doc.diagnostics[i];
        if (d.start < d.end && d.start < to && d.end > from)
            runs.push_back({d.start, d.end, i});
    }
    std::sort(runs.begin(), runs.end(), [] (auto &a, auto &b) {
        return a.start < b.start || (a.start == b.start && a.index < b.index);
    });
    return runs;
}

void LspManager::updateStatus(Server &s)
{
    for (auto &doc : documents)
        if (doc->server == &s)
            updateStatus(*doc);
}

void LspManager::updateStatus(Document &doc)
{
    auto &scintilla = doc.window->getEditor().scintilla;
    std::string status;
    if (!doc.diagnostics.empty())
    {
        // The diagnostic under the caret or, failing that, the most severe one
        // in the caret's line.
        Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
        int line = (int) call(scintilla, SCI_LINEFROMPOSITION, caret, 0U);
        Sci_Position lineStart = call(scintilla, SCI_POSITIONFROMLINE, line, 0U);
        Sci_Position lineEnd = call(scintilla, SCI_GETLINEENDPOSITION, line, 0U);
        const Diagnostic *best = nullptr;
        bool bestUnderCaret = false;
        for (auto &run : diagnosticRuns(doc, lineStart, std::max(lineEnd, lineStart + 1)))
        {
            auto &d = doc.diagnostics[run.index];
            bool underCaret = run.start <= caret && caret <= run.end;
            if ( !best || (underCaret && !bestUnderCaret) ||
                 (underCaret == bestUnderCaret && d.severity < best->severity) )
            {
                best = &d;
                bestUnderCaret = underCaret;
            }
        }
        if (best)
            status = std::string(severityName(best->severity)) + ": " + best->message;
    }
    if (status.empty())
    {
        auto *client = doc.server->client.get();
        if (!doc.server->error.empty())
            status = "LSP: " + doc.server->error;
        else if (client && client->state() == Client::State::Initializing)
            status = doc.server->name + ": starting...";
    }
    setStatus(doc, std::move(status));
}

void LspManager::setStatus(Document &doc, std::string status)
{
    if (status != doc.status)
    {
        doc.status = std::move(status);
        if (onStatusChanged)
            onStatusChanged();
    }
}

const char *LspManager::statusText(EditorWindow &w) noexcept
{
    if (findDuplicate(w))
        return "LSP: this file is already open in another window";
    auto *doc = findDocument(w);
    return doc ? doc->status.c_str() : "";
}

/////////////////////////////////////////////////////////////////////////
// Commands

void LspManager::goToDiagnostic(EditorWindow &w, bool forward)
{
    auto *doc = findDocument(w);
    auto &editor = w.getEditor();
    auto &scintilla = editor.scintilla;
    Sci_Position length = call(scintilla, SCI_GETLENGTH, 0U, 0U);
    std::vector<DiagnosticRun> runs;
    if (doc && !doc->diagnostics.empty())
        runs = diagnosticRuns(*doc, 0, length);
    if (runs.empty())
    {
        if (doc)
            setStatus(*doc, "No diagnostics");
        return;
    }
    Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
    const DiagnosticRun *target = nullptr;
    if (forward)
    {
        for (auto &run : runs)
            if (run.start > caret)
            {
                target = &run;
                break;
            }
        if (!target)
            target = &runs.front(); // Wrap around.
    }
    else
    {
        for (auto it = runs.rbegin(); it != runs.rend(); ++it)
            if (it->start < caret)
            {
                target = &*it;
                break;
            }
        if (!target)
            target = &runs.back();
    }
    call(scintilla, SCI_GOTOPOS, target->start, 0U);
    editor.partialRedraw();
    updateStatus(*doc);
}

namespace {

struct StringListEntry
{
    std::string text;
    size_t index; // Meaning depends on the list.
};

class StringListModel : public ListModel
{
public:

    std::vector<StringListEntry> entries;

    size_t size() const noexcept override
    {
        return entries.size();
    }

    void *at(size_t i) const noexcept override
    {
        return i < entries.size() ? (void *) &entries[i] : nullptr;
    }

    std::string getText(void *item) const noexcept override
    {
        return item ? ((StringListEntry *) item)->text : std::string();
    }
};

// Shows a modal list window and returns the chosen entry, or null.
const StringListEntry *execList( TGroup &owner, const char *title,
                                 const StringListModel &model, size_t initial )
{
    TRect r {0, 0, 0, 0};
    r.b.x = min(max((int) ListModel::maxItemCStrLen(model) + 4, 40), owner.size.x - 4);
    r.b.y = min(max((int) model.size() + 2, 6), owner.size.y - 2);
    r.move((owner.size.x - r.b.x) / 2, (owner.size.y - r.b.y) / 4);
    auto &lw = ListWindow::create(r, title, model, lvScrollBars);
    lw.setCurrentIndex(short(initial));
    const StringListEntry *result = nullptr;
    if (owner.execView(&lw) == cmOK)
        result = (const StringListEntry *) lw.getCurrent();
    TObject::destroy(&lw);
    return result;
}

} // namespace

void LspManager::showDiagnostics(EditorWindow &w, TGroup &owner)
{
    auto *doc = findDocument(w);
    auto &editor = w.getEditor();
    auto &scintilla = editor.scintilla;
    StringListModel model;
    if (doc && !doc->diagnostics.empty())
    {
        Sci_Position length = call(scintilla, SCI_GETLENGTH, 0U, 0U);
        std::vector<std::pair<std::string, const DiagnosticRun *>> locations;
        auto runs = diagnosticRuns(*doc, 0, length);
        size_t width = 0;
        for (auto &run : runs)
        {
            int line = (int) call(scintilla, SCI_LINEFROMPOSITION, run.start, 0U);
            int col = (int) call(scintilla, SCI_GETCOLUMN, run.start, 0U);
            auto &loc = locations.emplace_back(std::to_string(line + 1) + ":" + std::to_string(col + 1), &run).first;
            width = std::max(width, loc.size());
        }
        for (auto &[loc, run] : locations)
        {
            auto &d = doc->diagnostics[run->index];
            std::string message = d.message.substr(0, d.message.find('\n'));
            model.entries.push_back({
                loc + std::string(width - loc.size() + 2, ' ') + severityName(d.severity) + ": " + message,
                (size_t) run->start,
            });
        }
    }
    if (model.entries.empty())
    {
        messageBox("There are no diagnostics for this file.", mfInformation | mfOKButton);
        return;
    }
    if (auto *entry = execList(owner, "Diagnostics", model, 0))
    {
        w.focus();
        call(scintilla, SCI_GOTOPOS, (Sci_Position) entry->index, 0U);
        editor.partialRedraw();
        updateStatus(*doc);
    }
}

void LspManager::restartServer(EditorWindow &w)
{
    auto *doc = findDocument(w);
    if (!doc)
    {
        messageBox("No language server is configured for this file.", mfInformation | mfOKButton);
        return;
    }
    auto &s = *doc->server;
    if (s.client)
    {
        addLog("[" + s.name + "] restarting");
        s.client->stop(1000);
        s.client.reset();
    }
    for (auto &d : documents)
        if (d->server == &s)
        {
            d->opened = false;
            clearDiagnostics(*d);
        }
    startServer(s);
    updateStatus(s);
}

void LspManager::showLog(TGroup &owner)
{
    StringListModel model;
    for (auto &line : logLines)
        model.entries.push_back({line, 0});
    if (model.entries.empty())
        model.entries.push_back({"(empty)", 0});
    execList(owner, "Language Server Log", model, model.entries.size() - 1);
}

/////////////////////////////////////////////////////////////////////////
// Navigation

static constexpr size_t maxBackStack = 100;
static constexpr size_t maxListEntries = 2000;

static bool hasCapability(const json &capabilities, const char *name)
{
    auto it = capabilities.find(name);
    return it != capabilities.end() && !it->is_null() && *it != false;
}

static std::string errorMessage(const json &error)
{
    if (error.is_object())
        if (auto msg = error.find("message"); msg != error.end() && msg->is_string())
            return msg->get<std::string>();
    return error.dump();
}

LspManager::Document *LspManager::prepareRequest(EditorWindow &w, const char *capability, const char *what)
{
    auto *doc = findDocument(w);
    if (!doc)
    {
        messageBox( findDuplicate(w)
                        ? "This file is already open in another window. Use that window instead."
                        : "No language server is available for this file.",
                    mfInformation | mfOKButton );
        return nullptr;
    }
    auto *client = doc->server->client.get();
    if (!doc->opened || !client || client->state() != Client::State::Running)
    {
        setStatus(*doc, doc->server->error.empty()
                            ? doc->server->name + " is not ready yet"
                            : "LSP: " + doc->server->error);
        return nullptr;
    }
    if (!hasCapability(client->capabilities(), capability))
    {
        setStatus(*doc, doc->server->name + " does not support " + what);
        return nullptr;
    }
    // The server must see the text the user sees.
    if (doc->sync.hasChanges())
        flushChanges(*doc);
    return doc;
}

json LspManager::positionParams(Document &doc)
{
    auto &scintilla = doc.window->getEditor().scintilla;
    Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
    auto enc = doc.server->client->positionEncoding();
    return {
        {"textDocument", {{"uri", doc.uri}}},
        {"position", toJson(toLsp(scintilla, caret, enc))},
    };
}

void LspManager::goToLocation(EditorWindow &w, LocationKind kind)
{
    struct Info { const char *method, *capability, *what, *title, *notFound; };
    static constexpr Info infos[] =
    {
        {"textDocument/definition", "definitionProvider", "Go to Definition", "Definitions", "No definition found"},
        {"textDocument/declaration", "declarationProvider", "Go to Declaration", "Declarations", "No declaration found"},
        {"textDocument/typeDefinition", "typeDefinitionProvider", "Go to Type Definition", "Type Definitions", "No type definition found"},
    };
    auto &info = infos[(int) kind];
    if (auto *doc = prepareRequest(w, info.capability, info.what))
        requestLocations(*doc, info.method, positionParams(*doc), info.title, info.notFound, false);
}

void LspManager::findReferences(EditorWindow &w)
{
    if (auto *doc = prepareRequest(w, "referencesProvider", "Find References"))
    {
        auto params = positionParams(*doc);
        params["context"] = {{"includeDeclaration", true}};
        requestLocations(*doc, "textDocument/references", std::move(params), "References", "No references found", true);
    }
}

void LspManager::requestLocations( Document &doc, const char *method, json params,
                                   std::string title, std::string notFound, bool alwaysList )
{
    setStatus(doc, doc.server->name + ": searching...");
    doc.server->client->request(method, std::move(params),
        [this, id = doc.id, title, notFound, alwaysList] (const json &result, const json &error) {
            auto *doc = findDocument(id);
            if (!doc)
                return;
            updateStatus(*doc);
            if (!error.is_null())
            {
                setStatus(*doc, "LSP: " + errorMessage(error));
                return;
            }
            auto locations = parseLocations(result);
            if (locations.empty())
            {
                setStatus(*doc, notFound);
                return;
            }
            deferred.push_back([this, id, locations = std::move(locations), title, alwaysList] {
                if (auto *doc = findDocument(id))
                    showLocations(*doc, locations, title, alwaysList);
            });
        });
}

namespace {

// Lines of files, read from the open documents or from disk, for showing
// the code at each location in a list.
class LineCache
{
    std::unordered_map<std::string, std::vector<std::string>> files;

public:

    std::function<turbo::TScintilla *(const std::string &path)> findOpen;

    std::string get(const std::string &path, int line)
    {
        std::string text;
        if (auto *scintilla = findOpen ? findOpen(path) : nullptr)
        {
            Sci_Position start = call(*scintilla, SCI_POSITIONFROMLINE, line, 0U);
            Sci_Position end = call(*scintilla, SCI_GETLINEENDPOSITION, line, 0U);
            if (start >= 0 && end >= start)
            {
                TStringView s = turbo::getRangePointer(*scintilla, start, end);
                text.assign(s.data(), s.size());
            }
        }
        else
        {
            auto it = files.find(path);
            if (it == files.end())
            {
                std::vector<std::string> lines;
                std::ifstream f(path);
                for (std::string l; std::getline(f, l);)
                    lines.push_back(std::move(l));
                it = files.emplace(path, std::move(lines)).first;
            }
            if (0 <= line && (size_t) line < it->second.size())
                text = it->second[line];
        }
        // Trim, and make tabs and control characters harmless.
        size_t b = text.find_first_not_of(" \t\r");
        size_t e = text.find_last_not_of(" \t\r");
        text = b == std::string::npos ? std::string() : text.substr(b, e - b + 1);
        for (auto &c : text)
            if ((unsigned char) c < ' ')
                c = ' ';
        return text;
    }
};

} // namespace

std::string LspManager::displayPath(const Server &s, const std::string &path) const
{
    if (!s.root.empty() && path.size() > s.root.size() && path.compare(0, s.root.size(), s.root) == 0
        && path[s.root.size()] == '/')
        return path.substr(s.root.size() + 1);
    return path;
}

void LspManager::showLocations( Document &doc, const std::vector<Location> &locations,
                                const std::string &title, bool alwaysList )
{
    auto enc = doc.server->client ? doc.server->client->positionEncoding() : PositionEncoding::UTF16;
    auto &w = *doc.window;
    if (locations.size() == 1 && !alwaysList)
    {
        pushBack(w);
        jumpTo(uriToPath(locations[0].uri), locations[0].start, enc);
        return;
    }
    LineCache lines;
    lines.findOpen = [this] (const std::string &path) -> turbo::TScintilla * {
        for (auto &d : documents)
            if (d->path == path)
                return &d->window->getEditor().scintilla;
        return nullptr;
    };
    StringListModel model;
    std::vector<std::string> locs;
    size_t width = 0;
    size_t count = std::min(locations.size(), maxListEntries);
    for (size_t i = 0; i < count; ++i)
    {
        auto &l = locations[i];
        std::string path = uriToPath(l.uri);
        locs.push_back( displayPath(*doc.server, path.empty() ? l.uri : path) + ":"
                        + std::to_string(l.start.line + 1) + ":" + std::to_string(l.start.character + 1) );
        width = std::max(width, locs.back().size());
    }
    for (size_t i = 0; i < count; ++i)
    {
        auto &l = locations[i];
        std::string path = uriToPath(l.uri);
        std::string text = path.empty() ? std::string() : lines.get(path, l.start.line);
        model.entries.push_back({locs[i] + std::string(width - locs[i].size() + 2, ' ') + text, i});
    }
    std::string fullTitle = title + " (" + std::to_string(locations.size()) + ")";
    if (auto *entry = execList(*TProgram::deskTop, fullTitle.c_str(), model, 0))
    {
        if (!findDocument(doc.id)) // The window was closed meanwhile.
            return;
        pushBack(w);
        auto &l = locations[entry->index];
        jumpTo(uriToPath(l.uri), l.start, enc);
    }
}

void LspManager::showDocumentSymbols(EditorWindow &w)
{
    auto *doc = prepareRequest(w, "documentSymbolProvider", "Document Symbols");
    if (!doc)
        return;
    setStatus(*doc, doc->server->name + ": searching...");
    doc->server->client->request("textDocument/documentSymbol", {{"textDocument", {{"uri", doc->uri}}}},
        [this, id = doc->id] (const json &result, const json &error) {
            auto *doc = findDocument(id);
            if (!doc)
                return;
            updateStatus(*doc);
            if (!error.is_null())
            {
                setStatus(*doc, "LSP: " + errorMessage(error));
                return;
            }
            auto symbols = parseSymbols(result, doc->uri);
            if (symbols.empty())
            {
                setStatus(*doc, "No symbols found");
                return;
            }
            deferred.push_back([this, id, symbols = std::move(symbols)] {
                if (auto *doc = findDocument(id))
                    showSymbols(*doc, symbols, "Document Symbols", false);
            });
        });
}

void LspManager::showWorkspaceSymbols(EditorWindow &w)
{
    auto *doc = prepareRequest(w, "workspaceSymbolProvider", "Workspace Symbols");
    if (!doc)
        return;
    // Suggest the word under the caret.
    auto &scintilla = w.getEditor().scintilla;
    char query[256] = {};
    {
        Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
        Sci_Position start = call(scintilla, SCI_WORDSTARTPOSITION, caret, true);
        Sci_Position end = call(scintilla, SCI_WORDENDPOSITION, caret, true);
        TStringView word = turbo::getRangePointer(scintilla, start, end);
        strnzcpy(query, word.substr(0, std::min<size_t>(word.size(), sizeof(query) - 1)), sizeof(query));
    }
    if (inputBox("Workspace Symbols", "~S~ymbol name", query, sizeof(query) - 1) != cmOK)
        return;
    if (!(doc = findDocument(w)) || !doc->server->client)
        return;
    setStatus(*doc, doc->server->name + ": searching...");
    doc->server->client->request("workspace/symbol", {{"query", query}},
        [this, id = doc->id] (const json &result, const json &error) {
            auto *doc = findDocument(id);
            if (!doc)
                return;
            updateStatus(*doc);
            if (!error.is_null())
            {
                setStatus(*doc, "LSP: " + errorMessage(error));
                return;
            }
            auto symbols = parseSymbols(result);
            if (symbols.empty())
            {
                setStatus(*doc, "No symbols found");
                return;
            }
            deferred.push_back([this, id, symbols = std::move(symbols)] {
                if (auto *doc = findDocument(id))
                    showSymbols(*doc, symbols, "Workspace Symbols", true);
            });
        });
}

void LspManager::showSymbols( Document &doc, const std::vector<Symbol> &symbols,
                              const std::string &title, bool workspace )
{
    auto enc = doc.server->client ? doc.server->client->positionEncoding() : PositionEncoding::UTF16;
    auto &scintilla = doc.window->getEditor().scintilla;
    int caretLine = (int) call(scintilla, SCI_LINEFROMPOSITION, call(scintilla, SCI_GETCURRENTPOS, 0U, 0U), 0U);
    StringListModel model;
    size_t initial = 0;
    size_t count = std::min(symbols.size(), maxListEntries);
    size_t lineWidth = 0;
    for (size_t i = 0; i < count; ++i)
        lineWidth = std::max(lineWidth, std::to_string(symbols[i].location.start.line + 1).size());
    for (size_t i = 0; i < count; ++i)
    {
        auto &s = symbols[i];
        std::string text;
        if (workspace)
        {
            std::string path = uriToPath(s.location.uri);
            text = s.name + " (" + symbolKindName(s.kind) + ")";
            if (!s.container.empty())
                text += "  in " + s.container;
            text += "  " + displayPath(*doc.server, path.empty() ? s.location.uri : path)
                  + ":" + std::to_string(s.location.start.line + 1);
        }
        else
        {
            std::string line = std::to_string(s.location.start.line + 1);
            text = std::string(lineWidth - line.size(), ' ') + line + "  "
                 + std::string(2*s.depth, ' ') + s.name + " (" + symbolKindName(s.kind) + ")";
            if (!s.detail.empty())
                text += "  " + s.detail.substr(0, s.detail.find('\n'));
            // Focus the last symbol that starts before the caret.
            if (s.location.start.line <= caretLine)
                initial = i;
        }
        model.entries.push_back({std::move(text), i});
    }
    std::string fullTitle = title + " (" + std::to_string(symbols.size()) + ")";
    if (auto *entry = execList(*TProgram::deskTop, fullTitle.c_str(), model, initial))
    {
        if (!findDocument(doc.id))
            return;
        pushBack(*doc.window);
        auto &loc = symbols[entry->index].location;
        jumpTo(uriToPath(loc.uri), loc.start, enc);
    }
}

void LspManager::pushBack(EditorWindow &w)
{
    auto &path = w.filePath();
    if (path.empty())
        return;
    Sci_Position caret = call(w.getEditor().scintilla, SCI_GETCURRENTPOS, 0U, 0U);
    backStack.push_back({path, caret});
    if (backStack.size() > maxBackStack)
        backStack.erase(backStack.begin());
}

static void moveCaret(EditorWindow &w, Sci_Position pos)
{
    auto &editor = w.getEditor();
    call(editor.scintilla, SCI_GOTOPOS, pos, 0U);
    call(editor.scintilla, SCI_VERTICALCENTRECARET, 0U, 0U);
    editor.redraw();
}

bool LspManager::jumpTo(const std::string &path, Position pos, PositionEncoding enc)
{
    EditorWindow *w = !path.empty() && openFile ? openFile(path) : nullptr;
    if (!w)
    {
        messageBox(("Cannot open '" + path + "'.").c_str(), mfError | mfOKButton);
        return false;
    }
    moveCaret(*w, fromLsp(w->getEditor().scintilla, pos, enc));
    return true;
}

bool LspManager::jumpTo(const std::string &path, Sci_Position pos)
{
    EditorWindow *w = openFile ? openFile(path) : nullptr;
    if (!w)
        return false;
    moveCaret(*w, pos);
    return true;
}

void LspManager::goBack(EditorWindow *current)
{
    while (!backStack.empty())
    {
        auto entry = std::move(backStack.back());
        backStack.pop_back();
        if (jumpTo(entry.path, entry.pos)) // The file may have been deleted.
            return;
    }
    if (auto *doc = current ? findDocument(*current) : nullptr)
        setStatus(*doc, "Nothing to go back to");
}

/////////////////////////////////////////////////////////////////////////
// Tooltips

// Maximum width of a tooltip's text.
static constexpr int maxTooltipWidth = 80;

void LspManager::closeTooltip(bool redraw)
{
    if (tooltip)
    {
        if (redraw)
            tooltip->hide();
        viewsToDestroy.push_back(tooltip);
        tooltip = nullptr;
    }
    tooltipDoc = 0;
    signatureDoc = 0;
    ++signatureGeneration;
}

void LspManager::editorFocused(EditorWindow &w)
{
    focusedWindow = &w;
    auto *doc = findDocument(w);
    if (tooltip && (!doc || doc->id != tooltipDoc))
        closeTooltip();
    if (completion.doc && (!doc || doc->id != completion.doc))
        closeCompletion();
}

void LspManager::openTooltip( Document &doc, Sci_Position anchor, std::vector<TooltipLine> lines,
                              TooltipKind kind )
{
    auto *desk = TProgram::deskTop;
    auto &editor = doc.window->getEditor();
    auto *view = (TView *) editor.view;
    if (!desk || !view || lines.empty())
        return;
    auto &scintilla = editor.scintilla;
    TPoint p {
        (int) call(scintilla, SCI_POINTXFROMPOSITION, 0U, anchor),
        (int) call(scintilla, SCI_POINTYFROMPOSITION, 0U, anchor),
    };
    if (p.x < 0 || p.y < 0 || p.x >= view->size.x || p.y >= view->size.y)
    {
        closeTooltip(); // The anchor is not visible.
        return;
    }
    p = desk->makeLocal(view->makeGlobal(p));
    bool reuse = tooltip && tooltipDoc == doc.id && tooltipKind == kind;
    if (!reuse)
    {
        closeTooltip();
        tooltip = new TooltipView(std::move(lines));
        tooltip->onClose = [this] { closeTooltip(); };
        tooltip->place(p, desk->getExtent(), kind == TooltipKind::Signature);
        desk->insert(tooltip);
    }
    else
    {
        tooltip->setLines(std::move(lines));
        tooltip->place(p, desk->getExtent(), kind == TooltipKind::Signature);
    }
    tooltipKind = kind;
    tooltipDoc = doc.id;
    tooltipAnchor = anchor;
}

void LspManager::showHover(EditorWindow &w)
{
    auto *doc = prepareRequest(w, "hoverProvider", "Hover");
    if (!doc)
        return;
    auto &scintilla = w.getEditor().scintilla;
    Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
    doc->server->client->request("textDocument/hover", positionParams(*doc),
        [this, id = doc->id, caret] (const json &result, const json &error) {
            auto *doc = findDocument(id);
            if (!doc)
                return;
            auto &scintilla = doc->window->getEditor().scintilla;
            // Not wanted anymore if the caret moved meanwhile.
            if (call(scintilla, SCI_GETCURRENTPOS, 0U, 0U) != caret)
                return;
            if (!error.is_null())
            {
                setStatus(*doc, "LSP: " + errorMessage(error));
                return;
            }
            std::string text = parseHover(result);
            if (text.empty())
            {
                setStatus(*doc, "No information available");
                return;
            }
            int width = std::min(maxTooltipWidth, TProgram::deskTop->size.x - 4);
            Sci_Position anchor = call(scintilla, SCI_WORDSTARTPOSITION, caret, true);
            openTooltip(*doc, anchor, TooltipView::wrap(text, width, 20), TooltipKind::Hover);
        });
}

void LspManager::setAutoCompletion(bool enable)
{
    loadConfig();
    config.autoCompletion = enable;
}

void LspManager::requestHoverText(EditorWindow &w, std::function<void (std::string text)> done)
{
    auto *doc = findDocument(w);
    auto *client = doc ? doc->server->client.get() : nullptr;
    if ( !client || !doc->opened || client->state() != Client::State::Running ||
         !hasCapability(client->capabilities(), "hoverProvider") )
    {
        done({});
        return;
    }
    if (doc->sync.hasChanges())
        flushChanges(*doc);
    client->request("textDocument/hover", positionParams(*doc),
        [this, done = std::move(done)] (const json &result, const json &error) {
            std::string text = error.is_null() ? parseHover(result) : std::string();
            deferred.push_back([done, text = std::move(text)] { done(text); });
        });
}

void LspManager::showSignatureHelp(EditorWindow &w)
{
    if (auto *doc = prepareRequest(w, "signatureHelpProvider", "Signature Help"))
        requestSignatureHelp(*doc, true);
}

void LspManager::scheduleSignatureHelp(Document &doc, int triggerKind, std::string triggerChar)
{
    // A trigger character takes precedence over a later content change.
    if (signatureDoc == doc.id && signatureTriggerKind == 2 && triggerKind != 2)
        return;
    signatureDoc = doc.id;
    signatureTriggerKind = triggerKind;
    signatureTriggerChar = std::move(triggerChar);
    signatureAfter = Clock::now() + std::chrono::milliseconds(50);
}

void LspManager::requestSignatureHelp(Document &doc, bool manual)
{
    auto *client = doc.server->client.get();
    if (!doc.opened || !client || client->state() != Client::State::Running)
        return;
    if (doc.sync.hasChanges())
        flushChanges(doc);
    bool open = tooltip && tooltipDoc == doc.id && tooltipKind == TooltipKind::Signature;
    json context = {
        {"triggerKind", manual ? 1 : signatureTriggerKind},
        {"isRetrigger", open},
    };
    if (!manual && signatureTriggerKind == 2)
        context["triggerCharacter"] = signatureTriggerChar;
    auto params = positionParams(doc);
    params["context"] = std::move(context);
    uint64_t generation = ++signatureGeneration;
    signatureInFlight = true;
    client->request("textDocument/signatureHelp", std::move(params),
        [this, id = doc.id, generation, manual] (const json &result, const json &error) {
            signatureInFlight = false;
            auto *doc = findDocument(id);
            if (!doc || generation != signatureGeneration)
                return;
            auto help = error.is_null() ? parseSignatureHelp(result, doc->server->client->positionEncoding())
                                        : std::nullopt;
            bool open = tooltip && tooltipDoc == id && tooltipKind == TooltipKind::Signature;
            if (!help || help->label.empty())
            {
                if (open)
                    closeTooltip();
                if (manual)
                    setStatus(*doc, error.is_null() ? "No signature help available"
                                                    : "LSP: " + errorMessage(error));
                return;
            }
            int width = std::min(maxTooltipWidth, TProgram::deskTop->size.x - 4);
            std::vector<TooltipLine> lines;
            TooltipLine first {help->label, help->paramStart, help->paramEnd};
            if (help->count > 1)
                first.text += "  (" + std::to_string(help->index + 1) + "/" + std::to_string(help->count) + ")";
            lines.push_back(TooltipView::crop(std::move(first), width));
            if (!help->documentation.empty())
                for (auto &line : TooltipView::wrap(help->documentation, width, 6))
                    lines.push_back(std::move(line));
            auto &scintilla = doc->window->getEditor().scintilla;
            Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
            // Keep the tooltip in place while typing in the same line.
            Sci_Position anchor = caret;
            if ( open && call(scintilla, SCI_LINEFROMPOSITION, tooltipAnchor, 0U) ==
                         call(scintilla, SCI_LINEFROMPOSITION, caret, 0U) )
                anchor = tooltipAnchor;
            openTooltip(*doc, anchor, std::move(lines), TooltipKind::Signature);
            // A change made while this request was in flight was not answered.
            if (signatureDoc == id)
                signatureAfter = Clock::now();
        });
}

/////////////////////////////////////////////////////////////////////////
// Completion

static bool isIdentifierChar(int ch) noexcept
{
    return ch >= 0x80 || ch == '_' || (ch > 0 && isalnum(ch));
}

// The text being completed starts after the identifier characters that
// precede 'pos'.
static Sci_Position identifierStart(turbo::TScintilla &scintilla, Sci_Position pos)
{
    return call(scintilla, SCI_WORDSTARTPOSITION, pos, true);
}

void LspManager::showCompletion(EditorWindow &w)
{
    if (auto *doc = prepareRequest(w, "completionProvider", "Completion"))
        requestCompletion(*doc, true);
}

void LspManager::handleCompletionChar(Document &doc, int ch)
{
    auto *client = doc.server->client.get();
    if (!doc.opened || !client || client->state() != Client::State::Running)
        return;
    auto &caps = client->capabilities();
    auto provider = caps.find("completionProvider");
    if (provider == caps.end() || !provider->is_object())
        return;
    if (completion.doc == doc.id)
    {
        if (isIdentifierChar(ch))
            return; // 'SCN_UPDATEUI' refilters the list.
        closeCompletion();
    }
    if (0 < ch && ch < 128)
    {
        std::string s(1, (char) ch);
        auto triggers = provider->find("triggerCharacters");
        if ( triggers != provider->end() && triggers->is_array() &&
             std::find(triggers->begin(), triggers->end(), s) != triggers->end() )
        {
            scheduleCompletion(doc, 2, s, 0);
            return;
        }
    }
    if (config.autoCompletion && isIdentifierChar(ch))
    {
        auto &scintilla = doc.window->getEditor().scintilla;
        Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
        if (caret - identifierStart(scintilla, caret) >= 2)
            scheduleCompletion(doc, 1, {}, 100);
    }
}

void LspManager::scheduleCompletion(Document &doc, int triggerKind, std::string triggerChar, int delayMs)
{
    // A trigger character takes precedence over a later keystroke.
    if (completionPendingDoc == doc.id && completionTriggerKind == 2 && triggerKind != 2)
        return;
    completionPendingDoc = doc.id;
    completionTriggerKind = triggerKind;
    completionTriggerChar = std::move(triggerChar);
    completionAfter = Clock::now() + std::chrono::milliseconds(delayMs);
}

void LspManager::requestCompletion(Document &doc, bool manual)
{
    auto *client = doc.server->client.get();
    if (!doc.opened || !client || client->state() != Client::State::Running)
        return;
    if (!hasCapability(client->capabilities(), "completionProvider"))
        return;
    if (doc.sync.hasChanges())
        flushChanges(doc);
    auto &scintilla = doc.window->getEditor().scintilla;
    Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
    Sci_Position wordStart = identifierStart(scintilla, caret);
    int line = (int) call(scintilla, SCI_LINEFROMPOSITION, caret, 0U);
    json context = {{"triggerKind", manual ? 1 : completionTriggerKind}};
    if (!manual && completionTriggerKind == 2)
        context["triggerCharacter"] = completionTriggerChar;
    auto params = positionParams(doc);
    params["context"] = std::move(context);
    uint64_t generation = ++completionGeneration;
    completionInFlight = true;
    client->request("textDocument/completion", std::move(params),
        [this, id = doc.id, generation, manual, wordStart, line] (const json &result, const json &error) {
            completionInFlight = false;
            auto *doc = findDocument(id);
            if (!doc || generation != completionGeneration)
                return;
            auto list = error.is_null() ? parseCompletion(result) : CompletionList();
            if (list.items.empty())
            {
                if (completion.doc == id)
                    closeCompletion();
                if (manual)
                    setStatus(*doc, error.is_null() ? "No completions" : "LSP: " + errorMessage(error));
                return;
            }
            if (completion.doc == id && completionPopup && completionPopup->selected() < completion.visible.size())
                completion.selectedLabel = completion.items[completion.visible[completionPopup->selected()]].label;
            else if (completion.doc != id)
                completion.selectedLabel.clear();
            completion.visible.clear();
            completion.doc = id;
            completion.wordStart = wordStart;
            completion.line = line;
            completion.items = std::move(list.items);
            completion.isIncomplete = list.isIncomplete;
            refilterCompletion(*doc);
            // A keystroke that came while this request was in flight.
            if (completionPendingDoc == id)
                completionAfter = Clock::now();
        });
}

void LspManager::refilterCompletion(Document &doc)
{
    if (completion.doc != doc.id)
        return;
    auto &editor = doc.window->getEditor();
    auto &scintilla = editor.scintilla;
    Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
    if ( call(scintilla, SCI_LINEFROMPOSITION, caret, 0U) != completion.line ||
         caret < completion.wordStart )
    {
        closeCompletion();
        return;
    }
    TStringView typed = turbo::getRangePointer(scintilla, completion.wordStart, caret);
    std::string prefix(typed.data(), typed.size());
    for (char c : prefix)
        if (!isIdentifierChar((unsigned char) c))
        {
            closeCompletion();
            return;
        }

    // Keep the selected item selected, if it is still there.
    if (completionPopup && completionPopup->selected() < completion.visible.size())
        completion.selectedLabel = completion.items[completion.visible[completionPopup->selected()]].label;
    const std::string &previous = completion.selectedLabel;

    std::vector<std::pair<int, size_t>> scored;
    for (size_t i = 0; i < completion.items.size(); ++i)
    {
        int score = fuzzyScore(prefix, completion.items[i].filterText);
        if (score >= 0)
            scored.push_back({score, i});
    }
    std::stable_sort(scored.begin(), scored.end(), [&] (auto &a, auto &b) {
        if (a.first != b.first)
            return a.first > b.first;
        return completion.items[a.second].sortText < completion.items[b.second].sortText;
    });
    if (scored.empty())
    {
        closeCompletion();
        return;
    }
    // Nothing left to complete: don't make Enter accept what is already there.
    if (scored.size() == 1 && completion.items[scored[0].second].newText == prefix)
    {
        closeCompletion();
        return;
    }
    completion.visible.clear();
    std::vector<CompletionEntry> entries;
    size_t selected = 0;
    bool haveSelected = false;
    for (auto &[score, i] : scored)
    {
        auto &item = completion.items[i];
        if (!haveSelected && !previous.empty() && item.label == previous)
        {
            selected = completion.visible.size();
            haveSelected = true;
        }
        else if (!haveSelected && previous.empty() && item.preselect)
        {
            selected = completion.visible.size();
            haveSelected = true;
        }
        completion.visible.push_back(i);
        std::string label = item.label;
        label.erase(0, label.find_first_not_of(' '));
        entries.push_back({completionKindName(item.kind), std::move(label), item.detail.substr(0, item.detail.find('\n'))});
    }

    auto *desk = TProgram::deskTop;
    auto *view = (TView *) editor.view;
    TPoint p {
        (int) call(scintilla, SCI_POINTXFROMPOSITION, 0U, completion.wordStart),
        (int) call(scintilla, SCI_POINTYFROMPOSITION, 0U, completion.wordStart),
    };
    if (!desk || !view || p.x < 0 || p.y < 0 || p.x >= view->size.x || p.y >= view->size.y)
    {
        closeCompletion();
        return;
    }
    p = desk->makeLocal(view->makeGlobal(p));
    if (!completionPopup)
    {
        completionPopup = new CompletionPopup(std::move(entries), selected);
        completionPopup->onAccept = [this] (size_t i) { acceptCompletion(i); };
        completionPopup->onClose = [this] { closeCompletion(); };
        completionPopup->place(p, desk->getExtent());
        desk->insert(completionPopup);
    }
    else
    {
        completionPopup->setEntries(std::move(entries), selected);
        completionPopup->place(p, desk->getExtent());
    }
}

void LspManager::acceptCompletion(size_t visibleIndex)
{
    if (!completion.doc || visibleIndex >= completion.visible.size())
        return;
    auto *doc = findDocument(completion.doc);
    if (!doc || !doc->server->client)
    {
        closeCompletion();
        return;
    }
    auto item = completion.items[completion.visible[visibleIndex]];
    Sci_Position wordStart = completion.wordStart;
    int line = completion.line;
    closeCompletion();

    // Some properties (e.g. automatic imports) may be computed only when the
    // item is resolved. The item is applied when the response arrives (or
    // after a timeout), so that everything is a single undo action.
    auto &caps = doc->server->client->capabilities();
    auto provider = caps.find("completionProvider");
    bool canResolve = provider != caps.end() && provider->is_object() && provider->value("resolveProvider", false);
    if (canResolve && item.additionalEdits.empty() && item.raw.is_object())
    {
        uint64_t generation = ++acceptGeneration;
        pendingAccept = {doc->id, item, wordStart, line, Clock::now() + std::chrono::seconds(1), generation};
        doc->server->client->request("completionItem/resolve", item.raw,
            [this, generation] (const json &result, const json &error) {
                if (pendingAccept.doc == 0 || pendingAccept.generation != generation)
                    return;
                if (error.is_null())
                    applyResolvedItem(pendingAccept.item, result);
                finishPendingAccept();
            });
        return;
    }
    applyCompletion(*doc, item, wordStart, line);
}

void LspManager::finishPendingAccept()
{
    auto pending = std::move(pendingAccept);
    pendingAccept = PendingAccept();
    if (auto *doc = findDocument(pending.doc))
        if (doc->server->client)
            applyCompletion(*doc, pending.item, pending.wordStart, pending.line);
}

void LspManager::applyCompletion(Document &doc, const CompletionItem &item, Sci_Position wordStart, int line)
{
    auto &editor = doc.window->getEditor();
    auto &scintilla = editor.scintilla;
    auto enc = doc.server->client->positionEncoding();
    Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
    // The server's range starts where the completed text does. Its end refers
    // to the text when the request was made, before what was typed since, so
    // the text is replaced up to the caret instead.
    Sci_Position start = wordStart;
    if (item.hasRange)
    {
        Sci_Position s = fromLsp(scintilla, item.rangeStart, enc);
        if (s <= caret && call(scintilla, SCI_LINEFROMPOSITION, s, 0U) == line)
            start = s;
    }
    // The item may be applied a moment after it was accepted (see
    // 'acceptCompletion'): give up if the caret left the word meanwhile.
    if (caret < start || call(scintilla, SCI_LINEFROMPOSITION, caret, 0U) != line)
        return;
    size_t selStart, selEnd;
    std::string text = item.isSnippet ? snippetToText(item.newText, &selStart, &selEnd) : item.newText;
    if (!item.isSnippet)
        selStart = selEnd = text.size();

    call(scintilla, SCI_BEGINUNDOACTION, 0U, 0U);
    call(scintilla, SCI_SETTARGETRANGE, start, caret);
    call(scintilla, SCI_REPLACETARGET, text.size(), (sptr_t) text.c_str());
    Sci_Position newStart = start;
    if (!item.additionalEdits.empty())
    {
        // E.g. an import at the top of the file, which moves the inserted text.
        bool allBefore = true;
        for (auto &e : item.additionalEdits)
            if (fromLsp(scintilla, e.start, enc) >= start)
                allBefore = false;
        Sci_Position before = call(scintilla, SCI_GETLENGTH, 0U, 0U);
        applyTextEdits(scintilla, item.additionalEdits, enc);
        if (allBefore)
            newStart += call(scintilla, SCI_GETLENGTH, 0U, 0U) - before;
    }
    call(scintilla, SCI_ENDUNDOACTION, 0U, 0U);
    call(scintilla, SCI_SETSEL, newStart + selStart, newStart + selEnd);
    call(scintilla, SCI_SCROLLCARET, 0U, 0U);
    editor.partialRedraw();
    if (item.command == "editor.action.triggerParameterHints")
        scheduleSignatureHelp(doc, 1, {});
}

void LspManager::closeCompletion(bool redraw)
{
    if (completionPopup)
    {
        if (redraw)
            completionPopup->hide();
        viewsToDestroy.push_back(completionPopup);
        completionPopup = nullptr;
    }
    completion = CompletionSession();
    completionPendingDoc = 0;
    ++completionGeneration;
}

/////////////////////////////////////////////////////////////////////////
// Edits: formatting, rename, code actions

bool LspManager::applyWorkspaceEdit( const WorkspaceEdit &edit, PositionEncoding enc,
                                     EditorWindow *returnTo, std::string &error, size_t &filesChanged )
{
    filesChanged = 0;
    if (edit.hasResourceOperations)
    {
        error = "creating, renaming or deleting files is not supported";
        return false;
    }
    // Check everything and open all the files before changing anything.
    struct Target { const DocumentEdits *edits; std::string path; EditorWindow *window; };
    std::vector<Target> targets;
    for (auto &d : edit.documents)
    {
        if (d.edits.empty())
            continue;
        std::string path = uriToPath(d.uri);
        if (path.empty())
        {
            error = "unsupported URI: " + d.uri;
            return false;
        }
        if (d.version)
        {
            std::string realPath = realPathOf(path);
            for (auto &doc : documents)
                if (doc->realPath == realPath && (doc->sync.hasChanges() || doc->sync.version != *d.version))
                {
                    error = "the changes are for an older version of " + path;
                    return false;
                }
        }
        targets.push_back({&d, path, nullptr});
    }
    for (auto &t : targets)
        if (!(t.window = openFile ? openFile(t.path) : nullptr))
        {
            error = "cannot open " + t.path;
            if (returnTo)
                returnTo->focus();
            return false;
        }
    std::vector<EditorWindow *> changed;
    for (auto &t : targets)
    {
        auto &editor = t.window->getEditor();
        applyTextEdits(editor.scintilla, t.edits->edits, enc);
        editor.partialRedraw();
        if (std::find(changed.begin(), changed.end(), t.window) == changed.end())
            changed.push_back(t.window);
    }
    filesChanged = changed.size();
    if (returnTo)
        returnTo->focus();
    return true;
}

void LspManager::formatDocument(EditorWindow &w)
{
    auto &scintilla = w.getEditor().scintilla;
    Sci_Position selStart = call(scintilla, SCI_GETSELECTIONSTART, 0U, 0U);
    Sci_Position selEnd = call(scintilla, SCI_GETSELECTIONEND, 0U, 0U);
    bool selection = selStart != selEnd;
    // Without range formatting, the whole document is formatted.
    if (selection)
        if (auto *doc = findDocument(w); doc && doc->server->client &&
            !hasCapability(doc->server->client->capabilities(), "documentRangeFormattingProvider"))
            selection = false;
    auto *doc = prepareRequest( w, selection ? "documentRangeFormattingProvider" : "documentFormattingProvider",
                                selection ? "Format Selection" : "Format Document" );
    if (!doc)
        return;
    auto enc = doc->server->client->positionEncoding();
    json params = {
        {"textDocument", {{"uri", doc->uri}}},
        {"options", {
            {"tabSize", (int) call(scintilla, SCI_GETTABWIDTH, 0U, 0U)},
            {"insertSpaces", !call(scintilla, SCI_GETUSETABS, 0U, 0U)},
        }},
    };
    if (selection)
        params["range"] = rangeToJson(toLsp(scintilla, selStart, enc), toLsp(scintilla, selEnd, enc));
    int version = doc->sync.version;
    setStatus(*doc, doc->server->name + ": formatting...");
    doc->server->client->request(selection ? "textDocument/rangeFormatting" : "textDocument/formatting", std::move(params),
        [this, id = doc->id, version] (const json &result, const json &error) {
            auto *doc = findDocument(id);
            if (!doc)
                return;
            updateStatus(*doc);
            if (!error.is_null())
            {
                setStatus(*doc, "LSP: " + errorMessage(error));
                return;
            }
            if (doc->sync.version != version || doc->sync.hasChanges())
            {
                setStatus(*doc, "The document changed while it was being formatted");
                return;
            }
            auto edits = parseTextEdits(result);
            if (edits.empty())
            {
                setStatus(*doc, "Already formatted");
                return;
            }
            auto &editor = doc->window->getEditor();
            applyTextEdits(editor.scintilla, std::move(edits), doc->server->client->positionEncoding());
            call(editor.scintilla, SCI_SCROLLCARET, 0U, 0U);
            editor.partialRedraw();
            setStatus(*doc, "Formatted");
        });
}

void LspManager::renameSymbol(EditorWindow &w)
{
    auto *doc = prepareRequest(w, "renameProvider", "Rename Symbol");
    if (!doc)
        return;
    auto &scintilla = w.getEditor().scintilla;
    Sci_Position caret = call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
    Sci_Position start = call(scintilla, SCI_WORDSTARTPOSITION, caret, true);
    Sci_Position end = call(scintilla, SCI_WORDENDPOSITION, caret, true);
    TStringView word = turbo::getRangePointer(scintilla, start, end);
    std::string name(word.data(), word.size());
    auto params = positionParams(*doc);
    int version = doc->sync.version;
    auto &caps = doc->server->client->capabilities();
    auto provider = caps.find("renameProvider");
    if (provider != caps.end() && provider->is_object() && provider->value("prepareProvider", false))
    {
        // The server says whether the symbol can be renamed, and its name.
        doc->server->client->request("textDocument/prepareRename", params,
            [this, id = doc->id, name, params, version] (const json &result, const json &error) {
                auto *doc = findDocument(id);
                if (!doc)
                    return;
                if (!error.is_null() || result.is_null())
                {
                    std::string text = error.is_null() ? std::string("This symbol cannot be renamed.")
                                                       : doc->server->name + ": " + errorMessage(error) + ".";
                    // Usually the server couldn't make sense of the code
                    // there, e.g. because of a missing include.
                    size_t errors = 0;
                    std::string example;
                    for (auto &d : doc->diagnostics)
                        if (d.severity == 1 && errors++ == 0)
                            example = d.message.substr(0, d.message.find('\n'));
                    if (errors > 0)
                    {
                        int line = 0;
                        for (auto &d : doc->diagnostics)
                            if (d.severity == 1)
                            {
                                line = (int) call(doc->window->getEditor().scintilla, SCI_LINEFROMPOSITION, d.start, 0U) + 1;
                                break;
                            }
                        text += "\n\nThe file has " + std::to_string(errors) + (errors == 1 ? " error" : " errors") +
                                " (see Code > Diagnostics), e.g. in line " + std::to_string(line) + ":\n" + example;
                    }
                    if (doc->server->name == "clangd")
                        text += "\n\nclangd needs a compile_commands.json to know the project's include paths and flags.";
                    deferred.push_back([text] {
                        messageBoxRect(TRect(0, 0, 66, 15).move((TProgram::deskTop->size.x - 66) / 2, 3),
                                       text, mfError | mfOKButton);
                    });
                    return;
                }
                std::string placeholder = name;
                if (result.is_object() && result.contains("placeholder") && result["placeholder"].is_string())
                    placeholder = result["placeholder"].get<std::string>();
                else if (result.is_object() && result.contains("start"))
                {
                    // A range: the name is the text in it.
                    auto &scintilla = doc->window->getEditor().scintilla;
                    auto enc = doc->server->client->positionEncoding();
                    Sci_Position s = fromLsp(scintilla, positionFromJson(result["start"]), enc);
                    Sci_Position e = fromLsp(scintilla, positionFromJson(result.value("end", json())), enc);
                    TStringView text = turbo::getRangePointer(scintilla, s, e);
                    placeholder.assign(text.data(), text.size());
                }
                deferred.push_back([this, id, placeholder, params, version] {
                    askRename(id, placeholder, params, version);
                });
            });
    }
    else
        askRename(doc->id, name, std::move(params), version);
}

void LspManager::askRename(uint64_t docId, std::string name, json params, int version)
{
    char buf[256];
    strnzcpy(buf, TStringView(name).substr(0, sizeof(buf) - 1), sizeof(buf));
    if (inputBox("Rename Symbol", "~N~ew name", buf, sizeof(buf) - 1) != cmOK)
        return;
    std::string newName = buf;
    auto *doc = findDocument(docId);
    if (!doc || newName.empty() || newName == name || !doc->server->client)
        return;
    if (doc->sync.version != version || doc->sync.hasChanges())
    {
        setStatus(*doc, "The document changed; try again");
        return;
    }
    setStatus(*doc, doc->server->name + ": renaming...");

    // Some servers (e.g. clangd without a 'compile_commands.json') only know
    // the open files, and silently rename only there. Collecting where the
    // symbol is declared, defined and used first allows warning about it.
    struct Lookup { const char *method, *capability; };
    static constexpr Lookup lookups[] =
    {
        {"textDocument/declaration", "declarationProvider"},
        {"textDocument/definition", "definitionProvider"},
        {"textDocument/references", "referencesProvider"},
    };
    struct Pending
    {
        int count {0};
        std::vector<std::string> files;
    };
    auto pending = std::make_shared<Pending>();
    auto &caps = doc->server->client->capabilities();
    for (auto &lookup : lookups)
        if (hasCapability(caps, lookup.capability))
            ++pending->count;
    if (pending->count == 0)
    {
        sendRename(docId, name, newName, std::move(params), {});
        return;
    }
    for (auto &lookup : lookups)
    {
        if (!hasCapability(caps, lookup.capability))
            continue;
        json lookupParams = params;
        if (std::string_view(lookup.method) == "textDocument/references")
            lookupParams["context"] = {{"includeDeclaration", true}};
        doc->server->client->request(lookup.method, std::move(lookupParams),
            [this, docId, name, newName, params, pending] (const json &result, const json &) {
                for (auto &loc : parseLocations(result))
                {
                    std::string path = uriToPath(loc.uri);
                    if (!path.empty())
                        pending->files.push_back(realPathOf(path));
                }
                if (--pending->count == 0)
                    sendRename(docId, name, newName, params, std::move(pending->files));
            });
    }
}

void LspManager::sendRename( uint64_t docId, std::string oldName, std::string newName,
                             json params, std::vector<std::string> knownFiles )
{
    auto *doc = findDocument(docId);
    if (!doc || !doc->server->client)
        return;
    params["newName"] = newName;
    doc->server->client->request("textDocument/rename", std::move(params),
        [this, docId, oldName, newName, knownFiles] (const json &result, const json &error) {
            auto *doc = findDocument(docId);
            if (!doc)
                return;
            updateStatus(*doc);
            if (!error.is_null())
            {
                setStatus(*doc, "LSP: " + errorMessage(error));
                return;
            }
            auto edit = parseWorkspaceEdit(result);
            std::string failure;
            size_t files = 0;
            auto *window = doc->window;
            if (!applyWorkspaceEdit(edit, doc->server->client->positionEncoding(), window, failure, files))
            {
                messageBox(("Cannot rename: " + failure + ".").c_str(), mfError | mfOKButton);
                return;
            }
            if (!(doc = findDocument(docId)))
                return;
            setStatus(*doc, files == 0 ? std::string("Nothing to rename")
                                       : "Renamed to '" + newName + "' in " + std::to_string(files) +
                                         (files == 1 ? " file" : " files") + " (not saved)");
            // The files where the symbol is known to be, but that were not changed.
            std::vector<std::string> changed;
            for (auto &d : edit.documents)
                if (!d.edits.empty())
                    changed.push_back(realPathOf(uriToPath(d.uri)));
            std::vector<std::string> missed;
            for (auto &file : knownFiles)
                if ( std::find(changed.begin(), changed.end(), file) == changed.end() &&
                     std::find(missed.begin(), missed.end(), file) == missed.end() )
                    missed.push_back(file);
            if (missed.empty())
                return;
            std::string list;
            for (size_t i = 0; i < missed.size() && i < 8; ++i)
                list += "\n  " + displayPath(*doc->server, missed[i]);
            if (missed.size() > 8)
                list += "\n  ...";
            std::string text = "'" + oldName + "' was renamed in " + std::to_string(files) +
                (files == 1 ? " file" : " files") + ", but it is also in:" + list +
                "\n\n" + doc->server->name + " may not know the whole project";
            if (doc->server->name == "clangd")
                text += " (it needs a compile_commands.json)";
            text += ".";
            // Modal views must not run from within a client callback.
            deferred.push_back([text] {
                messageBoxRect(TRect(0, 0, 66, 14).move((TProgram::deskTop->size.x - 66) / 2, 3),
                               text, mfWarning | mfOKButton);
            });
        });
}

void LspManager::showCodeActions(EditorWindow &w)
{
    auto *doc = prepareRequest(w, "codeActionProvider", "Code Actions");
    if (!doc)
        return;
    auto &scintilla = w.getEditor().scintilla;
    auto enc = doc->server->client->positionEncoding();
    Sci_Position selStart = call(scintilla, SCI_GETSELECTIONSTART, 0U, 0U);
    Sci_Position selEnd = call(scintilla, SCI_GETSELECTIONEND, 0U, 0U);
    // The diagnostics the actions may fix: those in the selection or, if
    // there is none, in the caret's line.
    Sci_Position from = selStart, to = selEnd;
    if (from == to)
    {
        int line = (int) call(scintilla, SCI_LINEFROMPOSITION, selStart, 0U);
        from = call(scintilla, SCI_POSITIONFROMLINE, line, 0U);
        to = std::max(from + 1, (Sci_Position) call(scintilla, SCI_GETLINEENDPOSITION, line, 0U));
    }
    json diagnostics = json::array();
    Sci_Position rangeStart = selStart, rangeEnd = selEnd;
    for (auto &run : diagnosticRuns(*doc, from, to))
    {
        diagnostics.push_back(doc->diagnostics[run.index].raw);
        // Servers only offer fixes for the diagnostics in the requested range.
        if (selStart == selEnd)
        {
            rangeStart = std::min(rangeStart, run.start);
            rangeEnd = std::max(rangeEnd, run.end);
        }
    }
    json params = {
        {"textDocument", {{"uri", doc->uri}}},
        {"range", rangeToJson(toLsp(scintilla, rangeStart, enc), toLsp(scintilla, rangeEnd, enc))},
        {"context", {{"diagnostics", std::move(diagnostics)}, {"triggerKind", 1}}},
    };
    setStatus(*doc, doc->server->name + ": searching...");
    doc->server->client->request("textDocument/codeAction", std::move(params),
        [this, id = doc->id] (const json &result, const json &error) {
            auto *doc = findDocument(id);
            if (!doc)
                return;
            updateStatus(*doc);
            if (!error.is_null())
            {
                setStatus(*doc, "LSP: " + errorMessage(error));
                return;
            }
            std::vector<json> actions;
            if (result.is_array())
                for (auto &a : result)
                    if (a.is_object() && a.contains("title"))
                        actions.push_back(a);
            if (actions.empty())
            {
                setStatus(*doc, "No code actions available");
                return;
            }
            // Preferred actions (e.g. the usual fix for an error) first.
            std::stable_sort(actions.begin(), actions.end(), [] (auto &a, auto &b) {
                return a.value("isPreferred", false) && !b.value("isPreferred", false);
            });
            deferred.push_back([this, id, actions = std::move(actions)] {
                StringListModel model;
                for (size_t i = 0; i < actions.size(); ++i)
                {
                    auto &a = actions[i];
                    std::string text = a.value("title", "");
                    if (auto kind = a.find("kind"); kind != a.end() && kind->is_string() && !kind->get<std::string>().empty())
                        text += "  (" + kind->get<std::string>() + ")";
                    if (a.contains("disabled"))
                        text += "  [unavailable]";
                    model.entries.push_back({std::move(text), i});
                }
                std::string title = "Code Actions (" + std::to_string(actions.size()) + ")";
                if (auto *entry = execList(*TProgram::deskTop, title.c_str(), model, 0))
                    runCodeAction(id, actions[entry->index]);
            });
        });
}

void LspManager::runCodeAction(uint64_t docId, json action)
{
    auto *doc = findDocument(docId);
    if (!doc || !doc->server->client)
        return;
    // A bare 'Command'.
    if (auto cmd = action.find("command"); cmd != action.end() && cmd->is_string())
    {
        executeCommand(*doc, action);
        return;
    }
    if (auto disabled = action.find("disabled"); disabled != action.end())
    {
        setStatus(*doc, "Unavailable: " + (disabled->is_object() ? disabled->value("reason", "") : std::string()));
        return;
    }
    // Some servers compute the edit only when the action is resolved.
    auto &caps = doc->server->client->capabilities();
    auto provider = caps.find("codeActionProvider");
    bool canResolve = provider != caps.end() && provider->is_object() && provider->value("resolveProvider", false);
    if (!action.contains("edit") && canResolve)
    {
        doc->server->client->request("codeAction/resolve", action,
            [this, docId, action] (const json &result, const json &error) {
                auto *doc = findDocument(docId);
                if (!doc)
                    return;
                if (!error.is_null())
                {
                    setStatus(*doc, "LSP: " + errorMessage(error));
                    return;
                }
                applyCodeAction(docId, result.is_object() ? result : action);
            });
        return;
    }
    applyCodeAction(docId, action);
}

void LspManager::applyCodeAction(uint64_t docId, const json &action)
{
    auto *doc = findDocument(docId);
    if (!doc || !doc->server->client)
        return;
    if (auto edit = action.find("edit"); edit != action.end())
    {
        std::string failure;
        size_t files = 0;
        if (!applyWorkspaceEdit( parseWorkspaceEdit(*edit), doc->server->client->positionEncoding(),
                                 doc->window, failure, files ))
        {
            messageBox(("Cannot apply the code action: " + failure + ".").c_str(), mfError | mfOKButton);
            return;
        }
    }
    // A command runs after the edit, as the LSP says.
    if ((doc = findDocument(docId)))
        if (auto cmd = action.find("command"); cmd != action.end() && cmd->is_object())
            executeCommand(*doc, *cmd);
}

void LspManager::executeCommand(Document &doc, const json &command)
{
    if (!doc.server->client)
        return;
    json params = {{"command", command.value("command", "")}};
    if (auto args = command.find("arguments"); args != command.end())
        params["arguments"] = *args;
    // The server usually answers with a 'workspace/applyEdit' request of its
    // own (see 'Client::onApplyEdit').
    doc.server->client->request("workspace/executeCommand", std::move(params),
        [this, id = doc.id] (const json &, const json &error) {
            if (auto *doc = findDocument(id))
                if (!error.is_null())
                    setStatus(*doc, "LSP: " + errorMessage(error));
        });
}

/////////////////////////////////////////////////////////////////////////
// Includes

void LspManager::findIncludeTarget(EditorWindow &w, int line, std::function<void (std::string path)> done)
{
    auto *doc = findDocument(w);
    auto *client = doc ? doc->server->client.get() : nullptr;
    if ( !doc || !doc->opened || !client || client->state() != Client::State::Running ||
         !hasCapability(client->capabilities(), "documentLinkProvider") )
    {
        done({});
        return;
    }
    if (doc->sync.hasChanges())
        flushChanges(*doc);
    client->request("textDocument/documentLink", {{"textDocument", {{"uri", doc->uri}}}},
        [this, line, done = std::move(done)] (const json &result, const json &) {
            // The links of clangd are the includes, resolved with the
            // project's include paths.
            std::string path;
            if (result.is_array())
                for (auto &link : result)
                {
                    if (!link.is_object() || !link.contains("range") || !link.contains("target"))
                        continue;
                    if (positionFromJson(link["range"].value("start", json())).line != line)
                        continue;
                    if (link["target"].is_string())
                        path = uriToPath(link["target"].get<std::string>());
                    if (!path.empty())
                        break;
                }
            deferred.push_back([done, path] { done(path); });
        });
}
