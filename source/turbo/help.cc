#include "help.h"
#include <tvision/help.h>

#define Uses_TButton
#define Uses_TDialog
#define Uses_TGroup
#define Uses_TStaticText
#include <tvision/tv.h>

#include "appcmds.h"
#include <sstream>

static constexpr TStringView aboutDialogText =
    "\003Turbo"
#ifdef TURBO_VERSION_STRING
    " (build " TURBO_VERSION_STRING ")"
#endif
    "\n\n"
    "\003A text editor based on Scintilla and Turbo Vision\n\n"
    "\003https://github.com/magiblot/turbo\n\n"
    "\003Turbo C++ theme, projects and more\n"
    "\003by Alberto Fernandez";

// Since we do not need cross-references, we can easily create a THelpFile
// on-the-fly and define topics manually instead of using TVHC.

static constexpr TStringView helpParagraphs[] =
{
    "  Keyboard shortcuts ▄\n"
    " ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀",
    "This table shows Turbo's commands and their associated keyboard shortcuts, grouped as in the menus."
    "\n\n",
    "Some commands can be triggered by more than one shortcut. Some keyboard "
    "shortcuts may not be supported by the console.\n\n",
    " ┌─────────────┬────────────────────────┬────────────────────┐\n"
    " │  Category   │        Command         │     Shortcuts      │\n"
    " ╞═════════════╪════════════════════════╪════════════════════╡\n"
    " │ Application │ Focus menu             │ F10                │\n"
    " │ control     │ Open a menu            │ Alt+its letter     │\n"
    " │             │ ≡ menu (About...)      │ Alt+Space          │\n"
    " │             │ Keyboard shortcuts     │ F1                 │\n"
    " │             │ Topic search (word)    │ Ctrl+F1            │\n"
    " │             │ Exit                   │ ┬─ Ctrl+Q          │\n"
    " │             │                        │ └─ Alt+X           │\n"
    " ├─────────────┼────────────────────────┼────────────────────┤\n"
    " │ File        │ New                    │ Ctrl+N             │\n"
    " │             │ Open                   │ Ctrl+O             │\n"
    " │             │ Save                   │ Ctrl+S             │\n"
    " │             │ Rename                 │ F2                 │\n"
    " │             │ Close                  │ Ctrl+W             │\n"
    " ├─────────────┼────────────────────────┼────────────────────┤\n"
    " │ Edit        │ Undo                   │ Ctrl+Z             │\n"
    " │             │ Redo                   │ ┬─ Ctrl+Y          │\n"
    " │             │                        │ └─ Ctrl+Shift+Z    │\n"
    " │             │ Cut                    │ ┬─ Ctrl+X          │\n"
    " │             │                        │ └─ Shift+Del       │\n"
    " │             │ Copy                   │ ┬─ Ctrl+C          │\n"
    " │             │                        │ └─ Ctrl+Ins        │\n"
    " │             │ Paste                  │ ┬─ Ctrl+V          │\n"
    " │             │                        │ └─ Shift+Ins       │\n"
    " │             │ Toggle comment         │ ┬─ Ctrl+E          │\n"
    " │             │                        │ ├─ Ctrl+/          │\n"
    " │             │                        │ └─ Ctrl+_          │\n"
    " │             │ Duplicate lines up     │ Alt+Shift+Up       │\n"
    " │             │ Duplicate lines down   │ Alt+Shift+Down     │\n"
    " │             │ Move lines up          │ Alt+Up             │\n"
    " │             │ Move lines down        │ Alt+Down           │\n"
    " │             │ Indent                 │ Tab                │\n"
    " │             │ Unindent               │ Shift+Tab          │\n"
    " │             │ Select all             │ Ctrl+A             │\n"
    " │             │ Duplicate selection    │ Ctrl+D             │\n"
    " │             │ Delete current line    │ Ctrl+K             │\n"
    " │             │ Cut current line       │ Ctrl+L             │\n"
    " │             │ Word left              │ ┬─ Ctrl+Left       │\n"
    " │             │                        │ └─ Alt+Left        │\n"
    " │             │ Word right             │ ┬─ Ctrl+Right      │\n"
    " │             │                        │ └─ Alt+Right       │\n"
    " │             │ Erase word left        │ ┬─ Ctrl+Back       │\n"
    " │             │                        │ └─ Alt+Back        │\n"
    " │             │ Erase word right       │ ┬─ Ctrl+Del        │\n"
    " │             │                        │ └─ Alt+Del         │\n"
    " │             │ Scroll up one line     │ Ctrl+Up            │\n"
    " │             │ Scroll down one line   │ Ctrl+Down          │\n"
    " ├─────────────┼────────────────────────┼────────────────────┤\n"
    " │ Search      │ 'Find' panel           │ Ctrl+F             │\n"
    " │             │ 'Replace' panel        │ Ctrl+R             │\n"
    " │             │ Find next              │ F3                 │\n"
    " │             │ Find previous          │ Shift+F3           │\n"
    " │             │ 'Go To Line' panel     │ Ctrl+G             │\n"
    " │             │ Go to file (project)   │ Ctrl+P             │\n"
    " │             │ Document symbols       │ Ctrl+Shift+O       │\n"
    " │             │ Workspace symbols      │ Ctrl+T             │\n"
    " ├─────────────┼────────────────────────┼────────────────────┤\n"
    " │ Code        │ Go to definition       │ ┬─ F12             │\n"
    " │             │                        │ └─ Alt+.           │\n"
    " │             │ Go to declaration      │ Ctrl+F12           │\n"
    " │             │ Go to type definition  │ Alt+F12            │\n"
    " │             │ Find references        │ Shift+F12          │\n"
    " │             │ Go back                │ Alt+,              │\n"
    " │             │ Open included file     │ Ctrl+Enter         │\n"
    " │             │ Show hover information │ Alt+K              │\n"
    " │             │ Complete               │ ┬─ Ctrl+Space      │\n"
    " │             │                        │ └─ Alt+/           │\n"
    " │             │ Code actions           │ Alt+Enter          │\n"
    " │             │ Rename symbol          │ Shift+F2           │\n"
    " │             │ Next diagnostic        │ F4                 │\n"
    " │             │ Previous diagnostic    │ Shift+F4           │\n"
    " ├─────────────┼────────────────────────┼────────────────────┤\n"
    " │ Run         │ Run                    │ Ctrl+F9            │\n"
    " ├─────────────┼────────────────────────┼────────────────────┤\n"
    " │ Compile     │ Compile                │ Alt+F9             │\n"
    " │             │ Make                   │ F9                 │\n"
    " │             │ Next error             │ Alt+F8             │\n"
    " │             │ Previous error         │ Alt+F7             │\n"
    " ├─────────────┼────────────────────────┼────────────────────┤\n"
    " │ Options     │ Toggle line numbers    │ F8                 │\n"
    " ├─────────────┼────────────────────────┼────────────────────┤\n"
    " │ Window      │ Zoom                   │ F5                 │\n"
    " │             │ Resize/move            │ Ctrl+F5            │\n"
    " │             │ Next editor (MRU)      │ ┬─ F6              │\n"
    " │             │                        │ ├─ Ctrl+Tab        │\n"
    " │             │                        │ └─ Alt+Tab         │\n"
    " │             │ Previous editor (MRU)  │ ┬─ Shift+F6        │\n"
    " │             │                        │ ├─ Ctrl+Shift+Tab  │\n"
    " │             │                        │ └─ Alt+Shift+Tab   │\n"
    " │             │ Close window           │ Alt+F3             │\n"
    " │             │ Window list            │ Alt+0              │\n"
    " │             │ Go to window 1-9       │ Alt+1 ... Alt+9    │\n"
    " │             │ User screen            │ Alt+F5             │\n"
    " │             │ Previous editor (Tree) │ Ctrl+Shift+Up      │\n"
    " │             │ Next editor (Tree)     │ Ctrl+Shift+Down    │\n"
    " └─────────────┴────────────────────────┴────────────────────┘",
};

void TurboHelp::executeAboutDialog(TGroup &owner) noexcept
{
    TDialog *aboutBox = new TDialog(TRect(0, 0, 39, 15), "About");

    aboutBox->insert(
        new TStaticText(TRect(2, 2, 37, 11), aboutDialogText)
    );

    aboutBox->insert(
        new TButton(TRect(14, 12, 26, 14), "OK", cmOK, bfDefault)
    );

    aboutBox->options |= ofCentered;

    owner.execView(aboutBox);

    TObject::destroy(aboutBox);
}

// Use a stringbuf to store the help file contents. We use inheritance to
// ensure that the stringbuf's lifetime exceeds that of the THelpFile.
class InMemoryHelpFile : private std::stringbuf, public THelpFile
{
public:

    InMemoryHelpFile() noexcept;
};

InMemoryHelpFile::InMemoryHelpFile() noexcept :
    THelpFile(*new iopstream(this))
{
}

// Extend THelpWindow in order to handle the cmFindHelpWindow command.
class TurboHelpWindow : public THelpWindow
{
public:

    TurboHelpWindow(THelpFile &helpFile) noexcept;

    void handleEvent(TEvent &ev) override;
};

TurboHelpWindow::TurboHelpWindow(THelpFile &helpFile) noexcept :
    TWindowInit(&initFrame),
    THelpWindow(&helpFile, hcNoContext)
{
    state &= ~sfShadow;
}

void TurboHelpWindow::handleEvent(TEvent &ev)
{
    THelpWindow::handleEvent(ev);

    if (ev.what == evBroadcast && ev.message.command == cmFindHelpWindow)
        clearEvent(ev);
}

static void addParagraph(THelpTopic &topic, TStringView text, bool wrap) noexcept
{
    text = text.substr(0, USHRT_MAX);
    auto &paragraph = *new TParagraph;
    paragraph.text = newStr(text);
    paragraph.size = (ushort) text.size();
    paragraph.wrap = wrap;
    paragraph.next = nullptr;
    topic.addParagraph(&paragraph);
}

static THelpFile &createInMemoryHelpFile(THelpTopic &helpTopic) noexcept
{
    auto &helpFile = *new InMemoryHelpFile;
    helpFile.recordPositionInIndex(hcNoContext);
    helpFile.putTopic(&helpTopic);
    return helpFile;
}

// Paragraphs that start with a space are not wrapped.
static THelpFile &createInMemoryHelpFile(TSpan<const TStringView> paragraphs) noexcept
{
    auto &helpTopic = *new THelpTopic;
    for (TStringView text : paragraphs)
        addParagraph(helpTopic, text, text.size() > 0 && text[0] != ' ');
    return createInMemoryHelpFile(helpTopic);
}

// Resizes 'helpWindow' so that it fits into 'owner' and, if possible, it is
// wide enough for its contents.
static void fitHelpWindow(THelpWindow &helpWindow, TGroup &owner) noexcept
{
    THelpViewer *helpViewer = (THelpViewer *) helpWindow.first();
    THelpTopic *topic = helpViewer->topic;
    int topicWidth = max(helpViewer->size.x, topic->longestLineWidth());
    int marginWidth = helpWindow.size.x - helpViewer->size.x;
    int windowWidth = topicWidth + marginWidth;
    TRect bounds = owner.getExtent();
    bounds.b.x = min(bounds.b.x, windowWidth);
    // THelpWindow has 'ofCentered' set, so it will be centered automatically.
    helpWindow.changeBounds(bounds);
}

// The window of 'TurboHelp::showTopic'. There is at most one.
class TopicHelpWindow : public THelpWindow
{
public:

    static TopicHelpWindow *current;

    TopicHelpWindow(THelpFile &helpFile, const std::string &aTitle) noexcept :
        TWindowInit(&initFrame),
        THelpWindow(&helpFile, hcNoContext)
    {
        state &= ~sfShadow;
        delete[] (char *) title;
        title = newStr(aTitle);
        current = this;
    }

    void shutDown() override
    {
        if (current == this)
            current = nullptr;
        THelpWindow::shutDown();
    }
};

TopicHelpWindow *TopicHelpWindow::current = nullptr;

void TurboHelp::showTopic( TGroup &owner, const std::string &title,
                           const std::vector<Paragraph> &paragraphs ) noexcept
{
    if (TopicHelpWindow::current)
        TopicHelpWindow::current->close();
    auto &helpTopic = *new THelpTopic;
    for (auto &p : paragraphs)
        addParagraph(helpTopic, p.text, p.wrap);
    auto *helpWindow = new TopicHelpWindow(createInMemoryHelpFile(helpTopic), title);
    fitHelpWindow(*helpWindow, owner);
    owner.insert(helpWindow);
    helpWindow->focus();
}

void TurboHelp::showOrFocusHelpWindow(TGroup &owner) noexcept
{
    auto *helpWindow =
        (TurboHelpWindow *) message(&owner, evBroadcast, cmFindHelpWindow, nullptr);

    if (helpWindow == 0)
    {
        THelpFile &helpFile = createInMemoryHelpFile(helpParagraphs);
        helpWindow = new TurboHelpWindow(helpFile);
        fitHelpWindow(*helpWindow, owner);

        owner.insert(helpWindow);
    }

    helpWindow->focus();
}
