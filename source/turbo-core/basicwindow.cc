#define Uses_TApplication
#define Uses_TDialog
#define Uses_TScrollBar
#include <tvision/tv.h>

#include <turbo/basicwindow.h>
#include <turbo/basicframe.h>
#include <turbo/styles.h>
#include <iostream>

namespace turbo {

TFrame* BasicEditorWindow::initFrame(TRect bounds)
{
    return new BasicEditorFrame(bounds);
}

BasicEditorWindow::BasicEditorWindow(const TRect &bounds, Editor &aEditor, const TurboCommands &cmds) :
    TWindowInit(&initFrame),
    TWindow(bounds, nullptr, wnNoNumber),
    editor(aEditor)
{
    options |= ofTileable | ofFirstClick;
    setState(sfShadow, False);

    auto *editorView = new EditorView(TRect(1, 1, size.x - 1, size.y - 1), cmds);
    insert(editorView);

    auto *leftMargin = new LeftMarginView(leftMarginSep);
    leftMargin->options |= ofFramed;
    insert(leftMargin);

    auto *hScrollBar = new TScrollBar(TRect(18, size.y - 1, size.x - 2, size.y));
    hScrollBar->hide();
    insert(hScrollBar);

    auto *vScrollBar = new TScrollBar(TRect(size.x - 1, 1, size.x, size.y - 1));
    vScrollBar->hide();
    insert(vScrollBar);

    editor.associate(this, editorView, leftMargin, hScrollBar, vScrollBar);
}

BasicEditorWindow::~BasicEditorWindow()
{
    delete &editor;
}

void BasicEditorWindow::shutDown()
{
    editor.disassociate();
    TWindow::shutDown();
}

void BasicEditorWindow::setState(ushort aState, Boolean enable)
{
    TWindow::setState(aState, enable);
    if (aState == sfActive && editor.parent == this)
    {
        editor.hScrollBar->setState(sfVisible, enable);
        editor.vScrollBar->setState(sfVisible, enable);
    }
}

void BasicEditorWindow::dragView(TEvent& event, uchar mode, TRect& limits, TPoint minSize, TPoint maxSize)
{
    auto lastSize = size;
    editor.lockReflow([&] {
        TWindow::dragView(event, mode, limits, minSize, maxSize);
    });
    if (lastSize != size)
        editor.redraw(); // Redraw without reflow lock.
}

void BasicEditorWindow::sizeLimits(TPoint &min, TPoint &max)
{
    TView::sizeLimits(min, max);
    min = minSize;
}

TColorAttr BasicEditorWindow::mapColor(uchar index) noexcept
{
    if (0 < index && index - 1 < WindowPaletteItemCount)
        return getScheme()[index - 1];
    return errorAttr;
}

void BasicEditorWindow::handleNotification(const SCNotification &scn, Editor &editor)
{
    switch (scn.nmhdr.code)
    {
        case SCN_PAINTED:
            if (!(state & sfDragging) && frame) // It already gets drawn when resizing.
                frame->drawView(); // The frame is sensible to the cursor position and the save point state.
            break;
    }
}

#define dialogColor(i) cpAppColor[(uchar) (cpDialog[i] - 1)]

extern constexpr WindowColorScheme windowSchemeDefault =
{
    /* wndFramePassive             */ '\x07',
    /* wndFrameActive              */ '\x0F',
    /* wndFrameIcon                */ '\x0A',
    /* wndScrollBarPageArea        */ '\x30',
    /* wndScrollBarControls        */ '\x30',
    /* wndStaticText               */ '\x0F',
    /* wndLabelNormal              */ '\x07',
    /* wndLabelSelected            */ '\x0F',
    /* wndLabelShortcut            */ '\x06',
    /* wndButtonNormal             */ '\x20',
    /* wndButtonDefault            */ '\x2B',
    /* wndButtonSelected           */ '\x2F',
    /* wndButtonDisabled           */ '\x78',
    /* wndButtonShortcut           */ '\x2E',
    /* wndButtonShadow             */ '\x08',
    /* wndClusterNormal            */ '\x07',
    /* wndClusterSelected          */ '\x0F',
    /* wndClusterShortcut          */ '\x06',
    dialogColor(wndInputLineNormal         ),
    dialogColor(wndInputLineSelected       ),
    dialogColor(wndInputLineArrows         ),
    /* wndHistoryArrow             */ '\x20',
    /* wndHistorySides             */ '\x02',
    dialogColor(wndHistWinScrollBarPageArea),
    dialogColor(wndHistWinScrollBarControls),
    dialogColor(wndListViewerNormal        ),
    dialogColor(wndListViewerFocused       ),
    dialogColor(wndListViewerSelected      ),
    dialogColor(wndListViewerDivider       ),
    dialogColor(wndInfoPane                ),
    /* wndClusterDisabled          */ '\x08',
};

#undef dialogColor

#define rgb(fg, bg) TColorAttr(TColorRGB(fg), TColorRGB(bg))

// Based on Visual Studio Code's 'Light+' theme. Meant to be used along with
// 'schemeLightPlus'.
extern constexpr WindowColorScheme windowSchemeLightPlus =
{
    /* wndFramePassive             */ rgb(0x6F6F6F, 0xFFFFFF),
    /* wndFrameActive              */ rgb(0x000000, 0xFFFFFF),
    /* wndFrameIcon                */ rgb(0x007ACC, 0xFFFFFF),
    /* wndScrollBarPageArea        */ rgb(0xC1C1C1, 0xF3F3F3),
    /* wndScrollBarControls        */ rgb(0x6F6F6F, 0xF3F3F3),
    /* wndStaticText               */ rgb(0x000000, 0xF3F3F3),
    /* wndLabelNormal              */ rgb(0x333333, 0xF3F3F3),
    /* wndLabelSelected            */ rgb(0x000000, 0xF3F3F3),
    /* wndLabelShortcut            */ rgb(0x007ACC, 0xF3F3F3),
    /* wndButtonNormal             */ rgb(0x000000, 0xDDDDDD),
    /* wndButtonDefault            */ rgb(0xFFFFFF, 0x007ACC),
    /* wndButtonSelected           */ rgb(0xFFFFFF, 0x0062A3),
    /* wndButtonDisabled           */ rgb(0x9E9E9E, 0xDDDDDD),
    /* wndButtonShortcut           */ rgb(0x005FB8, 0xDDDDDD),
    /* wndButtonShadow             */ rgb(0xBFBFBF, 0xF3F3F3),
    /* wndClusterNormal            */ rgb(0x000000, 0xF3F3F3),
    /* wndClusterSelected          */ rgb(0x007ACC, 0xF3F3F3),
    /* wndClusterShortcut          */ rgb(0xAF00DB, 0xF3F3F3),
    /* wndInputLineNormal          */ rgb(0x000000, 0xFFFFFF),
    /* wndInputLineSelected        */ rgb(0x000000, 0xADD6FF),
    /* wndInputLineArrows          */ rgb(0x007ACC, 0xFFFFFF),
    /* wndHistoryArrow             */ rgb(0xFFFFFF, 0x007ACC),
    /* wndHistorySides             */ rgb(0x007ACC, 0xF3F3F3),
    /* wndHistWinScrollBarPageArea */ rgb(0xC1C1C1, 0xF3F3F3),
    /* wndHistWinScrollBarControls */ rgb(0x6F6F6F, 0xF3F3F3),
    /* wndListViewerNormal         */ rgb(0x000000, 0xFFFFFF),
    /* wndListViewerFocused        */ rgb(0xFFFFFF, 0x0060C0),
    /* wndListViewerSelected       */ rgb(0x000000, 0xE4E6F1),
    /* wndListViewerDivider        */ rgb(0xC8C8C8, 0xFFFFFF),
    /* wndInfoPane                 */ rgb(0x000000, 0xF3F3F3),
    /* wndClusterDisabled          */ rgb(0x9E9E9E, 0xF3F3F3),
};

// Based on Helix's 'emacs' theme. Meant to be used along with 'schemeEmacs'.
extern constexpr WindowColorScheme windowSchemeEmacs =
{
    /* wndFramePassive             */ rgb(0x999999, 0xFFFFFF),
    /* wndFrameActive              */ rgb(0x000000, 0xFFFFFF),
    /* wndFrameIcon                */ rgb(0x0000FF, 0xFFFFFF),
    /* wndScrollBarPageArea        */ rgb(0xBFBFBF, 0xE5E5E5),
    /* wndScrollBarControls        */ rgb(0x5C5C5C, 0xE5E5E5),
    /* wndStaticText               */ rgb(0x000000, 0xF7F7F7),
    /* wndLabelNormal              */ rgb(0x333333, 0xF7F7F7),
    /* wndLabelSelected            */ rgb(0x000000, 0xF7F7F7),
    /* wndLabelShortcut            */ rgb(0x8B0000, 0xF7F7F7),
    /* wndButtonNormal             */ rgb(0x000000, 0xBFBFBF),
    /* wndButtonDefault            */ rgb(0x000000, 0xB4EEB4),
    /* wndButtonSelected           */ rgb(0x8B0000, 0xADD8E6),
    /* wndButtonDisabled           */ rgb(0x999999, 0xE5E5E5),
    /* wndButtonShortcut           */ rgb(0x8B0000, 0xBFBFBF),
    /* wndButtonShadow             */ rgb(0xBFBFBF, 0xF7F7F7),
    /* wndClusterNormal            */ rgb(0x000000, 0xF7F7F7),
    /* wndClusterSelected          */ rgb(0x8B0000, 0xF7F7F7),
    /* wndClusterShortcut          */ rgb(0x0000FF, 0xF7F7F7),
    /* wndInputLineNormal          */ rgb(0x000000, 0xFFFFFF),
    /* wndInputLineSelected        */ rgb(0x000000, 0xEEDC82),
    /* wndInputLineArrows          */ rgb(0x0000FF, 0xFFFFFF),
    /* wndHistoryArrow             */ rgb(0x000000, 0xADD8E6),
    /* wndHistorySides             */ rgb(0x0000FF, 0xF7F7F7),
    /* wndHistWinScrollBarPageArea */ rgb(0xBFBFBF, 0xE5E5E5),
    /* wndHistWinScrollBarControls */ rgb(0x5C5C5C, 0xE5E5E5),
    /* wndListViewerNormal         */ rgb(0x000000, 0xFFF8DC),
    /* wndListViewerFocused        */ rgb(0x8B0000, 0xADD8E6),
    /* wndListViewerSelected       */ rgb(0x000000, 0xB4EEB4),
    /* wndListViewerDivider        */ rgb(0xBFBFBF, 0xFFF8DC),
    /* wndInfoPane                 */ rgb(0x000000, 0xF7F7F7),
    /* wndClusterDisabled          */ rgb(0x999999, 0xF7F7F7),
};

#undef rgb

// Based on Borland's Turbo C++ 3.0: a blue editor window, with Turbo
// Vision's gray dialogs for the search and go-to-line boxes. Meant to be
// used along with 'schemeTurboCpp'.
extern constexpr WindowColorScheme windowSchemeTurboCpp =
{
    /* wndFramePassive             */ cga::attr(0x17),
    /* wndFrameActive              */ cga::attr(0x1F),
    /* wndFrameIcon                */ cga::attr(0x1A),
    /* wndScrollBarPageArea        */ cga::attr(0x31),
    /* wndScrollBarControls        */ cga::attr(0x31),
    /* wndStaticText               */ cga::attr(0x70),
    /* wndLabelNormal              */ cga::attr(0x70),
    /* wndLabelSelected            */ cga::attr(0x7F),
    /* wndLabelShortcut            */ cga::attr(0x7E),
    /* wndButtonNormal             */ cga::attr(0x20),
    /* wndButtonDefault            */ cga::attr(0x2B),
    /* wndButtonSelected           */ cga::attr(0x2F),
    /* wndButtonDisabled           */ cga::attr(0x78),
    /* wndButtonShortcut           */ cga::attr(0x2E),
    /* wndButtonShadow             */ cga::attr(0x70),
    /* wndClusterNormal            */ cga::attr(0x30),
    /* wndClusterSelected          */ cga::attr(0x3F),
    /* wndClusterShortcut          */ cga::attr(0x3E),
    /* wndInputLineNormal          */ cga::attr(0x1F),
    /* wndInputLineSelected        */ cga::attr(0x2F),
    /* wndInputLineArrows          */ cga::attr(0x1A),
    /* wndHistoryArrow             */ cga::attr(0x20),
    /* wndHistorySides             */ cga::attr(0x72),
    /* wndHistWinScrollBarPageArea */ cga::attr(0x30),
    /* wndHistWinScrollBarControls */ cga::attr(0x30),
    /* wndListViewerNormal         */ cga::attr(0x30),
    /* wndListViewerFocused        */ cga::attr(0x2F),
    /* wndListViewerSelected       */ cga::attr(0x3E),
    /* wndListViewerDivider        */ cga::attr(0x31),
    /* wndInfoPane                 */ cga::attr(0x30),
    /* wndClusterDisabled          */ cga::attr(0x38),
};

} // namespace turbo
