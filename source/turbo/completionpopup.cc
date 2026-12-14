#define Uses_TDrawBuffer
#define Uses_TEvent
#define Uses_TKeys
#include <tvision/tv.h>

#include "completionpopup.h"
#include <algorithm>

CompletionPopup::CompletionPopup(std::vector<CompletionEntry> aEntries, size_t selected) noexcept :
    TView(TRect(0, 0, 1, 1))
{
    options |= ofPreProcess;
    eventMask = evMouseDown | evKeyDown;
    setEntries(std::move(aEntries), selected);
}

void CompletionPopup::setEntries(std::vector<CompletionEntry> aEntries, size_t selected) noexcept
{
    entries = std::move(aEntries);
    sel = std::min(selected, entries.empty() ? 0 : entries.size() - 1);
    top = 0;
    measure();
    select((long) sel);
    drawView();
}

void CompletionPopup::measure() noexcept
{
    kindWidth = 0;
    labelWidth = 0;
    for (auto &e : entries)
    {
        kindWidth = std::max(kindWidth, (int) strwidth(e.kind));
        labelWidth = std::max(labelWidth, (int) strwidth(e.label));
    }
    labelWidth = std::min<int>(labelWidth, 40);
}

void CompletionPopup::place(TPoint anchor, TRect limits) noexcept
{
    int detailWidth = 0;
    for (auto &e : entries)
        detailWidth = std::max(detailWidth, (int) strwidth(e.detail));
    // ' kind label  detail ' plus the scroll indicator column.
    int width = 1 + (kindWidth ? kindWidth + 1 : 0) + labelWidth + (detailWidth ? 2 + detailWidth : 0) + 2;
    width = std::min({width, (int) maxWidth, limits.b.x - limits.a.x});
    int rows = (int) std::min<size_t>(entries.size(), maxRows);
    int spaceBelow = limits.b.y - (anchor.y + 1);
    int spaceAbove = anchor.y - limits.a.y;
    bool above = rows > spaceBelow && spaceAbove > spaceBelow;
    int height = std::max(1, std::min(rows, above ? spaceAbove : spaceBelow));
    // Align the labels (not the kinds) with the anchor.
    int x = anchor.x - 1 - (kindWidth ? kindWidth + 1 : 0);
    x = std::max(limits.a.x, std::min(x, limits.b.x - width));
    int y = above ? anchor.y - height : anchor.y + 1;
    TRect r(x, y, x + width, y + height);
    locate(r);
    select((long) sel); // Keep the selection visible with the new height.
}

void CompletionPopup::select(long index) noexcept
{
    if (entries.empty())
        return;
    long n = (long) entries.size();
    // Wrap around at both ends.
    sel = (size_t) (((index % n) + n) % n);
    int rows = std::max(1, size.y);
    if (sel < top)
        top = sel;
    else if (sel >= top + rows)
        top = sel - rows + 1;
    drawView();
}

void CompletionPopup::draw()
{
    TColorAttr normal = '\x70', dim = '\x78', selNormal = '\x1F', selDim = '\x17';
    int rows = size.y;
    // Scroll indicator: a thumb in the last column when not everything fits.
    int thumbStart = -1, thumbEnd = -1;
    if ((int) entries.size() > rows && rows > 0)
    {
        thumbStart = (int) (top * rows / entries.size());
        thumbEnd = std::max(thumbStart + 1, (int) ((top + rows) * rows / entries.size()));
    }
    for (int y = 0; y < rows; ++y)
    {
        size_t i = top + y;
        bool isSel = i == sel;
        TColorAttr n = isSel ? selNormal : normal, d = isSel ? selDim : dim;
        TDrawBuffer b;
        b.moveChar(0, ' ', n, size.x);
        if (i < entries.size())
        {
            auto &e = entries[i];
            int x = 1;
            int textEnd = size.x - 1;
            if (kindWidth)
            {
                b.moveStr(x, e.kind, d, std::max(0, textEnd - x));
                x += kindWidth + 1;
            }
            if (x < textEnd)
                b.moveStr(x, e.label, n, std::min(labelWidth, textEnd - x));
            x += labelWidth + 2;
            if (!e.detail.empty() && x < textEnd)
                b.moveStr(x, e.detail, d, textEnd - x);
        }
        if (thumbStart >= 0)
            b.moveChar(size.x - 1, (thumbStart <= y && y < thumbEnd) ? '\xDB' : '\xB0', dim, 1);
        writeLine(0, y, size.x, 1, b);
    }
}

void CompletionPopup::handleEvent(TEvent &ev)
{
    TView::handleEvent(ev);
    if (ev.what == evKeyDown)
    {
        int rows = std::max(1, size.y);
        switch (ev.keyDown.keyCode)
        {
            case kbUp: select((long) sel - 1); break;
            case kbDown: select((long) sel + 1); break;
            case kbPgUp: select(std::max<long>(0, (long) sel - rows)); break;
            case kbPgDn: select(std::min<long>((long) entries.size() - 1, (long) sel + rows)); break;
            case kbEnter:
            case kbTab:
                clearEvent(ev);
                if (onAccept && !entries.empty())
                    onAccept(sel);
                return;
            case kbEsc:
                clearEvent(ev);
                if (onClose)
                    onClose();
                return;
            default:
                return; // Typing goes to the editor.
        }
        clearEvent(ev);
    }
    else if (ev.what == evMouseDown && mouseInView(ev.mouse.where))
    {
        TPoint p = makeLocal(ev.mouse.where);
        size_t i = top + p.y;
        clearEvent(ev);
        if (i < entries.size())
        {
            select((long) i);
            if ((ev.mouse.eventFlags & meDoubleClick) && onAccept)
                onAccept(sel);
        }
    }
}
