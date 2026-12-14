#ifndef TURBO_TOOLTIP_H
#define TURBO_TOOLTIP_H

#define Uses_TView
#define Uses_TRect
#include <tvision/tv.h>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

struct TooltipLine
{
    std::string text;
    // Byte range of 'text' to be highlighted. Empty if none.
    size_t hlStart {0}, hlEnd {0};
};

// A frameless popup with a few lines of text, shown next to a position in
// an editor (e.g. hover information).
//
// It is not selectable, so the focus stays in the editor. It is inserted with
// 'ofPreProcess' so that it sees key presses before the editor: Esc, or a
// click on it, invoke 'onClose', which is expected to remove it.
class TooltipView : public TView
{
public:

    std::function<void ()> onClose;

    TooltipView(std::vector<TooltipLine> lines) noexcept;

    void setLines(std::vector<TooltipLine> lines) noexcept;
    // Places the tooltip next to 'anchor', within 'limits' (both in the
    // owner's coordinates): below the anchor, or above it if 'preferAbove'
    // or if it doesn't fit below. Shrinks it if necessary.
    void place(TPoint anchor, TRect limits, bool preferAbove) noexcept;

    void draw() override;
    void handleEvent(TEvent &ev) override;

    // Splits 'text' into lines of at most 'width' columns, breaking at spaces
    // when possible. If there are more than 'maxLines', the last one ends
    // with an ellipsis.
    static std::vector<TooltipLine> wrap(std::string_view text, int width, size_t maxLines);

    // A single line that is cropped, if it is wider than 'width', so that its
    // highlighted range is visible.
    static TooltipLine crop(TooltipLine line, int width);

private:

    std::vector<TooltipLine> lines;

    TPoint contentSize() const noexcept;
};

#endif // TURBO_TOOLTIP_H
