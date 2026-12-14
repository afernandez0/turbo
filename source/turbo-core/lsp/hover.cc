#include <turbo/lsp/hover.h>

#include <ctype.h>
#include <vector>

namespace turbo {
namespace lsp {

static std::string_view trimRight(std::string_view s)
{
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
        s.remove_suffix(1);
    return s;
}

static bool isRule(std::string_view line)
{
    // '---', '***', '___' (possibly longer or with spaces).
    char c = 0;
    size_t count = 0;
    for (char ch : line)
    {
        if (ch == ' ')
            continue;
        if (ch != '-' && ch != '*' && ch != '_')
            return false;
        if (c && ch != c)
            return false;
        c = ch;
        ++count;
    }
    return count >= 3;
}

// Inline formatting of a line outside of code blocks.
static std::string inlineToPlain(std::string_view line)
{
    // Headers.
    size_t hashes = 0;
    while (hashes < line.size() && line[hashes] == '#')
        ++hashes;
    if (hashes > 0 && hashes <= 6 && hashes < line.size() && line[hashes] == ' ')
        line.remove_prefix(hashes + 1);

    std::string out;
    for (size_t i = 0; i < line.size(); ++i)
    {
        char c = line[i];
        if (c == '\\' && i + 1 < line.size() && ispunct((unsigned char) line[i + 1]))
        {
            out.push_back(line[++i]);
        }
        else if (c == '`')
        {
            // Inline code: keep the content, drop the backticks.
            size_t ticks = 1;
            while (i + ticks < line.size() && line[i + ticks] == '`')
                ++ticks;
            size_t close = line.find(std::string(ticks, '`'), i + ticks);
            if (close == std::string_view::npos)
            {
                out.append(line.substr(i, ticks));
                i += ticks - 1;
            }
            else
            {
                out.append(line.substr(i + ticks, close - (i + ticks)));
                i = close + ticks - 1;
            }
        }
        else if ((c == '*' || c == '_') && i + 1 < line.size() && line[i + 1] == c)
        {
            ++i; // Strong emphasis marker.
        }
        else if (c == '*' && i + 1 < line.size() && line[i + 1] != ' ')
        {
            // '*text*' -> 'text'. Other asterisks (pointers, operators,
            // bullets) are kept.
            size_t close = line.find('*', i + 1);
            if (close != std::string_view::npos && line[close - 1] != ' ')
            {
                out.append(inlineToPlain(line.substr(i + 1, close - i - 1)));
                i = close;
            }
            else
                out.push_back(c);
        }
        else if (c == '[')
        {
            // '[text](url)' -> 'text'.
            size_t close = line.find(']', i + 1);
            if ( close != std::string_view::npos && close + 1 < line.size() &&
                 line[close + 1] == '(' )
            {
                size_t end = line.find(')', close + 2);
                if (end != std::string_view::npos)
                {
                    out.append(line.substr(i + 1, close - i - 1));
                    i = end;
                    continue;
                }
            }
            out.push_back(c);
        }
        else
            out.push_back(c);
    }
    return out;
}

std::string markdownToPlain(std::string_view markdown)
{
    std::vector<std::string> lines;
    bool inCode = false;
    std::string fence;
    while (true)
    {
        size_t eol = markdown.find('\n');
        std::string_view line = trimRight(markdown.substr(0, eol));
        std::string_view trimmed = line;
        while (!trimmed.empty() && trimmed.front() == ' ')
            trimmed.remove_prefix(1);
        if (!inCode && (trimmed.substr(0, 3) == "```" || trimmed.substr(0, 3) == "~~~"))
        {
            inCode = true;
            fence = std::string(trimmed.substr(0, 3));
        }
        else if (inCode && trimmed.substr(0, 3) == fence)
            inCode = false;
        else if (inCode)
            lines.emplace_back(line);
        else if (isRule(trimmed))
            lines.emplace_back();
        else
            lines.push_back(inlineToPlain(line));
        if (eol == std::string_view::npos)
            break;
        markdown.remove_prefix(eol + 1);
    }
    // Collapse blank lines and trim them at both ends.
    std::string out;
    bool pendingBlank = false;
    for (auto &l : lines)
    {
        if (trimRight(l).empty())
        {
            pendingBlank = !out.empty();
            continue;
        }
        if (pendingBlank)
            out += "\n";
        if (!out.empty())
            out += "\n";
        out += l;
        pendingBlank = false;
    }
    return out;
}

std::string contentToPlain(const json &content)
{
    if (content.is_string()) // 'MarkedString' (Markdown).
        return markdownToPlain(content.get<std::string>());
    if (content.is_array())
    {
        std::string out;
        for (auto &item : content)
        {
            std::string text = contentToPlain(item);
            if (text.empty())
                continue;
            if (!out.empty())
                out += "\n\n";
            out += text;
        }
        return out;
    }
    if (content.is_object())
    {
        std::string value = content.value("value", "");
        if (content.contains("language")) // 'MarkedString' with a language: code.
            return std::string(trimRight(value));
        if (content.value("kind", "") == "markdown")
            return markdownToPlain(value);
        return value;
    }
    return {};
}

std::string parseHover(const json &result)
{
    if (!result.is_object())
        return {};
    auto contents = result.find("contents");
    if (contents == result.end())
        return {};
    return contentToPlain(*contents);
}

std::optional<SignatureHelp> parseSignatureHelp(const json &result, PositionEncoding enc)
{
    if (!result.is_object())
        return std::nullopt;
    auto signatures = result.find("signatures");
    if (signatures == result.end() || !signatures->is_array() || signatures->empty())
        return std::nullopt;
    SignatureHelp help;
    help.count = (int) signatures->size();
    int active = result.value("activeSignature", 0);
    if (active < 0 || active >= help.count)
        active = 0;
    help.index = active;
    auto &sig = (*signatures)[active];
    if (!sig.is_object())
        return std::nullopt;
    help.label = sig.value("label", "");

    // The signature's 'activeParameter' takes precedence over the global one.
    int activeParam = result.value("activeParameter", 0);
    if (auto it = sig.find("activeParameter"); it != sig.end() && it->is_number_integer())
        activeParam = it->get<int>();
    std::string paramDoc;
    auto params = sig.find("parameters");
    if ( params != sig.end() && params->is_array() &&
         0 <= activeParam && activeParam < (int) params->size() )
    {
        auto &param = (*params)[activeParam];
        auto label = param.find("label");
        if (label != param.end() && label->is_string())
        {
            // The first occurrence after the opening parenthesis, if any.
            std::string text = label->get<std::string>();
            size_t from = help.label.find('(');
            size_t pos = help.label.find(text, from == std::string::npos ? 0 : from);
            if (pos == std::string::npos)
                pos = help.label.find(text);
            if (pos != std::string::npos && !text.empty())
            {
                help.paramStart = pos;
                help.paramEnd = pos + text.size();
            }
        }
        else if (label != param.end() && label->is_array() && label->size() == 2 &&
                 (*label)[0].is_number_integer() && (*label)[1].is_number_integer())
        {
            size_t start = (*label)[0].get<size_t>(), end = (*label)[1].get<size_t>();
            if (enc == PositionEncoding::UTF16)
            {
                start = utf8Offset(help.label, start);
                end = utf8Offset(help.label, end);
            }
            if (start <= end && end <= help.label.size())
            {
                help.paramStart = start;
                help.paramEnd = end;
            }
        }
        if (auto doc = param.find("documentation"); doc != param.end())
            paramDoc = contentToPlain(*doc);
    }
    std::string sigDoc;
    if (auto doc = sig.find("documentation"); doc != sig.end())
        sigDoc = contentToPlain(*doc);
    help.documentation = paramDoc;
    if (!sigDoc.empty())
        help.documentation += (help.documentation.empty() ? "" : "\n\n") + sigDoc;
    return help;
}

} // namespace lsp
} // namespace turbo
