#define Uses_TDrawBuffer
#define Uses_TEvent
#define Uses_TKeys
#define Uses_TText
#include <tvision/tv.h>

#include "tooltip.h"
#include <algorithm>

static constexpr std::string_view ellipsis = "…";

TooltipView::TooltipView(std::vector<TooltipLine> aLines) noexcept :
    TView(TRect(0, 0, 1, 1)),
    lines(std::move(aLines))
{
    options |= ofPreProcess;
    eventMask = evMouseDown | evKeyDown;
}

void TooltipView::setLines(std::vector<TooltipLine> aLines) noexcept
{
    lines = std::move(aLines);
    drawView();
}

TPoint TooltipView::contentSize() const noexcept
{
    int width = 0;
    for (auto &line : lines)
        width = std::max(width, (int) strwidth(line.text));
    // One column of padding at each side.
    return {width + 2, (int) lines.size()};
}

void TooltipView::place(TPoint anchor, TRect limits, bool preferAbove) noexcept
{
    TPoint want = contentSize();
    int width = std::min(want.x, limits.b.x - limits.a.x);
    int spaceBelow = limits.b.y - (anchor.y + 1);
    int spaceAbove = anchor.y - limits.a.y;
    bool above = preferAbove ? (want.y <= spaceAbove || spaceAbove >= spaceBelow)
                             : (want.y > spaceBelow && spaceAbove > spaceBelow);
    int height = std::max(1, std::min(want.y, above ? spaceAbove : spaceBelow));
    int x = std::max(limits.a.x, std::min(anchor.x, limits.b.x - width));
    int y = above ? anchor.y - height : anchor.y + 1;
    TRect r(x, y, x + width, y + height);
    locate(r);
}

void TooltipView::draw()
{
    TColorAttr normal = '\x70';
    TColorAttr highlight = normal;
    highlight.setStyle(slBold | slUnderline);
    for (int y = 0; y < size.y; ++y)
    {
        TDrawBuffer b;
        b.moveChar(0, ' ', normal, size.x);
        if (y < (int) lines.size())
        {
            auto &line = lines[y];
            TStringView text = line.text;
            ushort maxWidth = std::max(0, size.x - 2);
            b.moveStr(1, text, normal, maxWidth);
            if (line.hlStart < line.hlEnd && line.hlEnd <= line.text.size())
            {
                int col = strwidth(text.substr(0, line.hlStart));
                if (col < maxWidth)
                    b.moveStr( 1 + col, text.substr(line.hlStart, line.hlEnd - line.hlStart),
                               highlight, maxWidth - col );
            }
        }
        writeLine(0, y, size.x, 1, b);
    }
}

void TooltipView::handleEvent(TEvent &ev)
{
    TView::handleEvent(ev);
    bool close = (ev.what == evKeyDown && ev.keyDown.keyCode == kbEsc) ||
                 (ev.what == evMouseDown && mouseInView(ev.mouse.where));
    if (close)
    {
        clearEvent(ev);
        if (onClose)
            onClose();
    }
}

// Byte length of the longest prefix of 's' that fits in 'width' columns.
static size_t fittingPrefix(TStringView s, int width)
{
    size_t i = 0, w = 0;
    while (i < s.size())
    {
        size_t j = i, cw = 0;
        if (!TText::next(s, j, cw) || (int) (w + cw) > width)
            break;
        w += cw;
        i = j;
    }
    return i;
}

std::vector<TooltipLine> TooltipView::wrap(std::string_view text, int width, size_t maxLines)
{
    std::vector<TooltipLine> out;
    width = std::max(width, 8);
    bool truncated = false;
    while (!truncated)
    {
        size_t eol = text.find('\n');
        std::string_view para = text.substr(0, eol);
        do
        {
            if (out.size() == maxLines)
            {
                truncated = true;
                break;
            }
            size_t fit = fittingPrefix(para, width);
            if (fit < para.size())
            {
                // Break at the last space that keeps some text on the line.
                size_t space = para.substr(0, fit + 1).find_last_of(' ');
                if (space != std::string_view::npos && space > 0)
                    fit = space;
            }
            if (fit == 0 && !para.empty())
                fit = std::min<size_t>(para.size(), 1);
            out.push_back({std::string(para.substr(0, fit))});
            para.remove_prefix(fit);
            // A line continuation starts at the next word.
            if (!para.empty() && para.front() == ' ')
                para.remove_prefix(1);
        }
        while (!para.empty());
        if (eol == std::string_view::npos)
            break;
        text.remove_prefix(eol + 1);
    }
    if (truncated && !out.empty())
    {
        auto &last = out.back().text;
        last = std::string(TStringView(last).substr(0, fittingPrefix(last, width - 1))) + std::string(ellipsis);
    }
    return out;
}

TooltipLine TooltipView::crop(TooltipLine line, int width)
{
    width = std::max(width, 8);
    if ((int) strwidth(line.text) <= width)
        return line;
    // Drop characters from the left until the highlight is visible, then
    // cut the right side.
    size_t start = 0;
    TStringView text = line.text;
    if (line.hlEnd > line.hlStart)
        while ( start < line.hlStart &&
                (int) strwidth(text.substr(start, line.hlEnd - start)) + 1 > width )
        {
            size_t j = start, w = 0;
            TText::next(text, j, w);
            start = j;
        }
    std::string prefix = start > 0 ? std::string(ellipsis) : std::string();
    int avail = width - (int) strwidth(prefix);
    TStringView rest = text.substr(start);
    size_t fit = fittingPrefix(rest, avail);
    std::string suffix;
    if (fit < rest.size())
    {
        fit = fittingPrefix(rest, avail - 1);
        suffix = std::string(ellipsis);
    }
    TooltipLine out;
    out.text = prefix + std::string(rest.substr(0, fit)) + suffix;
    auto shift = [&] (size_t pos) {
        if (pos < start)
            return prefix.size();
        return std::min(prefix.size() + (pos - start), prefix.size() + fit);
    };
    if (line.hlEnd > line.hlStart)
    {
        out.hlStart = shift(line.hlStart);
        out.hlEnd = shift(line.hlEnd);
    }
    return out;
}
