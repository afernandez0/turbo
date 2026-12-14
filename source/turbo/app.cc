#define Uses_TApplication
#define Uses_TDeskTop
#define Uses_TKeys
#define Uses_TMenuBar
#define Uses_TMenuItem
#define Uses_TStatusDef
#define Uses_TStatusItem
#define Uses_TStatusLine
#define Uses_TSubMenu
#define Uses_TWindow
#define Uses_TFrame
#define Uses_TFileDialog
#define Uses_TIndicator
#define Uses_TStaticText
#define Uses_TParamText
#define Uses_TScreen
#define Uses_TButton
#define Uses_MsgBox
#define Uses_TChDirDialog
#define Uses_TText
#define Uses_TMenu
#include <tvision/tv.h>

#include "app.h"
#include "help.h"
#include "apputils.h"
#include "editwindow.h"
#include "widgets.h"
#include "listviews.h"
#include "doctree.h"
#include <turbo/fileeditor.h>
#include <turbo/tpath.h>
#include <turbo/cmds.h>
#include <turbo/includes.h>
#include "themes.h"
#include "projectfolder.h"
#include "terminal.h"
#include "session.h"
#include "settings.h"
#include "compiler.h"
#include "project.h"
#include "filefinder.h"
#include "keywordhelp.h"
#include "environment.h"
#include "tooltip.h"
#include <turbo/lsp/process.h>
#include <algorithm>
#include <unistd.h>
#include <termios.h>
#include <sys/wait.h>

using namespace Scintilla;

// File > Open Recent, set by 'initMenuBar' (which is static).
static TMenuItem *initRecentMenuItem = nullptr;
static TMenuItem *initRecentProjectMenuItem = nullptr;

// Set once 'TurboApp' is fully constructed. The status line gets drawn
// before that, while 'TProgram::application' is already set.
static TurboApp *readyApp = nullptr;

const turbo::TurboCommands TurboApp::cmds =
{
    cmSelUppercase,
    cmSelLowercase,
    cmSelCapitalize,
    cmSelSortLines,
};

TurboApp::TurboApp(int argc, const char *argv[]) noexcept :
    TProgInit( &TurboApp::initStatusLine,
               &TurboApp::initMenuBar,
               &TApplication::initDeskTop
             ),
    argc(argc),
    argv(argv),
    theme(&loadTheme())
{
    {
        // Problems in the file are reported when the language servers'
        // settings are loaded.
        std::vector<std::string> warnings;
        TurboEditor::defaults = Settings::load(warnings).editor;
    }
    if (theme->cursorColor)
        setTerminalCursorColor(theme->cursorColor);
    TCommandSet ts;
    ts += cmSave;
    ts += cmSaveAs;
    ts += cmRename;
    ts += cmToggleWrap;
    ts += cmToggleLineNums;
    ts += cmFind;
    ts += cmReplace;
    ts += cmGoToLine;
    ts += cmSearchAgain;
    ts += cmSearchPrev;
    ts += cmToggleIndent;
    ts += cmCloseEditor;
    ts += cmSelUppercase;
    ts += cmSelLowercase;
    ts += cmSelCapitalize;
    ts += cmSelSortLines;
    ts += cmSelDuplicateUp;
    ts += cmSelDuplicateDown;
    ts += cmToggleComment;
    ts += cmNextDiagnostic;
    ts += cmPrevDiagnostic;
    ts += cmShowDiagnostics;
    ts += cmLspRestart;
    ts += cmGoToDefinition;
    ts += cmGoToDeclaration;
    ts += cmGoToTypeDefinition;
    ts += cmFindReferences;
    ts += cmGoBack;
    ts += cmDocumentSymbols;
    ts += cmWorkspaceSymbols;
    ts += cmShowHover;
    ts += cmSignatureHelp;
    ts += cmShowCompletion;
    ts += cmFormatDocument;
    ts += cmRenameSymbol;
    ts += cmCodeActions;
    ts += cmOpenInclude;
    ts += cmUndo;
    ts += cmRedo;
    ts += cmCut;
    ts += cmCopy;
    ts += cmPaste;
    disableCommands(ts);

    lsp.onStatusChanged = [] {
        if (TProgram::statusLine)
            TProgram::statusLine->drawView();
    };
    lsp.openFile = [this] (const std::string &path) {
        return openOrFocus(path);
    };
    readyApp = this;

    // File > Open Recent, Open Recent Project, Close Project.
    {
        TCommandSet disabled;
        disabled += cmNoRecentFiles;
        disabled += cmNoRecentProjects;
        disabled += cmCloseProject; // Until a project is opened.
        disabled += cmGoToFile;
        disabled += cmProjectSettings;
        disableCommands(disabled);
        recentMenuItem = initRecentMenuItem;
        recentProjectMenuItem = initRecentProjectMenuItem;
        recentFiles.load();
        recentProjects.load();
        updateRecentMenu();
    }

    // Actions that only make sense when there is at least one editor.
    editorCmds += cmEditorNext;
    editorCmds += cmSaveAll;
    editorCmds += cmTile;
    editorCmds += cmCascade;
    editorCmds += cmWindowList;
    editorCmds += cmTopicSearch;
    editorCmds += cmEditorPrev;
    editorCmds += cmTreeNext;
    editorCmds += cmTreePrev;
    editorCmds += cmCloseAll;
    editorCmds += cmCloseEditor;
    disableCommands(editorCmds);

    // Create the clock view.
    TRect r = getExtent();
    r.a.x = r.b.x - 9;
    r.b.y = r.a.y + 1;
    clock = new TClockView(r);
    clock->growMode = gfGrowLoX | gfGrowHiX;
    insert(clock);

    // Create the document tree view
    {
        TRect r = deskTop->getExtent();
        // Try to make it between 22 and 30 columns wide, and try to leave
        // at least 82 empty columns on screen (so that an editor view is
        // at least ~80 columns by default).
        if (r.b.x > 22)
            r.a.x = r.b.x - min(max(r.b.x - 82, 22), 30);
        docTree = new DocumentTreeWindow(r, &docTree);
        docTree->flags &= ~wfZoom;
        // The grow mode assumes it's placed on the right side of the screen.
        // Greater flexibility would require some trick or a dedicated class
        // for side views.
        docTree->growMode = gfGrowLoX | gfGrowHiX | gfGrowHiY;
        docTree->setState(sfShadow, False);
        deskTop->insert(docTree);
        // Show by default only on large terminals.
        if (deskTop->size.x - docTree->size.x < 82)
            docTree->hide();
    }
}

TMenuBar *TurboApp::initMenuBar(TRect r)
// Laid out like Turbo C++'s, plus Code for the language server features.
{
    r.b.y = r.a.y+1;
    return new TMenuBar( r,
        *new TSubMenu( "~\u2261~", kbAltSpace, hcNoContext ) +
            *new TMenuItem( "~A~bout...", cmAbout, kbNoKey, hcNoContext ) +
            *new TMenuItem( "~R~epaint", cmRepaint, kbNoKey, hcNoContext ) +
        *new TSubMenu( "~F~ile", kbAltF, hcNoContext ) +
            *new TMenuItem( "~N~ew", cmNew, kbCtrlN, hcNoContext, "Ctrl-N" ) +
            *new TMenuItem( "~O~pen", cmOpen, kbCtrlO, hcNoContext, "Ctrl-O" ) +
            // Filled by 'updateRecentMenu'.
            *(initRecentMenuItem = new TMenuItem( "Open R~e~cent", kbNoKey,
                new TMenu(*new TMenuItem("No recent files", cmNoRecentFiles, kbNoKey)), hcNoContext )) +
            newLine() +
            *new TMenuItem( "~S~ave", cmSave, kbCtrlS, hcNoContext, "Ctrl-S" ) +
            *new TMenuItem( "S~a~ve As...", cmSaveAs, kbNoKey, hcNoContext ) +
            *new TMenuItem( "Save A~l~l", cmSaveAll, kbNoKey, hcNoContext ) +
            *new TMenuItem( "~R~ename...", cmRename, kbF2, hcNoContext, "F2" ) +
            newLine() +
            *new TMenuItem( "~C~lose", cmCloseEditor, kbCtrlW, hcNoContext, "Ctrl-W" ) +
            *new TMenuItem( "Close All", cmCloseAll, kbNoKey, hcNoContext ) +
            newLine() +
            *new TMenuItem( "S~u~spend", cmDosShell, kbNoKey, hcNoContext ) +
            *new TMenuItem( "E~x~it", cmQuit, kbCtrlQ, hcNoContext, "Ctrl-Q" ) +
        *new TSubMenu( "~E~dit", kbAltE ) +
            *new TMenuItem( "~U~ndo", cmUndo, kbCtrlZ, hcNoContext, "Ctrl-Z" ) +
            *new TMenuItem( "Re~d~o", cmRedo, kbCtrlY, hcNoContext, "Ctrl-Y" ) +
            newLine() +
            *new TMenuItem( "Cu~t~", cmCut, kbCtrlX, hcNoContext, "Ctrl-X" ) +
            *new TMenuItem( "~C~opy", cmCopy, kbCtrlC, hcNoContext, "Ctrl-C" ) +
            *new TMenuItem( "~P~aste", cmPaste, kbCtrlV, hcNoContext, "Ctrl-V" ) +
            newLine() +
            *new TMenuItem( "Toggle Co~m~ment", cmToggleComment, kbCtrlE, hcNoContext, "Ctrl-E" ) +
            newLine() +
            *new TMenuItem( "Upp~e~rcase", cmSelUppercase, kbNoKey, hcNoContext ) +
            *new TMenuItem( "~L~owercase", cmSelLowercase, kbNoKey, hcNoContext ) +
            *new TMenuItem( "Capitali~z~e", cmSelCapitalize, kbNoKey, hcNoContext ) +
            newLine() +
            *new TMenuItem( "~S~ort Lines", cmSelSortLines, kbNoKey, hcNoContext ) +
            *new TMenuItem( "Dupl~i~cate Lines Up", cmSelDuplicateUp, TKey(kbUp, kbShift | kbAltShift), hcNoContext, "Alt-Shift-Up" ) +
            *new TMenuItem( "Duplicate Lines Do~w~n", cmSelDuplicateDown, TKey(kbDown, kbShift | kbAltShift), hcNoContext, "Alt-Shift-Down" ) +
        *new TSubMenu( "~S~earch", kbAltS ) +
            *new TMenuItem( "~F~ind...", cmFind, kbCtrlF, hcNoContext, "Ctrl-F" ) +
            *new TMenuItem( "~R~eplace...",cmReplace, kbCtrlR, hcNoContext, "Ctrl-R" ) +
            *new TMenuItem( "Find ~N~ext", cmSearchAgain, kbF3, hcNoContext, "F3" ) +
            *new TMenuItem( "Find ~P~revious", cmSearchPrev, kbShiftF3, hcNoContext, "Shift-F3" ) +
            newLine() +
            *new TMenuItem( "~G~o to Line...", cmGoToLine, kbCtrlG, hcNoContext, "Ctrl-G" ) +
            *new TMenuItem( "Go to F~i~le...", cmGoToFile, kbCtrlP, hcNoContext, "Ctrl-P" ) +
            newLine() +
            // Only terminals with extended keyboard support (e.g. XTerm's
            // 'modifyOtherKeys', kitty) tell Ctrl+Shift+O from Ctrl+O.
            *new TMenuItem( "Document ~S~ymbols...", cmDocumentSymbols, TKey('O', kbShift | kbCtrlShift), hcNoContext, "Ctrl-Shift-O" ) +
            *new TMenuItem( "~W~orkspace Symbols...", cmWorkspaceSymbols, kbCtrlT, hcNoContext, "Ctrl-T" ) +
        *new TSubMenu( "Co~d~e", kbAltD ) +
            *new TMenuItem( "Go to ~D~efinition", cmGoToDefinition, kbF12, hcNoContext, "F12" ) +
            *new TMenuItem( "Go to D~e~claration", cmGoToDeclaration, kbCtrlF12, hcNoContext, "Ctrl-F12" ) +
            *new TMenuItem( "Go to ~T~ype Definition", cmGoToTypeDefinition, kbAltF12, hcNoContext, "Alt-F12" ) +
            *new TMenuItem( "Find ~R~eferences", cmFindReferences, kbShiftF12, hcNoContext, "Shift-F12" ) +
            newLine() +
            *new TMenuItem( "Go ~B~ack", cmGoBack, TKey(',', kbAltShift), hcNoContext, "Alt-," ) +
            // Only terminals with extended keyboard support (e.g. XTerm's
            // 'modifyOtherKeys', kitty) tell Ctrl+Enter from Enter.
            *new TMenuItem( "Open Included File", cmOpenInclude, kbCtrlEnter, hcNoContext, "Ctrl-Enter" ) +
            newLine() +
            *new TMenuItem( "Show ~H~over Information", cmShowHover, kbAltK, hcNoContext, "Alt-K" ) +
            *new TMenuItem( "Signat~u~re Help", cmSignatureHelp, kbNoKey, hcNoContext ) +
            // Terminals send Ctrl+Space as NUL, which Turbo Vision reads as Ctrl+@.
            *new TMenuItem( "~C~omplete", cmShowCompletion, TKey('@', kbCtrlShift), hcNoContext, "Ctrl-Space" ) +
            newLine() +
            *new TMenuItem( "Code Acti~o~ns...", cmCodeActions, kbAltEnter, hcNoContext, "Alt-Enter" ) +
            *new TMenuItem( "Rena~m~e Symbol...", cmRenameSymbol, kbShiftF2, hcNoContext, "Shift-F2" ) +
            *new TMenuItem( "~F~ormat Document/Selection", cmFormatDocument, kbNoKey, hcNoContext ) +
            newLine() +
            *new TMenuItem( "~N~ext Diagnostic", cmNextDiagnostic, kbF4, hcNoContext, "F4" ) +
            *new TMenuItem( "~P~revious Diagnostic", cmPrevDiagnostic, kbShiftF4, hcNoContext, "Shift-F4" ) +
            *new TMenuItem( "D~i~agnostics...", cmShowDiagnostics, kbNoKey, hcNoContext ) +
            newLine() +
            *new TMenuItem( "Rest~a~rt Language Server", cmLspRestart, kbNoKey, hcNoContext ) +
            *new TMenuItem( "Language Server ~L~og...", cmLspLog, kbNoKey, hcNoContext ) +
        *new TSubMenu( "~R~un", kbAltR ) +
            *new TMenuItem( "~R~un", cmRun, kbCtrlF9, hcNoContext, "Ctrl-F9" ) +
            *new TMenuItem( "~A~rguments...", cmRunArguments, kbNoKey, hcNoContext ) +
        *new TSubMenu( "~C~ompile", kbAltC ) +
            *new TMenuItem( "~C~ompile", cmCompile, kbAltF9, hcNoContext, "Alt-F9" ) +
            *new TMenuItem( "~M~ake", cmMake, kbF9, hcNoContext, "F9" ) +
            newLine() +
            *new TMenuItem( "~N~ext Error", cmNextError, kbAltF8, hcNoContext, "Alt-F8" ) +
            *new TMenuItem( "~P~revious Error", cmPrevError, kbAltF7, hcNoContext, "Alt-F7" ) +
        *new TSubMenu( "~P~roject", kbAltP ) +
            *new TMenuItem( "~N~ew Project...", cmNewProject, kbNoKey, hcNoContext ) +
            *new TMenuItem( "~O~pen Project...", cmOpenProject, kbNoKey, hcNoContext ) +
            // Filled by 'updateRecentMenu'.
            *(initRecentProjectMenuItem = new TMenuItem( "Open ~R~ecent Project", kbNoKey,
                new TMenu(*new TMenuItem("No recent projects", cmNoRecentProjects, kbNoKey)), hcNoContext )) +
            *new TMenuItem( "~C~lose Project", cmCloseProject, kbNoKey, hcNoContext ) +
            newLine() +
            *new TMenuItem( "~S~ettings", cmProjectSettings, kbNoKey, hcNoContext ) +
        *new TSubMenu( "~O~ptions", kbAltO ) +
            *new TMenuItem( "Toggle Line ~N~umbers", cmToggleLineNums, kbF8, hcNoContext, "F8" ) +
            *new TMenuItem( "Toggle Line ~W~rapping", cmToggleWrap, kbNoKey, hcNoContext ) +
            *new TMenuItem( "Toggle Auto ~I~ndent", cmToggleIndent, kbNoKey, hcNoContext ) +
            *new TMenuItem( "Toggle Document ~T~ree View", cmToggleTree, kbNoKey, hcNoContext ) +
            newLine() +
            *new TMenuItem( "~E~nvironment...", cmEnvironment, kbNoKey, hcNoContext ) +
        *new TSubMenu( "~W~indow", kbAltW ) +
            *new TMenuItem( "~Z~oom", cmZoom, kbF5, hcNoContext, "F5" ) +
            *new TMenuItem( "~R~esize/move",cmResize, kbCtrlF5, hcNoContext, "Ctrl-F5" ) +
            *new TMenuItem( "~T~ile", cmTile, kbNoKey, hcNoContext ) +
            *new TMenuItem( "C~a~scade", cmCascade, kbNoKey, hcNoContext ) +
            newLine() +
            *new TMenuItem( "~N~ext", cmEditorNext, kbF6, hcNoContext, "F6" ) +
            *new TMenuItem( "~P~revious", cmEditorPrev, kbShiftF6, hcNoContext, "Shift-F6" ) +
            *new TMenuItem( "~C~lose", cmClose, kbAltF3, hcNoContext, "Alt-F3" ) +
            *new TMenuItem( "~L~ist...", cmWindowList, kbAlt0, hcNoContext, "Alt-0" ) +
            *new TMenuItem( "~U~ser Screen", cmUserScreen, kbAltF5, hcNoContext, "Alt-F5" ) +
            *new TMenuItem( "Previous (in tree)", cmTreePrev, TKey(kbUp, kbShift | kbCtrlShift), hcNoContext, "Ctrl-Shift-Up" ) +
            *new TMenuItem( "Next (in tree)", cmTreeNext, TKey(kbDown, kbShift | kbCtrlShift), hcNoContext, "Ctrl-Shift-Down" ) +
            newLine() +
            *new TMenuItem( "Open T~e~rminal", cmOpenTerminal, kbNoKey, hcNoContext ) +
        *new TSubMenu( "~H~elp", kbAltH ) +
            *new TMenuItem( "~K~eyboard shortcuts", cmHelp, kbF1, hcNoContext, "F1" ) +
            *new TMenuItem( "~T~opic Search", cmTopicSearch, kbCtrlF1, hcNoContext, "Ctrl-F1" )
            );
}

// Shows the language server status of the current editor after the items.
class TurboStatusLine : public TStatusLine
{
public:

    using TStatusLine::TStatusLine;

    const char *hint(ushort) override
    {
        auto *app = readyApp;
        auto *w = app ? app->currentEditor() : nullptr;
        return w ? app->lsp.statusText(*w) : "";
    }
};

TStatusLine *TurboApp::initStatusLine( TRect r )
{
    r.a.y = r.b.y-1;
    return new TurboStatusLine( r,
        *new TStatusDef( 0, 0xFFFF ) +
            *new TStatusItem( 0, kbAltX, cmQuit ) +
            *new TStatusItem( "~Ctrl-N~ New", kbNoKey, cmNew ) +
            *new TStatusItem( "~Ctrl-O~ Open", kbNoKey, cmOpen ) +
            *new TStatusItem( "~Ctrl-S~ Save", kbNoKey, cmSave ) +
            *new TStatusItem( "~F6~ Next", kbF6, cmEditorNext ) +
            *new TStatusItem( "~F10~ Menu", kbF10, cmMenu ) +
            *new TStatusItem( 0, TKey(kbCtrlZ, kbShift), cmRedo ) +
            *new TStatusItem( 0, kbCtrlX, cmCut ) +
            *new TStatusItem( 0, kbCtrlC, cmCopy ) +
            *new TStatusItem( 0, kbCtrlV, cmPaste ) +
            *new TStatusItem( 0, kbShiftDel, cmCut ) +
            *new TStatusItem( 0, kbCtrlIns, cmCopy ) +
            *new TStatusItem( 0, kbShiftIns, cmPaste ) +
            *new TStatusItem( 0, kbCtrlTab, cmEditorNext ) +
            *new TStatusItem( 0, kbAltTab, cmEditorNext ) +
            *new TStatusItem( 0, kbShiftF6, cmEditorPrev ) +
            *new TStatusItem( 0, TKey(kbCtrlTab, kbShift), cmEditorPrev ) +
            *new TStatusItem( 0, TKey(kbAltTab, kbShift), cmEditorPrev ) +
            *new TStatusItem( 0, TKey('/', kbCtrlShift), cmToggleComment ) +
            *new TStatusItem( 0, TKey('_', kbCtrlShift), cmToggleComment ) +
            *new TStatusItem( 0, TKey('/', kbAltShift), cmShowCompletion ) +
            *new TStatusItem( 0, TKey('.', kbAltShift), cmGoToDefinition ) +
            *new TStatusItem( 0, kbF5, cmZoom ) +
            *new TStatusItem( 0, kbCtrlF5, cmResize )
            );
}

void TurboApp::suspend()
// The terminal gets its own cursor color back while Turbo is away.
{
    if (theme && theme->cursorColor)
        setTerminalCursorColor(nullptr);
    TApplication::suspend();
}

void TurboApp::resume()
{
    TApplication::resume();
    if (theme && theme->cursorColor)
        setTerminalCursorColor(theme->cursorColor);
}

void TurboApp::shutDown()
{
    if (theme && theme->cursorColor)
        setTerminalCursorColor(nullptr);
    // The editors are still there: quitting asks them to save, but doesn't
    // close them.
    std::vector<std::string> files;
    MRUlist.forEach([&] (auto *w) {
        if (!w->filePath().empty())
            files.push_back(w->filePath());
    });
    session::save(files);
    readyApp = nullptr;
    lsp.shutdown();
    docTree = nullptr;
    projectFolder = nullptr;
    terminal = nullptr;
    compiler = nullptr;
    clock = nullptr;
    TApplication::shutDown();
}

void TurboApp::idle()
{
    TApplication::idle();
    if (clock)
        clock->update();
#ifdef TURBO_HAVE_TERMINAL
    if (terminal)
    {
        message(this, evBroadcast, cmCheckTerminalUpdates, nullptr);
        // The window goes away with the shell.
        if (terminal && terminal->disconnected())
            terminal->close();
    }
#endif
    if (compiler)
        compiler->idle();
    lsp.idle();
}

void TurboApp::getEvent(TEvent &event)
{
    if (!argsParsed) {
        argsParsed = true;
        parseArgs();
    }
    TApplication::getEvent(event);
}

void TurboApp::handleEvent(TEvent &event)
{
    TApplication::handleEvent(event);
    bool handled = false;
    if (event.what == evCommand) {
        handled = true;
        switch (event.message.command) {
            case cmNew: fileNew(); break;
            case cmOpen: fileOpen(); break;
            case cmEditorNext:
            case cmEditorPrev:
                showEditorList(&event);
                break;
            case cmWindowList: showEditorList(nullptr, "Window List"); break;
            case cmCloseAll: closeAll(); break;
            case cmSaveAll: saveAll(); break;
            case cmToggleTree: toggleTreeView(); break;
            case cmNewProject: newProject(); break;
            case cmOpenProject: openProject(); break;
            case cmCloseProject: closeProject(); break;
            case cmGoToFile: goToFile(); break;
            case cmProjectSettings: editProjectSettings(); break;
            case cmOpenTerminal: openTerminal(); break;
            case cmCompile: compile(); break;
            case cmMake: make(); break;
            case cmRun: buildAndRun(); break;
            case cmRunProgram: runProgram(); break;
            case cmRunArguments: editRunArguments(); break;
            case cmUserScreen: showUserScreen(); break;
            case cmTopicSearch: topicSearch(); break;
            case cmRepaint:
                // Forgets what is on screen, so that all of it is drawn again.
                TScreen::clearScreen();
                redraw();
                break;
            case cmNextError: goToError(true); break;
            case cmPrevError: goToError(false); break;
            case cmEnvironment: editEnvironment(); break;
            case cmNextDiagnostic:
            case cmPrevDiagnostic:
                if (auto *w = currentEditor())
                    lsp.goToDiagnostic(*w, event.message.command == cmNextDiagnostic);
                break;
            case cmShowDiagnostics:
                if (auto *w = currentEditor())
                    lsp.showDiagnostics(*w, *deskTop);
                break;
            case cmLspRestart:
                if (auto *w = currentEditor())
                    lsp.restartServer(*w);
                break;
            case cmLspLog:
                lsp.showLog(*deskTop);
                break;
            case cmGoToDefinition:
            case cmGoToDeclaration:
            case cmGoToTypeDefinition:
                if (auto *w = currentEditor())
                    lsp.goToLocation( *w,
                        event.message.command == cmGoToDefinition ? LspManager::LocationKind::Definition :
                        event.message.command == cmGoToDeclaration ? LspManager::LocationKind::Declaration :
                                                                     LspManager::LocationKind::TypeDefinition );
                break;
            case cmFindReferences:
                if (auto *w = currentEditor())
                    lsp.findReferences(*w);
                break;
            case cmDocumentSymbols:
                if (auto *w = currentEditor())
                    lsp.showDocumentSymbols(*w);
                break;
            case cmWorkspaceSymbols:
                if (auto *w = currentEditor())
                    lsp.showWorkspaceSymbols(*w);
                break;
            case cmGoBack:
                lsp.goBack(currentEditor());
                break;
            case cmShowHover:
                if (auto *w = currentEditor())
                    lsp.showHover(*w);
                break;
            case cmSignatureHelp:
                if (auto *w = currentEditor())
                    lsp.showSignatureHelp(*w);
                break;
            case cmShowCompletion:
                if (auto *w = currentEditor())
                    lsp.showCompletion(*w);
                break;
            case cmFormatDocument:
                if (auto *w = currentEditor())
                    lsp.formatDocument(*w);
                break;
            case cmRenameSymbol:
                if (auto *w = currentEditor())
                    lsp.renameSymbol(*w);
                break;
            case cmCodeActions:
                if (auto *w = currentEditor())
                    lsp.showCodeActions(*w);
                break;
            case cmOpenInclude:
                if (auto *w = currentEditor())
                    openInclude(*w);
                break;
            case cmTreeNext:
                if (docTree)
                    docTree->tree->focusNext();
                break;
            case cmTreePrev:
                if (docTree)
                    docTree->tree->focusPrev();
                break;
            case cmAbout:
                TurboHelp::executeAboutDialog(*deskTop);
                break;
            case cmHelp:
                TurboHelp::showOrFocusHelpWindow(*deskTop);
                break;
            default:
                if (cmOpenRecent1 <= event.message.command && event.message.command <= cmOpenRecentLast)
                    openRecent(event.message.command - cmOpenRecent1);
                else if (cmOpenRecentProject1 <= event.message.command && event.message.command <= cmOpenRecentProjectLast)
                    openRecentProject(event.message.command - cmOpenRecentProject1);
                else
                    handled = false;
                break;
        }
    }
    if (handled)
        clearEvent(event);
}

void TurboApp::parseArgs()
{
    // '-p <dir>' opens a project. Otherwise, the project that contains the
    // current directory is opened, if any.
    char cwd[MAXPATH] = {};
    if (!getcwd(cwd, sizeof(cwd)))
        cwd[0] = '\0';
    std::string projectDir;
    for (int i = 1; i + 1 < argc; ++i)
        if (strcmp(argv[i], "-p") == 0)
            projectDir = project::normalize(argv[++i]);
    if (projectDir.empty() && cwd[0])
        projectDir = project::find(cwd);
    if (!projectDir.empty())
        showProject(projectDir);
    // Before opening any file, so that they don't need to wait for their
    // language server. Opening a project starts them in it.
    if (projectRoot.empty() && cwd[0])
        lsp.startServers(cwd);
    if (argc && argv) {
        auto *w = new TWindow(TRect(15, 8, 65, 19), "Please Wait...", wnNoNumber);
        w->flags = 0;
        w->options |= ofCentered;
        w->palette = wpGrayWindow;
        w->insert( new TStaticText(TRect(2, 2, 48, 3), "Opening file:"));
        auto *current = new TParamText(TRect(2, 3, 48, 9));
        w->insert(current);
        insert(w);
        auto open = [&] (const char *path) {
            current->setText("%s", path);
            TScreen::flushScreen();
            openOrFocus(path);
        };
        // '-l': reopen the files of the last session.
        if (std::find_if(argv + 1, argv + argc, [] (auto *arg) { return strcmp(arg, "-l") == 0; }) != argv + argc)
        {
            // Backwards, so that the focus and the MRU order are restored.
            auto files = session::load();
            for (auto it = files.rbegin(); it != files.rend(); ++it)
                if (TPath::exists(it->c_str()))
                    open(it->c_str());
        }
        for (int i = 1; i < argc; ++i)
            if (strcmp(argv[i], "-p") == 0)
                ++i;
            else if (strcmp(argv[i], "-l") != 0)
                open(argv[i]);
        remove(w);
        TObject::destroy(w);
    }
}

void TurboApp::fileNew()
{
    addEditor(createScintilla(), "");
}

void TurboApp::fileOpen()
{
    TurboFileDialogs dlgs {*this};
    turbo::openFile([&] () -> auto& {
        return createScintilla();
    }, [&] (auto &scintilla, auto *path) {
        addEditor(scintilla, path);
    }, dlgs);
}

void TurboApp::fileOpenOrNew(const char *path)
{
    char abspath[MAXPATH];
    strnzcpy(abspath, path, MAXPATH);
    fexpand(abspath);
    auto &scintilla = createScintilla();
    if (turbo::readFile(scintilla, abspath, turbo::acceptMissingFilesOnOpen))
        addEditor(scintilla, abspath);
}

void TurboApp::closeAll()
{
    while (!MRUlist.empty()) {
        auto *head = MRUlist.next;
        message((EditorWindow *) head->self, evCommand, cmClose, 0);
        TScreen::flushScreen();
        if (MRUlist.next == head) // Not removed
            break;
    }
}

void TurboApp::saveAll()
// Saves the modified editors that have a file, without asking. Untitled
// ones are left alone, since saving them would need a file name.
{
    MRUlist.forEach([&] (auto *w) {
        if (!w->filePath().empty() && !w->getEditor().inSavePoint())
            message(w, evCommand, cmSave, nullptr);
    });
}

TRect TurboApp::newEditorBounds() const
{
    if (!MRUlist.empty())
        return MRUlist.next->self->getBounds();
    else {
        TRect r = deskTop->getExtent();
#ifdef TURBO_HAVE_TERMINAL
        if (terminal)
            r.b.y = max(terminal->getBounds().a.y, r.a.y + EditorWindow::minSize.y);
#endif
        if (compiler)
            r.b.y = max(min<int>(r.b.y, compiler->getBounds().a.y), r.a.y + EditorWindow::minSize.y);
        if (rightColumnInUse()) {
            TRect t = rightColumn();
            // Align left.
            if (t.a.x > r.b.x - t.b.x)
                r.b.x = max(t.a.x, EditorWindow::minSize.x);
            // Align right.
            else
                r.a.x = min(t.b.x, r.b.x - EditorWindow::minSize.x);
        }
        return r;
    }
}

turbo::TScintilla &TurboApp::createScintilla() noexcept
{
    return turbo::createScintilla();
}

void TurboApp::addEditor(turbo::TScintilla &scintilla, const char *path)
// Pre: 'path' is an absolute path.
{
    TRect r = newEditorBounds();
    auto &counter = fileCount[TPath::basename(path)];
    auto &editor = *new TurboEditor(scintilla, path);
    EditorWindow &w = *new EditorWindow(r, editor, counter, searchSettings, *this, cmds);
    // Shown in the frame, and selected with Alt+number.
    w.number = freeWindowNumber();
    // Arranged by Window > Tile and Cascade.
    w.options |= ofTileable;
    applyTheme(w);
    if (docTree)
        docTree->tree->addEditor(&w);
    w.listHead.insert_after(&MRUlist);
    deskTop->insert(&w);
    enableCommands(editorCmds);
    lsp.openDocument(w);
    if (path && *path)
    {
        recentFiles.add(path);
        updateRecentMenu();
    }
}

short TurboApp::freeWindowNumber() noexcept
// The lowest number from 1 to 9 that no editor has, or 'wnNoNumber'.
{
    bool used[10] = {};
    MRUlist.forEach([&] (auto *w) {
        if (0 < w->number && w->number < 10)
            used[w->number] = true;
    });
    for (short n = 1; n < 10; ++n)
        if (!used[n])
            return n;
    return wnNoNumber;
}

TRect TurboApp::getTileRect()
// Where Tile and Cascade arrange the editors: the editor area, above the
// terminal and the compiler messages.
{
    TRect r = editorArea();
#ifdef TURBO_HAVE_TERMINAL
    if (terminal)
        r.b.y = min(r.b.y, terminal->getBounds().a.y);
#endif
    if (compiler)
        r.b.y = min(r.b.y, compiler->getBounds().a.y);
    if (r.b.y - r.a.y < EditorWindow::minSize.y)
        r = editorArea();
    return r;
}

void TurboApp::showEditorList(TEvent *ev, const char *title)
// Lists the editors, most recently focused first. 'ev' (F6, Shift-F6)
// moves the selection; without it, the current editor is selected.
{
    EditorListModel model {MRUlist};
    TRect r {0, 0, 0, 0};
    r.b.x = min(max(ListModel::maxItemCStrLen(model) + 4, 40), deskTop->size.x - 10);
    r.b.y = min(max(model.size() + 2, 6), deskTop->size.y - 4);
    r.move((deskTop->size.x - r.b.x) / 2,
           (deskTop->size.y - r.b.y) / 4);
    ListWindow *lw = &ListWindow::create<EditorListView>(r, title, model, lvScrollBars);
    if (ev)
        lw->putEvent(*ev);
    else
        lw->setCurrentIndex(0);
    if (deskTop->execView(lw) == cmOK)
        if (auto *wnd = (EditorWindow *) lw->getCurrent())
            wnd->focus();

    destroy(lw);
}

void TurboApp::toggleTreeView()
{
    if (!docTree)
        return;
    bool wasInUse = rightColumnInUse();
    if (docTree->state & sfVisible)
        docTree->hide();
    else
        docTree->show();
    layoutRightColumn(wasInUse);
}

bool TurboApp::rightColumnInUse() const noexcept
{
    return projectFolder || (docTree && (docTree->state & sfVisible));
}

TRect TurboApp::rightColumn() const noexcept
// The area on the right side of the desktop shared by the Project Folder
// and the document tree ("Open Editors").
{
    TRect r = deskTop->getExtent();
    if (docTree)
    {
        TRect t = docTree->getBounds();
        r.a.x = t.a.x;
        r.b.x = t.b.x;
    }
    else if (r.b.x > 22)
        // Like the document tree's default bounds.
        r.a.x = r.b.x - min(max(r.b.x - 82, 22), 30);
    return r;
}

void TurboApp::layoutRightColumn(bool wasInUse)
// Places the Project Folder (on top) and the document tree (below it, or in
// the whole column) and, if the column was or becomes empty, makes room for
// the editors or gives it back to them.
{
    TRect column = rightColumn();
    bool treeVisible = docTree && (docTree->state & sfVisible);
    // Prevent editors from doing draw() on each changeBounds(). We'll draw all
    // the views at the end.
    MRUlist.forEach([&] (auto *win) {
        win->setState(sfExposed, False);
    });
    if (projectFolder)
    {
        TRect r = column;
        if (treeVisible)
            r.b.y = r.a.y + max(6, (column.b.y - column.a.y) / 2);
        projectFolder->locate(r);
        if (treeVisible)
        {
            TRect t = column;
            t.a.y = r.b.y;
            docTree->locate(t);
        }
    }
    else if (treeVisible)
        docTree->locate(column);
    bool inUse = rightColumnInUse();
    if (inUse != wasInUse)
    {
        int width = column.b.x - column.a.x;
        auto adjust = [&] (TView *win) {
            TRect r = win->getBounds();
            if (inUse)
            {
                // Move editors out of the column.
                if (r.a.x + width >= column.b.x)
                    r.a.x += width;
                else if (r.b.x - width <= column.a.x)
                    r.b.x -= width;
            }
            else
            {
                // Give the column back to them.
                if (r.a.x >= column.b.x)
                    r.a.x -= width;
                else if (r.b.x <= column.a.x)
                    r.b.x += width;
            }
            win->locate(r);
        };
        MRUlist.forEach(adjust);
        if (terminal)
            adjust((TView *) terminal);
    }
    MRUlist.forEach([&] (auto *win) {
        win->setState(sfExposed, True);
    });
    deskTop->redraw();
}

bool TurboApp::chooseDirectory(const char *title, std::string &dir)
// Asks for a directory, in a dialog titled 'title'.
{
    // TChDirDialog changes the working directory, so it is restored afterwards.
    char oldDir[MAXPATH] = {};
    if (!getcwd(oldDir, sizeof(oldDir)))
        oldDir[0] = '\0';
    if (!mostRecentDir.empty())
        (void) !chdir(mostRecentDir.c_str());
    auto *dialog = new TChDirDialog(cdNormal, hiOpenDirectory);
    delete[] (char *) dialog->title;
    dialog->title = newStr(title);
    ushort result = deskTop->execView(dialog);
    char chosen[MAXPATH] = {};
    bool haveChosen = getcwd(chosen, sizeof(chosen)) != nullptr;
    TObject::destroy(dialog);
    if (oldDir[0])
        (void) !chdir(oldDir);
    if (result != cmOK || !haveChosen)
        return false;
    dir = chosen;
    return true;
}

void TurboApp::newProject()
// Makes a directory a project, by creating its '.project.json', and opens it.
{
    std::string dir;
    if (!chooseDirectory("New Project", dir))
        return;
    if (project::isProject(dir))
        messageBox(("'" + dir + "' is already a project. It has been opened.").c_str(), mfInformation | mfOKButton);
    else
    {
        // The current compile command, so that nothing changes until it is edited.
        std::vector<std::string> warnings;
        auto command = Settings::load(warnings).run.compileCommand;
        std::string error;
        if (!project::create(dir, command.empty() ? "make" : command, error))
        {
            messageBox(("Cannot create the project: " + error + ".").c_str(), mfError | mfOKButton);
            return;
        }
    }
    showProject(dir);
}

void TurboApp::openProject()
{
    std::string dir;
    if (chooseDirectory("Open Project", dir))
        showProject(dir);
}

void TurboApp::showProject(const std::string &dir)
// Lists 'dir' in the Project Folder. It becomes the open project if it has
// a '.project.json'; otherwise, it is listed as a plain folder.
{
    if (showProjectFolder(dir))
        setProject(project::isProject(dir) ? dir : std::string());
}

void TurboApp::setProject(const std::string &root)
{
    projectRoot = root;
    TCommandSet cmds;
    cmds += cmCloseProject;
    cmds += cmGoToFile;
    cmds += cmProjectSettings;
    if (root.empty())
        disableCommands(cmds);
    else
        enableCommands(cmds);
    if (projectFolder)
        projectFolder->setTitle(root.empty() ? "Project Folder" : "Project: " + std::string(TPath::basename(root)));
    if (!root.empty())
    {
        recentProjects.add(root);
        updateRecentMenu();
        lsp.startServers(root);
    }
}

void TurboApp::closeProject()
// Closes the Project Folder, which ends the project. Editors stay open.
{
    if (projectFolder)
        projectFolder->close();
    else
        setProject({});
}

void TurboApp::openRecentProject(size_t index)
{
    auto &projects = recentProjects.files();
    if (index >= projects.size())
        return;
    std::string dir = projects[index];
    if (!project::isProject(dir))
    {
        messageBox(("'" + dir + "' is no longer a project (it has no " + std::string(project::fileName) +
                    "). It has been removed from the recent projects.").c_str(), mfWarning | mfOKButton);
        recentProjects.remove(dir);
        updateRecentMenu();
        return;
    }
    showProject(dir);
}

void TurboApp::goToFile()
// Opens a file of the project, found by typing some letters of its path.
{
    if (projectRoot.empty())
        return;
    auto paths = filefinder::listFiles(projectRoot);
    // The project's recent files first, most recent first.
    std::vector<std::string> recent;
    std::string prefix = projectRoot + "/";
    for (auto &file : recentFiles.files())
        if (file.compare(0, prefix.size(), prefix) == 0)
        {
            auto relative = file.substr(prefix.size());
            auto it = std::lower_bound(paths.begin(), paths.end(), relative);
            if (it != paths.end() && *it == relative)
            {
                paths.erase(it);
                recent.push_back(std::move(relative));
            }
        }
    paths.insert(paths.begin(), recent.begin(), recent.end());
    auto path = filefinder::execute(*deskTop, projectRoot, paths);
    if (!path.empty())
        openOrFocus(path);
}

void TurboApp::editProjectSettings()
// Opens the project's '.project.json' in an editor. Changes take effect
// once saved (e.g. on the next compilation).
{
    if (!projectRoot.empty())
        openOrFocus(project::settingsPath(projectRoot));
}

bool TurboApp::showProjectFolder(const std::string &dir)
{
    std::string error;
    bool created = !projectFolder;
    // Before creating it, which puts the column in use.
    bool wasInUse = rightColumnInUse();
    if (created)
    {
        projectFolder = new ProjectFolderWindow(TRect(0, 0, 24, 6));
        // It stays on the right side, like the document tree.
        projectFolder->growMode = gfGrowLoX | gfGrowHiX;
        projectFolder->setState(sfShadow, False);
        projectFolder->onOpenFile = [this] (const std::string &path) {
            openOrFocus(path);
        };
        projectFolder->onDirectoryChanged = [this] (const std::string &dir) {
            mostRecentDir = dir;
        };
        projectFolder->onClose = [this] {
            projectFolder = nullptr;
            setProject({});
            layoutRightColumn(true);
        };
    }
    if (!projectFolder->setDirectory(dir, error))
    {
        if (created)
        {
            TObject::destroy(projectFolder);
            projectFolder = nullptr;
        }
        messageBox(("Cannot read '" + dir + "': " + error + ".").c_str(), mfError | mfOKButton);
        return false;
    }
    if (created)
    {
        deskTop->insert(projectFolder);
        layoutRightColumn(wasInUse);
    }
    projectFolder->select();
    mostRecentDir = dir;
    return true;
}

void TurboApp::applyTheme(EditorWindow &w) noexcept
{
    auto &editor = w.getEditor();
    editor.scheme = theme->editor;
    turbo::applyTheming(editor.lexer, editor.scheme, editor.scintilla);
    w.setScheme(theme->window);
}

void TurboApp::setTheme(const Theme &aTheme)
// Applies 'aTheme' to the editors and saves it.
{
    if (aTheme.cursorColor || theme->cursorColor)
        setTerminalCursorColor(aTheme.cursorColor);
    theme = &aTheme;
    MRUlist.forEach([this] (auto *w) {
        applyTheme(*w);
        w->redraw();
        w->getEditor().redraw();
    });
    if (!saveTheme(*theme))
        messageBox("The theme was applied but could not be saved for future sessions.", mfWarning | mfOKButton);
}

void TurboApp::editEnvironment()
// Options > Environment: the settings of 'settings.json' that have a
// dialog. They are saved (keeping the rest of the file) and applied.
{
    auto settings = loadSettings();
    EnvironmentOptions options;
    options.editor = settings.editor;
    if (settings.lsp.is_object())
    {
        if (auto it = settings.lsp.find("enabled"); it != settings.lsp.end() && it->is_boolean())
            options.lspEnabled = it->get<bool>();
        if (auto it = settings.lsp.find("autoCompletion"); it != settings.lsp.end() && it->is_boolean())
            options.lspAutoCompletion = it->get<bool>();
    }
    options.theme = theme - themes.data();
    if (!executeEnvironmentDialog(*deskTop, options))
        return;

    auto &e = options.editor;
    const std::pair<std::vector<std::string>, nlohmann::json> items[] =
    {
        {{"editor", "lineNumbers"}, e.lineNumbers},
        {{"editor", "lineWrapping"}, e.lineWrapping},
        {{"editor", "autoIndent"}, e.autoIndent},
        {{"editor", "tabWidth"}, e.tabWidth},
        {{"editor", "indentWidth"}, e.indentWidth},
        {{"editor", "useSpaces"}, e.useSpaces},
        {{"lsp", "enabled"}, options.lspEnabled},
        {{"lsp", "autoCompletion"}, options.lspAutoCompletion},
    };
    bool saved = true;
    // Backwards, since missing items are added at the beginning.
    for (size_t i = std::size(items); i-- > 0;)
        saved &= Settings::setIn(Settings::path(), items[i].first, items[i].second);

    TurboEditor::defaults = e;
    // The tabs apply to the open editors too, unlike the other editor
    // settings, which have their own toggles.
    MRUlist.forEach([&] (auto *w) {
        w->getEditor().applyTabs(e);
        w->getEditor().redraw();
    });
    lsp.setAutoCompletion(options.lspAutoCompletion);
    if (&themes[options.theme] != theme)
        setTheme(themes[options.theme]);
    if (!saved)
        messageBox(("Some settings could not be saved in '" + Settings::path() + "'.").c_str(), mfWarning | mfOKButton);
}

void TurboApp::handleFocus(EditorWindow &w) noexcept
{
    // w has been focused, so it becomes the first of our MRU list.
    w.listHead.insert_after(&MRUlist);
    lsp.editorFocused(w);
    if (statusLine)
        statusLine->drawView();
    if (docTree)
        docTree->tree->focusEditor(&w);
    // We keep track of the most recent directory for file dialogs.
    if (!w.filePath().empty())
        mostRecentDir = TPath::dirname(w.filePath());
}

void TurboApp::handleTitleChange(EditorWindow &w) noexcept
{
    auto &counter = fileCount[TPath::basename(w.filePath())];
    if (&counter != w.fileNumber.counter)
    {
        w.fileNumber = {counter};
        if (docTree)
        {
            docTree->tree->removeEditor(&w);
            docTree->tree->addEditor(&w);
            docTree->tree->focusEditor(&w);
        }
    }
    if (!w.filePath().empty() && w.state & sfActive)
        mostRecentDir = TPath::dirname(w.filePath());
    lsp.documentPathChanged(w);
}

void TurboApp::handleEditorNotification(EditorWindow &w, const SCNotification &scn) noexcept
{
    lsp.handleNotification(w, scn);
}

void TurboApp::handleSaved(EditorWindow &w) noexcept
{
    lsp.documentSaved(w);
}

static bool sameFile(const std::string &a, const std::string &b)
{
    if (a == b)
        return true;
    char ra[PATH_MAX], rb[PATH_MAX];
    return realpath(a.c_str(), ra) && realpath(b.c_str(), rb) && strcmp(ra, rb) == 0;
}

EditorWindow *TurboApp::openOrFocus(const std::string &path) noexcept
{
    EditorWindow *found = nullptr;
    MRUlist.forEach([&] (auto *w) {
        if (!found && !w->filePath().empty() && sameFile(w->filePath(), path))
            found = w;
    });
    if (!found)
    {
        fileOpenOrNew(path.c_str());
        // A new editor becomes the first in the MRU list.
        if (auto *w = currentEditor(); w && sameFile(w->filePath(), path))
            found = w;
    }
    if (found)
        found->focus();
    return found;
}

void TurboApp::openInclude(EditorWindow &w) noexcept
// Opens the file included in the caret's line, if it's a C/C++ '#include'.
{
    auto &editor = w.getEditor();
    if (editor.language != &turbo::Language::CPP)
        return;
    auto &scintilla = editor.scintilla;
    Sci_Position caret = turbo::call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
    int line = (int) turbo::call(scintilla, SCI_LINEFROMPOSITION, caret, 0U);
    TStringView text = turbo::getRangePointer( scintilla,
        turbo::call(scintilla, SCI_POSITIONFROMLINE, line, 0U),
        turbo::call(scintilla, SCI_GETLINEENDPOSITION, line, 0U) );
    auto include = turbo::parseIncludeDirective({text.data(), text.size()});
    if (!include)
        return;
    std::string dir = w.filePath().empty() ? mostRecentDir : std::string(TPath::dirname(w.filePath()));
    // The language server knows the project's include paths. Otherwise,
    // the likely places are searched.
    lsp.findIncludeTarget(w, line, [this, include = *include, dir] (std::string path) {
        if (path.empty())
            path = turbo::findIncludeFile(include, dir, turbo::defaultIncludeDirs(dir));
        if (path.empty())
            messageBox(("Cannot find the included file '" + include.name + "'.").c_str(), mfError | mfOKButton);
        else
            openOrFocus(path);
    });
}

TRect TurboApp::editorArea() const noexcept
// The desktop without the right column, if it is in use.
{
    TRect r = deskTop->getExtent();
    if (rightColumnInUse())
    {
        TRect column = rightColumn();
        if (column.a.x > r.a.x)
            r.b.x = column.a.x;
    }
    return r;
}

void TurboApp::openTerminal()
// Runs a shell in a window at the bottom of the editor area. Editors make
// room for it, and get it back when it closes (with the shell).
{
#ifdef TURBO_HAVE_TERMINAL
    if (terminal)
    {
        terminal->focus();
        return;
    }
    // Where the compiler messages are, if they are shown.
    TRect r = compiler ? compiler->getBounds() : bottomPanelBounds();
    std::string dir;
    if (projectFolder)
        dir = projectFolder->directory();
    std::string error;
    auto *w = TerminalWindow::create(r, dir, error);
    if (!w)
    {
        messageBox(("Cannot open a terminal: " + error + ".").c_str(), mfError | mfOKButton);
        return;
    }
    // It stays at the bottom when the screen is resized.
    w->growMode = gfGrowLoY | gfGrowHiY | gfGrowHiX;
    int top = r.a.y, bottom = editorArea().b.y;
    makeRoomAbove(top);
    w->onClose = [this, top, bottom] {
        terminal = nullptr;
        if (!compiler)
            giveBackRoom(top, bottom);
    };
    terminal = w;
    deskTop->insert(w);
#else
    messageBox("Terminals are not supported on this platform.", mfInformation | mfOKButton);
#endif
}

TRect TurboApp::bottomPanelBounds() const noexcept
// The bottom third of the editor area, for the terminal and the compiler messages.
{
    TRect area = editorArea();
    TRect r = area;
    r.a.y = r.b.y - max(6, (area.b.y - area.a.y) / 3);
    return r;
}

void TurboApp::makeRoomAbove(int top) noexcept
// Shrinks the editors that go below 'top'.
{
    MRUlist.forEach([&] (auto *win) {
        TRect b = win->getBounds();
        if (b.b.y > top && b.a.y < top)
        {
            b.b.y = max(top, b.a.y + EditorWindow::minSize.y);
            win->locate(b);
        }
    });
}

void TurboApp::giveBackRoom(int top, int bottom) noexcept
// Undoes 'makeRoomAbove(top)'.
{
    MRUlist.forEach([&] (auto *win) {
        TRect b = win->getBounds();
        if (b.b.y == top)
        {
            b.b.y = bottom;
            win->locate(b);
        }
    });
}

Settings TurboApp::loadSettings()
// 'settings.json' with the open project's settings applied. Problems in
// them are shown.
{
    std::vector<std::string> warnings;
    auto settings = Settings::load(warnings);
    if (!projectRoot.empty())
        settings.applyProject(project::settingsPath(projectRoot), warnings);
    if (!warnings.empty())
    {
        std::string text = "There are problems in the settings:\n";
        for (auto &warning : warnings)
            text += "\n" + warning;
        messageBox(text.c_str(), mfWarning | mfOKButton);
    }
    return settings;
}

std::string TurboApp::buildDirectory()
// Where the compile, make and run commands run: the project's directory,
// or else the Project Folder's, or else the current one.
{
    std::string dir = projectRoot;
    if (dir.empty() && projectFolder)
        dir = projectFolder->directory();
    else if (char cwd[MAXPATH]; dir.empty() && getcwd(cwd, sizeof(cwd)))
        dir = cwd;
    return dir;
}

void TurboApp::compile()
{
    auto settings = loadSettings();
    build(settings.run.compileCommand.empty() ? "make" : settings.run.compileCommand);
}

// The make command, falling back to the compile command.
static std::string makeCommandOf(const Settings &settings)
{
    if (!settings.run.makeCommand.empty())
        return settings.run.makeCommand;
    if (!settings.run.compileCommand.empty())
        return settings.run.compileCommand;
    return "make";
}

void TurboApp::make()
{
    build(makeCommandOf(loadSettings()));
}

void TurboApp::buildAndRun()
// Builds with the make command and, if it succeeds, runs the program.
{
    auto settings = loadSettings();
    if (settings.run.runCommand.empty())
    {
        std::string where = projectRoot.empty()
            ? "settings.json"
            : std::string(project::fileName) + " (Project > Settings)";
        messageBox(("There is no program to run. Set it in 'run.runCommand' of " + where + ".").c_str(),
                   mfInformation | mfOKButton);
        return;
    }
    build(makeCommandOf(settings), [this] (int status) {
        // Not from here, which is invoked from 'idle'.
        if (status == 0)
        {
            TEvent ev {};
            ev.what = evCommand;
            ev.message.command = cmRunProgram;
            putEvent(ev);
        }
    });
}

// Waits for a key in the terminal, while Turbo Vision is suspended.
static void waitForKey()
{
    termios old;
    if (tcgetattr(STDIN_FILENO, &old) != 0)
    {
        (void) getchar();
        return;
    }
    termios raw = old;
    raw.c_lflag &= ~(ICANON | ECHO);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    char c;
    (void) !read(STDIN_FILENO, &c, 1);
    // The rest of a special key's sequence (e.g. an arrow key).
    tcflush(STDIN_FILENO, TCIFLUSH);
    tcsetattr(STDIN_FILENO, TCSANOW, &old);
}

// 's' quoted for the shell.
static std::string shellQuote(const std::string &s)
{
    std::string out = "'";
    for (char c : s)
        out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}

void TurboApp::runProgram()
// Runs the program on the user screen, like Turbo C++: Turbo steps aside
// until it finishes and a key is pressed.
{
    std::vector<std::string> warnings; // Already shown by 'buildAndRun'.
    auto settings = Settings::load(warnings);
    if (!projectRoot.empty())
        settings.applyProject(project::settingsPath(projectRoot), warnings);
    std::string command = settings.run.runCommand;
    if (!settings.run.arguments.empty())
        command += " " + settings.run.arguments;
    std::string dir = buildDirectory();
    suspend();
    printf("\n");
    fflush(stdout);
    int status = system(("cd " + shellQuote(dir) + " && " + command).c_str());
    if (status != 0)
    {
        if (WIFEXITED(status))
            printf("\n[The program exited with status %d]", WEXITSTATUS(status));
        else
            printf("\n[The program was stopped]");
    }
    printf("\nPress any key to return to Turbo...");
    fflush(stdout);
    waitForKey();
    resume();
    redraw();
}

void TurboApp::editRunArguments()
// Asks for the program's arguments, and saves them in the project's
// settings (or else in 'settings.json').
{
    auto settings = loadSettings();
    char args[256] = {};
    strnzcpy(args, settings.run.arguments, sizeof(args));
    if (inputBox("Program Arguments", "~A~rguments", args, sizeof(args) - 1) != cmOK)
        return;
    std::string path = projectRoot.empty() ? Settings::path() : project::settingsPath(projectRoot);
    if (projectRoot.empty())
    {
        std::vector<std::string> warnings;
        (void) Settings::load(warnings); // Creates the file if needed.
    }
    if (path.empty() || !Settings::setIn(path, {"run", "arguments"}, std::string(args)))
        messageBox(("The arguments could not be saved in '" + path + "'.").c_str(), mfError | mfOKButton);
}

void TurboApp::showUserScreen()
// Shows the terminal as it was before Turbo (and the output of the
// programs run), until a key is pressed.
{
    suspend();
    waitForKey();
    resume();
    redraw();
}

// The man page of the C library function (or system call) 'name', as
// plain text, or an empty string if there is none.
static std::string manPage(const std::string &name)
{
    // It goes into a shell command.
    if (name.empty() || std::isdigit((uchar) name[0]))
        return {};
    for (char c : name)
        if (!std::isalnum((uchar) c) && c != '_')
            return {};
    std::string error;
    auto process = turbo::lsp::Process::spawn({"/bin/sh", "-c",
        "exec 2>/dev/null; export MANWIDTH=78 MANPAGER=cat PAGER=cat; "
        "{ man 3 " + name + " || man 2 " + name + "; } | col -bx"}, {}, error);
    if (!process)
        return {};
    process->closeStdin();
    std::string text;
    char buf[65536];
    ssize_t n;
    while ((n = process->readStdout(buf, sizeof(buf))) > 0 && text.size() < 1000000)
        text.append(buf, n);
    process->waitForExit(2000);
    // Blank lines at the ends.
    size_t start = text.find_first_not_of('\n');
    size_t end = text.find_last_not_of(" \n");
    return start == std::string::npos ? std::string() : text.substr(start, end - start + 1) + "\n";
}

void TurboApp::topicSearch()
// Shows help about the word under the caret, like Turbo C++'s Ctrl+F1: a
// built-in description of C/C++ keywords and directives, the man page of
// C library functions, or else the language server's documentation.
{
    auto *w = currentEditor();
    if (!w)
        return;
    auto &editor = w->getEditor();
    auto &scintilla = editor.scintilla;
    Sci_Position caret = turbo::call(scintilla, SCI_GETCURRENTPOS, 0U, 0U);
    Sci_Position start = turbo::call(scintilla, SCI_WORDSTARTPOSITION, caret, true);
    Sci_Position end = turbo::call(scintilla, SCI_WORDENDPOSITION, caret, true);
    std::string word {turbo::getRangePointer(scintilla, start, end)};
    if (word.empty())
    {
        messageBox("Place the cursor on a word to get help about it.", mfInformation | mfOKButton);
        return;
    }
    if (editor.language == &turbo::Language::CPP)
    {
        // A preprocessor directive, e.g. '#include' or '#  define'.
        std::string key = word;
        Sci_Position p = start;
        auto charAt = [&] (Sci_Position i) { return (char) turbo::call(scintilla, SCI_GETCHARAT, i, 0U); };
        while (p > 0 && (charAt(p - 1) == ' ' || charAt(p - 1) == '\t'))
            --p;
        if (p > 0 && charAt(p - 1) == '#')
            key = "#" + word;
        if (auto *help = findKeywordHelp(key))
        {
            std::vector<TurboHelp::Paragraph> paragraphs {{std::string(help->summary) + "\n\n", true}};
            if (help->details)
                paragraphs.push_back({std::string(help->details) + "\n\n", true});
            if (help->example)
                paragraphs.push_back({"Example:\n\n", true});
            if (help->example)
            {
                std::string code = "  ";
                for (const char *c = help->example; *c; ++c)
                    code += *c == '\n' ? std::string("\n  ") : std::string(1, *c);
                code += "\n";
                paragraphs.push_back({code, false});
            }
            TurboHelp::showTopic(*deskTop, "Help: " + key, paragraphs);
            return;
        }
        auto page = manPage(word);
        if (!page.empty())
        {
            TurboHelp::showTopic(*deskTop, "Help: " + word, {{page, false}});
            return;
        }
    }
    lsp.requestHoverText(*w, [word] (std::string text) {
        if (text.empty())
        {
            messageBox(("No help found for '" + word + "'.").c_str(), mfInformation | mfOKButton);
            return;
        }
        std::string lines;
        for (auto &line : TooltipView::wrap(text, 76, 100000))
            lines += line.text + "\n";
        TurboHelp::showTopic(*deskTop, "Help: " + word, {{lines, false}});
    });
}

void TurboApp::build(const std::string &command, std::function<void (int status)> done)
// Runs 'command' in the build directory, showing its output at the bottom.
{
    std::string dir = buildDirectory();
    // Like other IDEs, compile what is on screen.
    saveAll();
    if (!compiler)
    {
#ifdef TURBO_HAVE_TERMINAL
        // Where the terminal is, if it is open.
        TRect r = terminal ? terminal->getBounds() : bottomPanelBounds();
#else
        TRect r = bottomPanelBounds();
#endif
        auto *w = new CompilerWindow(r, [this] (const CompilerWindow::Entry &e) {
            if (auto *editor = openOrFocus(e.message.path))
            {
                auto &scintilla = editor->getEditor().scintilla;
                auto line = (Sci_Position) e.message.line - 1;
                Sci_Position pos = turbo::call(scintilla, SCI_POSITIONFROMLINE, line, 0U);
                Sci_Position end = turbo::call(scintilla, SCI_GETLINEENDPOSITION, line, 0U);
                if (e.message.column > 0)
                    pos = min(pos + e.message.column - 1, end);
                turbo::call(scintilla, SCI_GOTOPOS, pos, 0U);
                turbo::call(scintilla, SCI_VERTICALCENTRECARET, 0U, 0U);
                editor->getEditor().redraw();
            }
        });
        w->growMode = gfGrowLoY | gfGrowHiY | gfGrowHiX;
        int top = r.a.y, bottom = editorArea().b.y;
        makeRoomAbove(top);
        w->onClose = [this, top, bottom] {
            compiler = nullptr;
#ifdef TURBO_HAVE_TERMINAL
            if (terminal)
                return;
#endif
            giveBackRoom(top, bottom);
        };
        compiler = w;
        deskTop->insert(w);
    }
    std::string error;
    if (!compiler->compile(command, dir, error, std::move(done)))
        messageBox(("Cannot run '" + command + "': " + error + ".").c_str(), mfError | mfOKButton);
    // Shown, but the focus stays in the editor.
    compiler->makeFirst();
    if (auto *w = currentEditor())
        w->focus();
}

void TurboApp::goToError(bool forward)
{
    if (compiler)
        compiler->goToError(forward);
}

// Replaces the items of the submenu of 'menuItem' with 'paths'. Choosing
// the i-th one sends 'firstCmd + i'.
static void fillRecentMenu( TMenuItem *menuItem, const std::vector<std::string> &paths,
                            ushort firstCmd, const char *emptyText, ushort emptyCmd )
{
    TMenu *menu = menuItem ? menuItem->subMenu : nullptr;
    if (!menu)
        return;
    while (menu->items)
    {
        TMenuItem *item = menu->items;
        menu->items = item->next;
        delete item;
    }
    TMenuItem *head = nullptr, **tail = &head;
    for (size_t i = 0; i < paths.size() && i < RecentFiles::maxFiles; ++i)
    {
        // Menu texts use '~' for the shortcut letter, and it cannot be
        // escaped, so it is dropped from paths.
        std::string path = paths[i];
        path.erase(std::remove(path.begin(), path.end(), '~'), path.end());
        // Long paths lose their beginning, which is the least telling part.
        constexpr int maxWidth = 60;
        if ((int) strwidth(path) > maxWidth)
        {
            TStringView s = path;
            size_t start = 0;
            while (start < s.size() && (int) strwidth(s.substr(start)) > maxWidth - 1)
            {
                size_t next = start, w = 0;
                TText::next(s, next, w);
                start = next;
            }
            path = "…" + path.substr(start);
        }
        std::string name = "~" + std::to_string(i + 1) + "~ " + path;
        *tail = new TMenuItem(name, ushort(firstCmd + i), kbNoKey, hcNoContext);
        tail = &(*tail)->next;
    }
    if (!head)
        head = new TMenuItem(emptyText, emptyCmd, kbNoKey);
    menu->items = menu->deflt = head;
}

void TurboApp::updateRecentMenu() noexcept
// Rebuilds the items of File > Open Recent and Open Recent Project.
{
    fillRecentMenu(recentMenuItem, recentFiles.files(), cmOpenRecent1, "No recent files", cmNoRecentFiles);
    fillRecentMenu( recentProjectMenuItem, recentProjects.files(), cmOpenRecentProject1,
                    "No recent projects", cmNoRecentProjects );
}

void TurboApp::openRecent(size_t index)
{
    auto &files = recentFiles.files();
    if (index >= files.size())
        return;
    std::string path = files[index];
    if (!TPath::exists(path.c_str()))
    {
        messageBox(("'" + path + "' no longer exists. It has been removed from the recent files.").c_str(),
                   mfWarning | mfOKButton);
        recentFiles.remove(path);
        updateRecentMenu();
        return;
    }
    if (openOrFocus(path))
    {
        // Also when it was already open (and was just focused).
        recentFiles.add(path);
        updateRecentMenu();
    }
}

EditorWindow *TurboApp::currentEditor() noexcept
{
    // The most recently focused editor.
    return MRUlist.empty() ? nullptr : MRUlist.next->self;
}

void TurboApp::removeEditor(EditorWindow &w) noexcept
{
    lsp.closeDocument(w);
    w.listHead.remove();
    if (statusLine)
        statusLine->drawView();
    if (MRUlist.empty())
        disableCommands(editorCmds);
    if (docTree)
    {
        docTree->tree->removeEditor(&w);
        // Removing the editor causes the focus to stay on the same position
        // but maybe not on the right element.
        if (!MRUlist.empty())
            docTree->tree->focusEditor(MRUlist.next->self);
    }
}

const char *TurboApp::getFileDialogDir() noexcept
{
    return mostRecentDir.c_str();
}
