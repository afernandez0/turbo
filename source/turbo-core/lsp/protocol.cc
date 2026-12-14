#define Uses_TStringView
#include <tvision/tv.h>

#include <turbo/lsp/protocol.h>

namespace turbo {
namespace lsp {

static bool isUnreserved(unsigned char c)
{
    return ('A' <= c && c <= 'Z') || ('a' <= c && c <= 'z') || ('0' <= c && c <= '9')
        || c == '-' || c == '.' || c == '_' || c == '~' || c == '/';
}

std::string pathToUri(std::string_view path)
{
    static const char hex[] = "0123456789ABCDEF";
    std::string uri = "file://";
    for (unsigned char c : path)
    {
        if (isUnreserved(c))
            uri.push_back(c);
        else
        {
            uri.push_back('%');
            uri.push_back(hex[c >> 4]);
            uri.push_back(hex[c & 0xF]);
        }
    }
    return uri;
}

static int hexValue(char c)
{
    if ('0' <= c && c <= '9') return c - '0';
    if ('a' <= c && c <= 'f') return c - 'a' + 10;
    if ('A' <= c && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string uriToPath(std::string_view uri)
{
    constexpr std::string_view scheme = "file://";
    if (uri.substr(0, scheme.size()) != scheme)
        return {};
    uri.remove_prefix(scheme.size());
    // Skip the authority ('file://localhost/path').
    size_t slash = uri.find('/');
    if (slash == std::string_view::npos)
        return {};
    uri.remove_prefix(slash);
    std::string path;
    for (size_t i = 0; i < uri.size(); ++i)
    {
        int hi, lo;
        if ( uri[i] == '%' && i + 2 < uri.size()
             && (hi = hexValue(uri[i + 1])) >= 0 && (lo = hexValue(uri[i + 2])) >= 0 )
        {
            path.push_back(char(hi << 4 | lo));
            i += 2;
        }
        else
            path.push_back(uri[i]);
    }
    return path;
}

// Length of the UTF-8 sequence starting with 'lead', or 1 if it is invalid.
static size_t seqLength(unsigned char lead) noexcept
{
    if (lead < 0x80) return 1;
    if ((lead & 0xE0) == 0xC0) return 2;
    if ((lead & 0xF0) == 0xE0) return 3;
    if ((lead & 0xF8) == 0xF0) return 4;
    return 1;
}

size_t utf16Length(std::string_view utf8) noexcept
{
    size_t units = 0;
    for (size_t i = 0; i < utf8.size();)
    {
        size_t len = seqLength(utf8[i]);
        units += len == 4 ? 2 : 1;
        i += len;
    }
    return units;
}

size_t utf8Offset(std::string_view utf8, size_t units) noexcept
{
    size_t i = 0;
    while (i < utf8.size() && units > 0)
    {
        size_t len = seqLength(utf8[i]);
        size_t needed = len == 4 ? 2 : 1;
        if (needed > units) // Points to the middle of a surrogate pair.
            break;
        units -= needed;
        i = std::min(i + len, utf8.size());
    }
    return i;
}

static std::string_view lineText(TScintilla &scintilla, Sci_Position lineStart, Sci_Position end)
{
    TStringView s = getRangePointer(scintilla, lineStart, end);
    return {s.data(), s.size()};
}

Position toLsp(TScintilla &scintilla, Sci_Position pos, PositionEncoding enc)
{
    int line = (int) call(scintilla, SCI_LINEFROMPOSITION, pos, 0U);
    Sci_Position lineStart = call(scintilla, SCI_POSITIONFROMLINE, line, 0U);
    Sci_Position bytes = pos - lineStart;
    if (enc == PositionEncoding::UTF8)
        return {line, (int) bytes};
    return {line, (int) utf16Length(lineText(scintilla, lineStart, pos))};
}

Sci_Position fromLsp(TScintilla &scintilla, Position p, PositionEncoding enc)
{
    Sci_Position lineCount = call(scintilla, SCI_GETLINECOUNT, 0U, 0U);
    if (p.line < 0)
        return 0;
    if (p.line >= lineCount)
        return call(scintilla, SCI_GETLENGTH, 0U, 0U);
    Sci_Position lineStart = call(scintilla, SCI_POSITIONFROMLINE, p.line, 0U);
    Sci_Position lineEnd = call(scintilla, SCI_GETLINEENDPOSITION, p.line, 0U);
    size_t character = p.character < 0 ? 0 : (size_t) p.character;
    if (enc == PositionEncoding::UTF8)
        return lineStart + (Sci_Position) std::min<size_t>(character, lineEnd - lineStart);
    return lineStart + (Sci_Position) utf8Offset(lineText(scintilla, lineStart, lineEnd), character);
}

json toJson(Position p)
{
    return {{"line", p.line}, {"character", p.character}};
}

Position positionFromJson(const json &j)
{
    Position p {0, 0};
    if (j.is_object())
    {
        p.line = j.value("line", 0);
        p.character = j.value("character", 0);
    }
    return p;
}

json rangeToJson(Position start, Position end)
{
    return {{"start", toJson(start)}, {"end", toJson(end)}};
}

static bool readRange(const json &j, Position &start, Position &end)
{
    if (!j.is_object())
        return false;
    auto s = j.find("start"), e = j.find("end");
    if (s == j.end())
        return false;
    start = positionFromJson(*s);
    end = e != j.end() ? positionFromJson(*e) : start;
    return true;
}

static bool readLocation(const json &j, Location &loc)
{
    if (!j.is_object())
        return false;
    // 'LocationLink'.
    if (auto uri = j.find("targetUri"); uri != j.end() && uri->is_string())
    {
        loc.uri = uri->get<std::string>();
        auto range = j.find("targetSelectionRange");
        if (range == j.end())
            range = j.find("targetRange");
        return range != j.end() && readRange(*range, loc.start, loc.end);
    }
    // 'Location'.
    auto uri = j.find("uri");
    if (uri == j.end() || !uri->is_string())
        return false;
    loc.uri = uri->get<std::string>();
    loc.start = loc.end = {0, 0};
    // The range is optional in 'WorkspaceSymbol' locations.
    if (auto range = j.find("range"); range != j.end())
        readRange(*range, loc.start, loc.end);
    return true;
}

std::vector<Location> parseLocations(const json &result)
{
    std::vector<Location> locations;
    Location loc;
    if (result.is_array())
    {
        for (auto &item : result)
            if (readLocation(item, loc))
                locations.push_back(std::move(loc));
    }
    else if (readLocation(result, loc))
        locations.push_back(std::move(loc));
    return locations;
}

static std::string stringField(const json &j, const char *name)
{
    auto it = j.find(name);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

static void readDocumentSymbols( const json &items, const std::string &uri,
                                 const std::string &container, int depth,
                                 std::vector<Symbol> &out )
{
    for (auto &item : items)
    {
        if (!item.is_object())
            continue;
        Symbol sym;
        sym.name = stringField(item, "name");
        sym.detail = stringField(item, "detail");
        sym.container = container;
        sym.kind = item.value("kind", 0);
        sym.depth = depth;
        sym.location.uri = uri;
        auto range = item.find("selectionRange");
        if (range == item.end())
            range = item.find("range");
        if (range == item.end() || !readRange(*range, sym.location.start, sym.location.end))
            continue;
        std::string name = sym.name;
        out.push_back(std::move(sym));
        if (auto children = item.find("children"); children != item.end() && children->is_array())
            readDocumentSymbols(*children, uri, name, depth + 1, out);
    }
}

std::vector<Symbol> parseSymbols(const json &result, const std::string &uri)
{
    std::vector<Symbol> symbols;
    if (!result.is_array())
        return symbols;
    for (auto &item : result)
    {
        if (!item.is_object())
            continue;
        if (item.contains("location"))
        {
            // 'SymbolInformation' or 'WorkspaceSymbol'.
            Symbol sym;
            if (!readLocation(item["location"], sym.location))
                continue;
            sym.name = stringField(item, "name");
            sym.container = stringField(item, "containerName");
            sym.kind = item.value("kind", 0);
            sym.depth = 0;
            symbols.push_back(std::move(sym));
        }
        else
            readDocumentSymbols(json::array({item}), uri, {}, 0, symbols);
    }
    return symbols;
}

const char *symbolKindName(int kind) noexcept
{
    static const char *const names[] =
    {
        "File", "Module", "Namespace", "Package", "Class", "Method", "Property",
        "Field", "Constructor", "Enum", "Interface", "Function", "Variable",
        "Constant", "String", "Number", "Boolean", "Array", "Object", "Key",
        "Null", "EnumMember", "Struct", "Event", "Operator", "TypeParameter",
    };
    if (1 <= kind && kind <= (int) (sizeof(names)/sizeof(names[0])))
        return names[kind - 1];
    return "Symbol";
}

} // namespace lsp
} // namespace turbo
