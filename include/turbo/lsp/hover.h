#ifndef TURBO_LSP_HOVER_H
#define TURBO_LSP_HOVER_H

#include <turbo/lsp/protocol.h>
#include <optional>
#include <string>
#include <string_view>

namespace turbo {
namespace lsp {

// Converts the Markdown used in hover and signature documentation into
// plain text: code fences, emphasis, inline code markers, headers, links and
// backslash escapes are removed, and runs of blank lines are collapsed.
// Code blocks are kept verbatim.
std::string markdownToPlain(std::string_view markdown);

// Plain text of a 'MarkupContent', 'MarkedString' or 'MarkedString[]'.
std::string contentToPlain(const json &content);

// The text of a 'textDocument/hover' result, or an empty string.
std::string parseHover(const json &result);

struct SignatureHelp
{
    std::string label; // E.g. "int f(int a, int b)".
    // Byte range of the active parameter in 'label'. Empty if there is none.
    size_t paramStart {0}, paramEnd {0};
    std::string documentation; // Of the active parameter and the signature.
    int index {0}; // Of the active signature.
    int count {0}; // Number of signatures (overloads).
};

// Parses a 'textDocument/signatureHelp' result. Returns nothing if it is null
// or has no signatures. Parameter offsets in labels are in 'enc'.
std::optional<SignatureHelp> parseSignatureHelp(const json &result, PositionEncoding enc);

} // namespace lsp
} // namespace turbo

#endif // TURBO_LSP_HOVER_H
