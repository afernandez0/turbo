#ifndef TURBO_LSP_TEXTEDIT_H
#define TURBO_LSP_TEXTEDIT_H

#include <turbo/lsp/protocol.h>
#include <optional>
#include <vector>

namespace turbo {
namespace lsp {

struct TextEdit
{
    Position start, end;
    std::string newText;
};

// Parses a 'TextEdit[]'. Invalid items are skipped.
std::vector<TextEdit> parseTextEdits(const json &edits);
// Parses a 'TextEdit'. Returns false if it is not valid.
bool parseTextEdit(const json &edit, TextEdit &out);

// Applies 'edits', whose positions refer to the document before any of them
// is applied, in a single undo action. As in the LSP, they must not overlap;
// edits at the same position are applied in the order they come.
void applyTextEdits(TScintilla &scintilla, std::vector<TextEdit> edits, PositionEncoding enc);

struct DocumentEdits
{
    std::string uri;
    // The document version the edits were computed for, if specified.
    std::optional<int> version;
    std::vector<TextEdit> edits;
};

struct WorkspaceEdit
{
    // In the order they must be applied. A document may appear more than
    // once, in which case each entry refers to the result of the previous one.
    std::vector<DocumentEdits> documents;
    // File operations (create/rename/delete), which are not supported.
    bool hasResourceOperations {false};
};

// Parses a 'WorkspaceEdit', from either 'documentChanges' (preferred, as the
// LSP says) or 'changes'.
WorkspaceEdit parseWorkspaceEdit(const json &edit);

} // namespace lsp
} // namespace turbo

#endif // TURBO_LSP_TEXTEDIT_H
