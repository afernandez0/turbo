#include <turbo/lsp/jsonrpc.h>

#include <ctype.h>
#include <strings.h>

namespace turbo {
namespace lsp {

static std::string_view trim(std::string_view s)
{
    while (!s.empty() && isspace((unsigned char) s.front()))
        s.remove_prefix(1);
    while (!s.empty() && isspace((unsigned char) s.back()))
        s.remove_suffix(1);
    return s;
}

// Parses the header block (without the final empty line). Returns false if
// it is malformed or has no valid 'Content-Length'.
static bool parseHeaders(std::string_view headers, size_t &contentLength)
{
    bool found = false;
    while (!headers.empty())
    {
        size_t eol = headers.find("\r\n");
        std::string_view line = headers.substr(0, eol);
        headers = eol == std::string_view::npos ? std::string_view() : headers.substr(eol + 2);
        size_t colon = line.find(':');
        if (colon == std::string_view::npos)
            return false;
        std::string_view name = trim(line.substr(0, colon));
        std::string_view value = trim(line.substr(colon + 1));
        if (name.size() == 14 && strncasecmp(name.data(), "Content-Length", 14) == 0)
        {
            if (value.empty() || value.size() > 12)
                return false;
            size_t n = 0;
            for (char c : value)
            {
                if (!isdigit((unsigned char) c))
                    return false;
                n = n*10 + (c - '0');
            }
            contentLength = n;
            found = true;
        }
    }
    return found;
}

bool MessageReader::feed(std::string_view data, const std::function<void (std::string)> &onMessage)
{
    buffer.append(data);
    while (true)
    {
        size_t headerEnd = buffer.find("\r\n\r\n", pos);
        if (headerEnd == std::string::npos)
        {
            // Guard against garbage that never contains a header terminator.
            if (buffer.size() - pos > 64*1024)
                return false;
            break;
        }
        size_t contentLength;
        if (!parseHeaders(std::string_view(buffer).substr(pos, headerEnd - pos), contentLength))
            return false;
        size_t bodyStart = headerEnd + 4;
        if (buffer.size() - bodyStart < contentLength)
            break;
        onMessage(buffer.substr(bodyStart, contentLength));
        pos = bodyStart + contentLength;
    }
    // Discard consumed data once it makes up most of the buffer.
    if (pos > 0 && pos >= buffer.size() / 2)
    {
        buffer.erase(0, pos);
        pos = 0;
    }
    return true;
}

std::string frameMessage(std::string_view body)
{
    std::string msg = "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n";
    msg.append(body);
    return msg;
}

} // namespace lsp
} // namespace turbo
