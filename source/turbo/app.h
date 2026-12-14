#ifndef TURBO_APP_H
#define TURBO_APP_H

#define Uses_TApplication
#define Uses_TFileDialog
#include <tvision/tv.h>

#include <turbo/editstates.h>
#include "doctree.h"
#include "apputils.h"
#include "editwindow.h"
#include "appcmds.h"
#include "lspmanager.h"
#include "recentfiles.h"
#include "settings.h"

struct EditorWindow;
class TClockView;
class ProjectFolderWindow;
class TerminalWindow;
class CompilerWindow;
struct Theme;

struct TurboApp : public TApplication, EditorWindowParent
{

    FileCounter fileCount;
    list_head<EditorWindow> MRUlist;
    TClockView *clock;
    DocumentTreeWindow *docTree;
    ProjectFolderWindow *projectFolder {nullptr};
    TerminalWindow *terminal {nullptr};
    CompilerWindow *compiler {nullptr};
    RecentFiles recentFiles {"files"};
    RecentFiles recentProjects {"projects"};
    TMenuItem *recentMenuItem {nullptr}; // File > Open Recent.
    TMenuItem *recentProjectMenuItem {nullptr}; // File > Open Recent Project.
    std::string projectRoot; // The open project's directory, or empty.
    TCommandSet editorCmds;
    bool argsParsed {false};
    int argc;
    const char **argv;
    turbo::SearchSettings searchSettings;
    std::string mostRecentDir;
    const Theme *theme;
    LspManager lsp;

    static const turbo::TurboCommands cmds;

    TurboApp(int argc, const char **argv) noexcept;
    static TMenuBar* initMenuBar(TRect r);
    static TStatusLine* initStatusLine(TRect r);

    void shutDown() override;
    void suspend() override;
    void resume() override;
    void idle() override;
    void getEvent(TEvent &event) override;
    void handleEvent(TEvent& event) override;
    void parseArgs();

    void fileNew();
    void fileOpen();
    void fileOpenOrNew(const char *path);
    void closeAll();
    void saveAll();
    TRect newEditorBounds() const;
    turbo::TScintilla &createScintilla() noexcept;
    void addEditor(turbo::TScintilla &, const char *path);
    void showEditorList(TEvent *ev, const char *title = "Buffer List");
    short freeWindowNumber() noexcept;
    TRect getTileRect() override;
    void toggleTreeView();
    bool rightColumnInUse() const noexcept;
    TRect rightColumn() const noexcept;
    void layoutRightColumn(bool wasInUse);
    bool chooseDirectory(const char *title, std::string &dir);
    void newProject();
    void openProject();
    void showProject(const std::string &dir);
    void setProject(const std::string &root);
    void closeProject();
    void openRecentProject(size_t index);
    void goToFile();
    void editProjectSettings();
    bool showProjectFolder(const std::string &dir);
    TRect editorArea() const noexcept;
    void openTerminal();
    TRect bottomPanelBounds() const noexcept;
    void makeRoomAbove(int top) noexcept;
    void giveBackRoom(int top, int bottom) noexcept;
    Settings loadSettings();
    std::string buildDirectory();
    void build(const std::string &command, std::function<void (int status)> done = {});
    void compile();
    void make();
    // Not 'run', which is TProgram's event loop.
    void buildAndRun();
    void runProgram();
    void editRunArguments();
    void showUserScreen();
    void topicSearch();
    void goToError(bool forward);
    void updateRecentMenu() noexcept;
    void openRecent(size_t index);
    void applyTheme(EditorWindow &w) noexcept;
    void setTheme(const Theme &theme);
    void editEnvironment();
    EditorWindow *currentEditor() noexcept;
    EditorWindow *openOrFocus(const std::string &path) noexcept;
    void openInclude(EditorWindow &w) noexcept;

    void handleFocus(EditorWindow &w) noexcept override;
    void handleTitleChange(EditorWindow &w) noexcept override;
    void removeEditor(EditorWindow &w) noexcept override;
    const char *getFileDialogDir() noexcept override;
    void handleEditorNotification(EditorWindow &w, const SCNotification &scn) noexcept override;
    void handleSaved(EditorWindow &w) noexcept override;
};

#endif
