#include <turbo/lsp/completion.h>

#include <ctype.h>
#include <limits.h>

namespace turbo {
namespace lsp {

static std::string itemString(const json &j, const char *name)
{
    auto it = j.find(name);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

static bool readItemRange(const json &j, Position &start, Position &end)
{
    if (!j.is_object() || !j.contains("start"))
        return false;
    start = positionFromJson(j["start"]);
    end = j.contains("end") ? positionFromJson(j["end"]) : start;
    return true;
}

static void readItem(const json &j, const json &defaults, CompletionItem &item)
{
    item.label = itemString(j, "label");
    // 'labelDetails' (LSP 3.17) is often more informative than 'detail'.
    item.detail = itemString(j, "detail");
    if (auto ld = j.find("labelDetails"); ld != j.end() && ld->is_object())
    {
        std::string detail = itemString(*ld, "detail"), description = itemString(*ld, "description");
        std::string d = detail + (!detail.empty() && !description.empty() ? " " : "") + description;
        if (!d.empty())
            item.detail = d;
    }
    item.filterText = itemString(j, "filterText");
    if (item.filterText.empty())
        item.filterText = item.label;
    item.sortText = itemString(j, "sortText");
    if (item.sortText.empty())
        item.sortText = item.label;
    item.kind = j.value("kind", 0);
    item.preselect = j.value("preselect", false);

    int format = defaults.value("insertTextFormat", 1);
    if (auto f = j.find("insertTextFormat"); f != j.end() && f->is_number_integer())
        format = f->get<int>();
    item.isSnippet = format == 2;

    std::string insertText = itemString(j, "insertText");
    if (auto edit = j.find("textEdit"); edit != j.end() && edit->is_object())
    {
        // 'TextEdit' or 'InsertReplaceEdit'.
        item.newText = itemString(*edit, "newText");
        if (auto r = edit->find("insert"); r != edit->end())
            item.hasRange = readItemRange(*r, item.rangeStart, item.rangeEnd);
        else if (auto r = edit->find("range"); r != edit->end())
            item.hasRange = readItemRange(*r, item.rangeStart, item.rangeEnd);
    }
    else
    {
        item.newText = !insertText.empty() ? insertText : itemString(j, "textEditText");
        if (item.newText.empty())
            item.newText = item.label;
        // 'itemDefaults.editRange': a range or '{insert, replace}'.
        if (auto r = defaults.find("editRange"); r != defaults.end() && r->is_object())
        {
            if (auto ins = r->find("insert"); ins != r->end())
                item.hasRange = readItemRange(*ins, item.rangeStart, item.rangeEnd);
            else
                item.hasRange = readItemRange(*r, item.rangeStart, item.rangeEnd);
        }
    }
    if (auto edits = j.find("additionalTextEdits"); edits != j.end())
        item.additionalEdits = parseTextEdits(*edits);
    if (auto cmd = j.find("command"); cmd != j.end() && cmd->is_object())
        item.command = itemString(*cmd, "command");
    item.raw = j;
}

void applyResolvedItem(CompletionItem &item, const json &resolved)
{
    if (!resolved.is_object())
        return;
    if (auto edits = resolved.find("additionalTextEdits"); edits != resolved.end())
        item.additionalEdits = parseTextEdits(*edits);
    if (auto detail = resolved.find("detail"); detail != resolved.end() && detail->is_string() && item.detail.empty())
        item.detail = detail->get<std::string>();
    if (auto cmd = resolved.find("command"); cmd != resolved.end() && cmd->is_object())
        item.command = itemString(*cmd, "command");
}

CompletionList parseCompletion(const json &result)
{
    CompletionList list;
    const json *items = nullptr;
    static const json noDefaults = json::object();
    const json *defaults = &noDefaults;
    if (result.is_array())
        items = &result;
    else if (result.is_object())
    {
        list.isIncomplete = result.value("isIncomplete", false);
        if (auto it = result.find("items"); it != result.end() && it->is_array())
            items = &*it;
        if (auto d = result.find("itemDefaults"); d != result.end() && d->is_object())
            defaults = &*d;
    }
    if (items)
        for (auto &j : *items)
        {
            if (!j.is_object())
                continue;
            CompletionItem item;
            readItem(j, *defaults, item);
            if (!item.label.empty())
                list.items.push_back(std::move(item));
        }
    return list;
}

/////////////////////////////////////////////////////////////////////////
// Snippets

namespace {

struct SnippetParser
{
    std::string_view s;
    size_t i {0};
    std::string out;
    // The best tab stop found so far: lowest number >= 1, or 0 if only '$0'.
    long bestNumber {LONG_MAX};
    size_t bestStart {0}, bestEnd {0};
    bool haveBest {false};

    void tabStop(long number, size_t start, size_t end)
    {
        long rank = number == 0 ? LONG_MAX - 1 : number; // '$0' is the last one.
        if (!haveBest || rank < bestNumber)
        {
            haveBest = true;
            bestNumber = rank;
            bestStart = start;
            bestEnd = end;
        }
    }

    bool readNumber(long &n)
    {
        size_t j = i;
        n = 0;
        while (j < s.size() && isdigit((unsigned char) s[j]))
            n = n*10 + (s[j++] - '0');
        if (j == i)
            return false;
        i = j;
        return true;
    }

    bool readName(std::string_view &name)
    {
        size_t j = i;
        while (j < s.size() && (isalnum((unsigned char) s[j]) || s[j] == '_'))
            ++j;
        if (j == i || isdigit((unsigned char) s[i]))
            return false;
        name = s.substr(i, j - i);
        i = j;
        return true;
    }

    // Parses text until one of 'stops' (unescaped) or the end.
    void parse(std::string_view stops)
    {
        while (i < s.size())
        {
            char c = s[i];
            if (stops.find(c) != std::string_view::npos)
                return;
            if (c == '\\' && i + 1 < s.size() && std::string_view("$}\\,|").find(s[i + 1]) != std::string_view::npos)
            {
                out.push_back(s[i + 1]);
                i += 2;
            }
            else if (c == '$')
                parseDollar();
            else
            {
                out.push_back(c);
                ++i;
            }
        }
    }

    void parseDollar()
    {
        size_t dollar = i++;
        long n;
        std::string_view name;
        if (readNumber(n))
        {
            tabStop(n, out.size(), out.size()); // '$1'.
            return;
        }
        if (i < s.size() && s[i] == '{')
        {
            ++i;
            size_t start = out.size();
            if (readNumber(n))
            {
                if (i < s.size() && s[i] == ':')
                {
                    ++i;
                    parse("}"); // '${1:placeholder}', possibly nested.
                }
                else if (i < s.size() && s[i] == '|')
                {
                    // '${1|one,two|}': the first choice.
                    ++i;
                    parse(",|");
                    while (i < s.size() && s[i] == ',')
                    {
                        ++i;
                        size_t len = out.size();
                        parse(",|");
                        out.resize(len); // Discard the other choices.
                    }
                    if (i < s.size() && s[i] == '|')
                        ++i;
                }
                if (i < s.size() && s[i] == '}')
                    ++i;
                tabStop(n, start, out.size());
                return;
            }
            if (s.find('}', i) == std::string_view::npos)
            {
                // Never closed: not valid syntax, so keep it as text.
                out.append(s.substr(dollar));
                i = s.size();
                return;
            }
            if (readName(name))
            {
                // '${VAR}', '${VAR:default}' or a transform: use the default.
                if (i < s.size() && s[i] == ':')
                {
                    ++i;
                    parse("}");
                }
                else
                    while (i < s.size() && s[i] != '}')
                        ++i;
                if (i < s.size() && s[i] == '}')
                    ++i;
                return;
            }
            // Not valid syntax: keep it as text.
            out.append(s.substr(dollar, i - dollar));
            return;
        }
        if (readName(name))
            return; // '$VAR': variables are not supported, so they are empty.
        out.push_back('$');
    }
};

} // namespace

std::string snippetToText(std::string_view snippet, size_t *selStart, size_t *selEnd)
{
    SnippetParser p {snippet};
    p.parse({});
    size_t start = p.haveBest ? p.bestStart : p.out.size();
    size_t end = p.haveBest ? p.bestEnd : p.out.size();
    if (selStart)
        *selStart = start;
    if (selEnd)
        *selEnd = end;
    return std::move(p.out);
}

/////////////////////////////////////////////////////////////////////////
// Fuzzy matching

static bool isWordStart(std::string_view s, size_t i)
{
    if (i == 0)
        return true;
    unsigned char prev = s[i - 1], cur = s[i];
    if (!isalnum(prev))
        return true;
    return islower(prev) && isupper(cur); // camelCase.
}

int fuzzyScore(std::string_view pattern, std::string_view candidate) noexcept
{
    if (pattern.empty())
        return 0;
    int score = 0;
    size_t j = 0;
    size_t lastMatch = std::string_view::npos;
    for (size_t i = 0; i < pattern.size(); ++i)
    {
        unsigned char pc = pattern[i];
        // Prefer a match at a word start, if there's one before the next
        // plain match would make us skip too much.
        size_t found = std::string_view::npos, wordStart = std::string_view::npos;
        for (size_t k = j; k < candidate.size(); ++k)
            if (tolower((unsigned char) candidate[k]) == tolower(pc))
            {
                if (found == std::string_view::npos)
                    found = k;
                if (isWordStart(candidate, k))
                {
                    wordStart = k;
                    break;
                }
            }
        if (found == std::string_view::npos)
            return -1;
        size_t k = found;
        // Jump to a later word start only if this isn't continuing a run.
        if (wordStart != std::string_view::npos && !(lastMatch != std::string_view::npos && found == lastMatch + 1))
            k = wordStart;
        score += 1;
        if (k == 0)
            score += 8; // Prefix.
        if (lastMatch != std::string_view::npos && k == lastMatch + 1)
            score += 5; // Consecutive.
        if (isWordStart(candidate, k))
            score += 3;
        if ((unsigned char) candidate[k] == pc)
            score += 1; // Same case.
        score -= (int) (k - j > 4 ? 4 : k - j); // Gap.
        lastMatch = k;
        j = k + 1;
    }
    // Shorter candidates win ties.
    score -= (int) std::min<size_t>(candidate.size() - pattern.size(), 10) / 3;
    return score < 0 ? 0 : score;
}

const char *completionKindName(int kind) noexcept
{
    static const char *const names[] =
    {
        "text", "method", "fn", "ctor", "field", "var", "class", "iface",
        "module", "prop", "unit", "value", "enum", "keyword", "snippet",
        "color", "file", "ref", "folder", "member", "const", "struct",
        "event", "op", "type",
    };
    if (1 <= kind && kind <= (int) (sizeof(names)/sizeof(names[0])))
        return names[kind - 1];
    return "";
}

} // namespace lsp
} // namespace turbo
