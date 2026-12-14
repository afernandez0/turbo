#ifndef TURBO_LSP_JSONRPC_H
#define TURBO_LSP_JSONRPC_H

#include <functional>
#include <string>
#include <string_view>

namespace turbo {
namespace lsp {

// Splits a byte stream into the bodies of 'Content-Length'-framed messages,
// as used by the Language Server Protocol's base protocol.
class MessageReader
{
public:

    // Appends 'data' to the internal buffer and invokes 'onMessage' for each
    // complete message body. Returns false if a malformed header was found, in
    // which case the stream cannot be recovered.
    bool feed(std::string_view data, const std::function<void (std::string)> &onMessage);

private:

    std::string buffer;
    size_t pos {0}; // Start of the current, incomplete message.
};

// Returns 'body' preceded by its 'Content-Length' header.
std::string frameMessage(std::string_view body);

} // namespace lsp
} // namespace turbo

#endif // TURBO_LSP_JSONRPC_H
