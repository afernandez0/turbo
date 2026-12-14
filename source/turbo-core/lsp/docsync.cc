#define Uses_TStringView
#include <tvision/tv.h>

#include <turbo/lsp/docsync.h>

namespace turbo {
namespace lsp {

SyncKind getSyncKind(const json &capabilities)
{
    auto it = capabilities.find("textDocumentSync");
    if (it == capabilities.end())
        return SyncKind::None;
    const json *change = nullptr;
    if (it->is_number_integer())
        change = &*it;
    else if (it->is_object())
        if (auto c = it->find("change"); c != it->end() && c->is_number_integer())
            change = &*c;
    if (!change)
        return SyncKind::None;
    switch (change->get<int>())
    {
        case 1: return SyncKind::Full;
        case 2: return SyncKind::Incremental;
        default: return SyncKind::None;
    }
}

std::string getText(TScintilla &scintilla)
{
    Sci_Position length = call(scintilla, SCI_GETLENGTH, 0U, 0U);
    TStringView text = getRangePointer(scintilla, 0, length);
    return {text.data(), text.size()};
}

void DocumentSync::handleModification(TScintilla &scintilla, const SCNotification &scn, PositionEncoding enc)
{
    if (scn.nmhdr.code != SCN_MODIFIED)
        return;
    if (scn.modificationType & SC_MOD_INSERTTEXT)
    {
        // The text has already been inserted, but the position of the
        // insertion point itself is not affected by it.
        Position start = toLsp(scintilla, scn.position, enc);
        changes.push_back({
            {"range", rangeToJson(start, start)},
            {"text", std::string(scn.text ? scn.text : "", scn.text ? scn.length : 0)},
        });
        dirty = true;
    }
    else if (scn.modificationType & SC_MOD_BEFOREDELETE)
    {
        // The text is still in the document, so both ends can be computed.
        Position start = toLsp(scintilla, scn.position, enc);
        Position end = toLsp(scintilla, scn.position + scn.length, enc);
        changes.push_back({
            {"range", rangeToJson(start, end)},
            {"text", ""},
        });
        dirty = true;
    }
}

json DocumentSync::takeChanges(TScintilla &scintilla, SyncKind kind)
{
    json result = json::array();
    if (kind == SyncKind::Incremental)
        for (auto &change : changes)
            result.push_back(std::move(change));
    else
        result.push_back({{"text", getText(scintilla)}});
    ++version;
    clear();
    return result;
}

void DocumentSync::clear() noexcept
{
    changes.clear();
    dirty = false;
}

} // namespace lsp
} // namespace turbo
