#ifndef TURBO_LSP_DOCSYNC_H
#define TURBO_LSP_DOCSYNC_H

#include <turbo/lsp/protocol.h>
#include <vector>

namespace turbo {
namespace lsp {

// Values of 'TextDocumentSyncKind'.
enum class SyncKind
{
    None = 0,
    Full = 1,
    Incremental = 2,
};

// Returns the 'change' sync kind announced in the server's capabilities.
SyncKind getSyncKind(const json &capabilities);

// Tracks the changes made to a Scintilla document so that they can be sent
// in 'textDocument/didChange' notifications.
class DocumentSync
{
public:

    int version {0};

    // Must be invoked with every SCN_MODIFIED notification of the document,
    // as they are received (the document state must match the notification).
    void handleModification(TScintilla &scintilla, const SCNotification &scn, PositionEncoding enc);

    bool hasChanges() const noexcept { return dirty; }

    // Returns the 'contentChanges' for a 'didChange' notification, increments
    // 'version' and forgets the pending changes.
    json takeChanges(TScintilla &scintilla, SyncKind kind);

    // Forgets the pending changes (e.g. after sending the full document text).
    void clear() noexcept;

private:

    bool dirty {false};
    std::vector<json> changes; // Incremental changes, in order.
};

// The full document text.
std::string getText(TScintilla &scintilla);

} // namespace lsp
} // namespace turbo

#endif // TURBO_LSP_DOCSYNC_H
