#ifndef TURBO_LSP_PROTOCOL_H
#define TURBO_LSP_PROTOCOL_H

#include <nlohmann/json.hpp>
#include <turbo/scintilla.h>
#include <string>
#include <string_view>
#include <vector>

namespace turbo {
namespace lsp {

using json = nlohmann::json;

enum class PositionEncoding
{
    UTF8,
    UTF16,
};

// 'file://' URIs. 'path' must be absolute.
std::string pathToUri(std::string_view path);
// Returns an empty string if 'uri' is not a 'file://' URI.
std::string uriToPath(std::string_view uri);

// Number of UTF-16 code units needed to represent the UTF-8 text 'utf8'.
size_t utf16Length(std::string_view utf8) noexcept;
// Byte offset in 'utf8' that corresponds to 'units' UTF-16 code units,
// clamped to 'utf8.size()'. Never splits a UTF-8 sequence.
size_t utf8Offset(std::string_view utf8, size_t units) noexcept;

struct Position
{
    int line;
    int character;
};

// Conversions between Scintilla byte positions and LSP positions.
// 'fromLsp' clamps out-of-range positions to the document.
Position toLsp(TScintilla &scintilla, Sci_Position pos, PositionEncoding enc);
Sci_Position fromLsp(TScintilla &scintilla, Position p, PositionEncoding enc);

json toJson(Position p);
Position positionFromJson(const json &j);
json rangeToJson(Position start, Position end);

struct Location
{
    std::string uri;
    Position start, end;
};

// Parses the result of 'textDocument/definition' and similar requests:
// null, a 'Location', or an array of 'Location' or 'LocationLink'.
std::vector<Location> parseLocations(const json &result);

struct Symbol
{
    std::string name;
    std::string detail; // E.g. a function signature. May be empty.
    std::string container; // Name of the enclosing symbol. May be empty.
    int kind; // 'SymbolKind'.
    int depth; // Nesting level, for hierarchical document symbols.
    Location location; // Where the symbol's name is.
};

// Parses the result of 'textDocument/documentSymbol' ('DocumentSymbol[]',
// flattened in pre-order, or 'SymbolInformation[]') or 'workspace/symbol'
// ('SymbolInformation[]' or 'WorkspaceSymbol[]'). 'uri' is used for
// 'DocumentSymbol's, which don't specify one.
std::vector<Symbol> parseSymbols(const json &result, const std::string &uri = {});

// E.g. "Function" for 'SymbolKind.Function'.
const char *symbolKindName(int kind) noexcept;

} // namespace lsp
} // namespace turbo

#endif // TURBO_LSP_PROTOCOL_H
