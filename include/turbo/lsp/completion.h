#ifndef TURBO_LSP_COMPLETION_H
#define TURBO_LSP_COMPLETION_H

#include <turbo/lsp/textedit.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace turbo {
namespace lsp {

struct CompletionItem
{
    std::string label;
    std::string detail;
    std::string filterText; // What the typed text is matched against.
    std::string sortText;
    int kind {0}; // 'CompletionItemKind'.
    bool preselect {false};
    bool isSnippet {false}; // Whether 'newText' uses snippet syntax.
    // The text to insert and, if 'hasRange', the range to replace (the insert
    // range of an 'InsertReplaceEdit'). Without a range, the word before the
    // caret is replaced.
    std::string newText;
    bool hasRange {false};
    Position rangeStart, rangeEnd;
    std::vector<TextEdit> additionalEdits;
    std::string command; // E.g. 'editor.action.triggerParameterHints'.
    json raw; // The item as received, for 'completionItem/resolve'.
};

struct CompletionList
{
    std::vector<CompletionItem> items;
    bool isIncomplete {false}; // Whether typing more should trigger a new request.
};

// Parses a 'textDocument/completion' result: null, 'CompletionItem[]' or
// 'CompletionList' (including its 'itemDefaults').
CompletionList parseCompletion(const json &result);

// Updates 'item' with a 'completionItem/resolve' result, which may add the
// properties that the server computes lazily (e.g. 'additionalTextEdits' for
// automatic imports).
void applyResolvedItem(CompletionItem &item, const json &resolved);

// Converts snippet syntax into plain text ('$1', '${1:default}',
// '${1|a,b|}', '$0', variables, escapes). '*selStart' and '*selEnd' are set
// to the byte range of the first tab stop (the one with the lowest number,
// '$0' being the last), which the caret should select.
std::string snippetToText(std::string_view snippet, size_t *selStart = nullptr, size_t *selEnd = nullptr);

// Fuzzy match of 'pattern' against 'candidate' (case-insensitive, characters
// in order). Returns -1 if it doesn't match. Higher is better: prefix
// matches, consecutive characters, word starts and exact case score higher.
int fuzzyScore(std::string_view pattern, std::string_view candidate) noexcept;

// Short name of a 'CompletionItemKind' (e.g. "fn", "var"), for display.
const char *completionKindName(int kind) noexcept;

} // namespace lsp
} // namespace turbo

#endif // TURBO_LSP_COMPLETION_H
