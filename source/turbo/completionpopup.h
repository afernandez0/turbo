#ifndef TURBO_COMPLETIONPOPUP_H
#define TURBO_COMPLETIONPOPUP_H

#define Uses_TView
#define Uses_TRect
#include <tvision/tv.h>

#include <functional>
#include <string>
#include <vector>

struct CompletionEntry
{
    std::string kind; // E.g. "fn".
    std::string label;
    std::string detail; // E.g. a type or signature. May be empty.
};

// A list of completion candidates shown below (or above) the word being
// typed.
//
// Like 'TooltipView', it is not selectable and is inserted with
// 'ofPreProcess', so the editor keeps the focus: the popup only takes the
// keys it uses (Up, Down, PgUp, PgDn, Enter, Tab and Esc) and lets the rest
// through, so that typing goes on normally.
class CompletionPopup : public TView
{
public:

    enum { maxRows = 10, maxWidth = 72 };

    std::function<void (size_t index)> onAccept;
    std::function<void ()> onClose;

    CompletionPopup(std::vector<CompletionEntry> entries, size_t selected) noexcept;

    void setEntries(std::vector<CompletionEntry> entries, size_t selected) noexcept;
    size_t selected() const noexcept { return sel; }
    // Places the popup below 'anchor' or, if it doesn't fit, above it,
    // within 'limits' (both in the owner's coordinates).
    void place(TPoint anchor, TRect limits) noexcept;

    void draw() override;
    void handleEvent(TEvent &ev) override;

private:

    std::vector<CompletionEntry> entries;
    size_t sel {0}, top {0};
    int kindWidth {0}, labelWidth {0};

    void measure() noexcept;
    void select(long index) noexcept;
};

#endif // TURBO_COMPLETIONPOPUP_H
