#ifndef TURBO_LSPMANAGER_H
#define TURBO_LSPMANAGER_H

#include <turbo/lsp/client.h>
#include <turbo/lsp/docsync.h>
#include <turbo/lsp/completion.h>
#include <turbo/lsp/textedit.h>
#include "lspconfig.h"
#include <chrono>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct EditorWindow;
class TGroup;
class TView;
class TooltipView;
struct TooltipLine;
class CompletionPopup;

// Connects editor windows to language servers: starts the servers on demand,
// keeps them in sync with the documents and shows their diagnostics.
class LspManager
{
public:

    LspManager() noexcept;
    ~LspManager();

    // Document lifecycle. 'w' must stay alive until 'closeDocument(w)'.
    void openDocument(EditorWindow &w);
    // Does not redraw anything, so it can be invoked while 'w' is being destroyed.
    void closeDocument(EditorWindow &w);
    void documentSaved(EditorWindow &w);
    // Reopens the document if its path or language changed. Cheap otherwise.
    void documentPathChanged(EditorWindow &w);
    void handleNotification(EditorWindow &w, const SCNotification &scn);

    // To be invoked from 'TApplication::idle'.
    void idle();
    // Stops all servers gracefully. Blocking.
    void shutdown();
    // Starts the servers that start with turbo (e.g. Python's), in the
    // workspace that contains 'dir'. Files opened later in that workspace
    // use them.
    void startServers(const std::string &dir);

    // Commands.
    void goToDiagnostic(EditorWindow &w, bool forward);
    void showDiagnostics(EditorWindow &w, TGroup &owner);
    void restartServer(EditorWindow &w);
    void showLog(TGroup &owner);

    // Navigation. Results with several locations are shown in a list.
    enum class LocationKind
    {
        Definition,
        Declaration,
        TypeDefinition,
    };
    void goToLocation(EditorWindow &w, LocationKind kind);
    void findReferences(EditorWindow &w);
    void showDocumentSymbols(EditorWindow &w);
    void showWorkspaceSymbols(EditorWindow &w);
    // Returns to where the last jump started. 'current' may be null.
    void goBack(EditorWindow *current);

    // Tooltips. Signature help also opens automatically when typing one of
    // the server's trigger characters, and follows the caret while open.
    void showHover(EditorWindow &w);
    // The hover documentation of the symbol under the caret, as plain text,
    // without showing anything. 'done' receives an empty string if there
    // is none (or no server); it is invoked from 'idle' or before returning.
    void requestHoverText(EditorWindow &w, std::function<void (std::string text)> done);
    // Overrides 'lsp.autoCompletion' of the configuration.
    void setAutoCompletion(bool enable);
    void showSignatureHelp(EditorWindow &w);
    // Closes the tooltip if it belongs to another window.
    void editorFocused(EditorWindow &w);

    // Shows the completion popup. It also opens automatically when typing
    // one of the server's trigger characters or, if enabled in the
    // configuration, a few identifier characters.
    void showCompletion(EditorWindow &w);

    // Edits. Changes to other files open them, so that they can be reviewed,
    // undone and saved.
    void formatDocument(EditorWindow &w); // Or the selection, if any.
    void renameSymbol(EditorWindow &w);
    void showCodeActions(EditorWindow &w);

    // Asks the server where the '#include' in line 'line' (0-based) of 'w'
    // points to. 'done' receives the path, or an empty string if the server
    // can't tell (or there is no server). It is always invoked from 'idle'
    // or before returning, never from within a client callback.
    void findIncludeTarget(EditorWindow &w, int line, std::function<void (std::string path)> done);

    // Provided by the application: opens 'path' (or focuses the window
    // that shows it) and returns its window, or null on failure.
    std::function<EditorWindow *(const std::string &path)> openFile;

    // A one-line status for 'w' (e.g. the diagnostic under the caret).
    // 'w' need not be managed by 'this'.
    const char *statusText(EditorWindow &w) noexcept;
    // Invoked when the status of any document changes.
    std::function<void ()> onStatusChanged;

private:

    using Clock = std::chrono::steady_clock;

    struct Server
    {
        const LspServerConfig *config;
        std::string root;
        std::string name; // Shown to the user.
        std::unique_ptr<turbo::lsp::Client> client;
        std::string error; // Why the server is not running.
    };

    struct Diagnostic
    {
        int severity;
        std::string message;
        // Kept up to date as the text is edited (see 'handleNotification').
        // The indicators can't be used for this because diagnostics with the
        // same severity may overlap.
        Sci_Position start, end;
        turbo::lsp::json raw; // As received, for the context of code actions.
    };

    struct Document
    {
        uint64_t id; // Used by asynchronous callbacks, which may outlive the document.
        EditorWindow *window;
        Server *server;
        std::string path, realPath, uri, languageId;
        turbo::lsp::DocumentSync sync;
        bool opened {false}; // Whether 'didOpen' was sent.
        Clock::time_point lastChange;
        std::vector<Diagnostic> diagnostics;
        std::string status;
    };

    // A run of text covered by a diagnostic indicator.
    struct DiagnosticRun
    {
        Sci_Position start, end;
        size_t index; // In 'Document::diagnostics'.
    };

    LspConfig config;
    bool configLoaded {false};
    bool shuttingDown {false};
    std::vector<std::unique_ptr<Server>> servers;
    std::vector<std::unique_ptr<Document>> documents;
    // Windows showing a file that is already synced through another window.
    // The protocol allows only one open document per file.
    // Where a jump started, for 'goBack'.
    struct BackEntry
    {
        std::string path;
        Sci_Position pos;
    };

    uint64_t nextDocumentId {1};
    EditorWindow *focusedWindow {nullptr}; // See 'editorFocused'.
    std::vector<BackEntry> backStack;
    // UI actions (e.g. modal lists) requested from response callbacks. They
    // are run from 'idle', outside of the clients' message processing.
    std::vector<std::function<void ()>> deferred;
    bool runningDeferred {false};

    enum class TooltipKind
    {
        Hover,
        Signature,
    };

    TooltipView *tooltip {nullptr};
    TooltipKind tooltipKind {TooltipKind::Hover};
    uint64_t tooltipDoc {0};
    Sci_Position tooltipAnchor {0};
    // Removed views are destroyed from 'idle', outside of event handling.
    std::vector<TView *> viewsToDestroy;

    // A signature help request to be sent from 'idle' for document
    // 'signatureDoc', unless it is 0.
    uint64_t signatureDoc {0};
    int signatureTriggerKind {1};
    std::string signatureTriggerChar;
    Clock::time_point signatureAfter;
    // Incremented to discard responses that are no longer wanted.
    uint64_t signatureGeneration {0};
    bool signatureInFlight {false};

    // An open completion popup (or one being requested).
    struct CompletionSession
    {
        uint64_t doc {0};
        Sci_Position wordStart {0}; // Where the text being completed starts.
        int line {0};
        std::vector<turbo::lsp::CompletionItem> items;
        std::vector<size_t> visible; // Indices into 'items', in display order.
        bool isIncomplete {false};
        // Label of the item to keep selected when the list is refiltered.
        // Items are tracked by label because a new response replaces them.
        std::string selectedLabel;
    };

    CompletionSession completion;
    CompletionPopup *completionPopup {nullptr};
    uint64_t completionGeneration {0};
    bool completionInFlight {false};
    // An accepted item waiting for 'completionItem/resolve' (see 'acceptCompletion').
    struct PendingAccept
    {
        uint64_t doc {0};
        turbo::lsp::CompletionItem item;
        Sci_Position wordStart {0};
        int line {0};
        Clock::time_point deadline;
        uint64_t generation {0};
    };

    PendingAccept pendingAccept;
    uint64_t acceptGeneration {0};

    // A completion request to be sent from 'idle', unless 0.
    uint64_t completionPendingDoc {0};
    int completionTriggerKind {1};
    std::string completionTriggerChar;
    Clock::time_point completionAfter;

    struct Duplicate
    {
        EditorWindow *window;
        std::string realPath;
    };
    std::vector<Duplicate> duplicates;

    Duplicate *findDuplicate(EditorWindow &w) noexcept;
    std::deque<std::string> logLines;

    Document *findDocument(EditorWindow &w) noexcept;
    Document *findDocument(uint64_t id) noexcept;
    void loadConfig(); // Once.
    Server &getServer(const LspServerConfig &config, const std::string &root);
    void startServer(Server &s);
    void addLog(std::string line);

    void sendDidOpen(Document &doc);
    void flushChanges(Document &doc);
    void handleDiagnostics(Server &s, const turbo::lsp::json &params);
    void applyDiagnostics(Document &doc, const turbo::lsp::json &diagnostics);
    void clearDiagnostics(Document &doc);
    std::vector<DiagnosticRun> diagnosticRuns(Document &doc, Sci_Position from, Sci_Position to);
    void updateStatus(Document &doc);
    void setStatus(Document &doc, std::string status);
    void updateStatus(Server &s);

    Document *prepareRequest(EditorWindow &w, const char *capability, const char *what);
    turbo::lsp::json positionParams(Document &doc);
    void requestLocations( Document &doc, const char *method, turbo::lsp::json params,
                           std::string title, std::string notFound, bool alwaysList );
    void showLocations( Document &doc, const std::vector<turbo::lsp::Location> &locations,
                        const std::string &title, bool alwaysList );
    void showSymbols( Document &doc, const std::vector<turbo::lsp::Symbol> &symbols,
                      const std::string &title, bool workspace );
    void pushBack(EditorWindow &w);
    bool jumpTo(const std::string &path, turbo::lsp::Position pos, turbo::lsp::PositionEncoding enc);
    bool jumpTo(const std::string &path, Sci_Position pos);
    std::string displayPath(const Server &s, const std::string &path) const;

    void openTooltip( Document &doc, Sci_Position anchor, std::vector<TooltipLine> lines,
                      TooltipKind kind );
    // 'redraw' is false when the window is being destroyed.
    void closeTooltip(bool redraw = true);
    void scheduleSignatureHelp(Document &doc, int triggerKind, std::string triggerChar);
    void requestSignatureHelp(Document &doc, bool manual);

    void scheduleCompletion(Document &doc, int triggerKind, std::string triggerChar, int delayMs);
    void requestCompletion(Document &doc, bool manual);
    // Filters and sorts the items with the text typed so far, and updates the
    // popup. Closes it if nothing matches or the caret left the word.
    void refilterCompletion(Document &doc);
    void acceptCompletion(size_t visibleIndex);
    void applyCompletion(Document &doc, const turbo::lsp::CompletionItem &item, Sci_Position wordStart, int line);
    void finishPendingAccept();
    void closeCompletion(bool redraw = true);
    void handleCompletionChar(Document &doc, int ch);

    // Applies 'edit' (opening the files it changes), then focuses 'returnTo'
    // if not null. Nothing is applied if a problem is found beforehand.
    bool applyWorkspaceEdit( const turbo::lsp::WorkspaceEdit &edit, turbo::lsp::PositionEncoding enc,
                             EditorWindow *returnTo, std::string &error, size_t &filesChanged );
    void askRename(uint64_t docId, std::string name, turbo::lsp::json position, int version);
    // 'knownFiles': where the server says the symbol is declared, defined or
    // used. Those that the rename doesn't change are reported.
    void sendRename( uint64_t docId, std::string oldName, std::string newName,
                     turbo::lsp::json params, std::vector<std::string> knownFiles );
    void runCodeAction(uint64_t docId, turbo::lsp::json action);
    void applyCodeAction(uint64_t docId, const turbo::lsp::json &action);
    void executeCommand(Document &doc, const turbo::lsp::json &command);
};

#endif // TURBO_LSPMANAGER_H
