#include <turbo/lsp/textedit.h>

#include <algorithm>

namespace turbo {
namespace lsp {

bool parseTextEdit(const json &edit, TextEdit &out)
{
    if (!edit.is_object())
        return false;
    auto range = edit.find("range");
    auto text = edit.find("newText");
    if ( range == edit.end() || !range->is_object() || !range->contains("start") ||
         text == edit.end() || !text->is_string() )
        return false;
    out.start = positionFromJson((*range)["start"]);
    out.end = range->contains("end") ? positionFromJson((*range)["end"]) : out.start;
    out.newText = text->get<std::string>();
    return true;
}

std::vector<TextEdit> parseTextEdits(const json &edits)
{
    std::vector<TextEdit> result;
    if (edits.is_array())
        for (auto &e : edits)
        {
            TextEdit edit;
            if (parseTextEdit(e, edit))
                result.push_back(std::move(edit));
        }
    return result;
}

void applyTextEdits(TScintilla &scintilla, std::vector<TextEdit> edits, PositionEncoding enc)
{
    // Positions are converted before modifying anything, and the edits are
    // applied from the end of the document backwards, so that applying one
    // doesn't move the others.
    struct Resolved { Sci_Position start, end; size_t order; const std::string *text; };
    std::vector<Resolved> resolved;
    for (size_t i = 0; i < edits.size(); ++i)
    {
        Sci_Position start = fromLsp(scintilla, edits[i].start, enc);
        Sci_Position end = fromLsp(scintilla, edits[i].end, enc);
        if (end < start)
            std::swap(start, end);
        resolved.push_back({start, end, i, &edits[i].newText});
    }
    std::stable_sort(resolved.begin(), resolved.end(), [] (auto &a, auto &b) {
        return a.start > b.start || (a.start == b.start && a.order > b.order);
    });
    call(scintilla, SCI_BEGINUNDOACTION, 0U, 0U);
    for (auto &r : resolved)
    {
        call(scintilla, SCI_SETTARGETRANGE, r.start, r.end);
        call(scintilla, SCI_REPLACETARGET, r.text->size(), (sptr_t) r.text->c_str());
    }
    call(scintilla, SCI_ENDUNDOACTION, 0U, 0U);
}

WorkspaceEdit parseWorkspaceEdit(const json &edit)
{
    WorkspaceEdit result;
    if (!edit.is_object())
        return result;
    auto documentChanges = edit.find("documentChanges");
    if (documentChanges != edit.end() && documentChanges->is_array())
    {
        for (auto &change : *documentChanges)
        {
            if (!change.is_object())
                continue;
            if (change.contains("kind")) // 'CreateFile', 'RenameFile', 'DeleteFile'.
            {
                result.hasResourceOperations = true;
                continue;
            }
            auto doc = change.find("textDocument");
            if (doc == change.end() || !doc->is_object())
                continue;
            DocumentEdits entry;
            entry.uri = doc->value("uri", "");
            if (auto v = doc->find("version"); v != doc->end() && v->is_number_integer())
                entry.version = v->get<int>();
            if (auto edits = change.find("edits"); edits != change.end())
                entry.edits = parseTextEdits(*edits);
            if (!entry.uri.empty())
                result.documents.push_back(std::move(entry));
        }
        return result;
    }
    auto changes = edit.find("changes");
    if (changes != edit.end() && changes->is_object())
        for (auto &[uri, edits] : changes->items())
            result.documents.push_back({uri, std::nullopt, parseTextEdits(edits)});
    return result;
}

} // namespace lsp
} // namespace turbo
