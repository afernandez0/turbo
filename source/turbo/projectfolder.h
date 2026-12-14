#ifndef TURBO_PROJECTFOLDER_H
#define TURBO_PROJECTFOLDER_H

#define Uses_TWindow
#define Uses_TListViewer
#include <tvision/tv.h>

#include <functional>
#include <string>
#include <vector>

class TParamText;

struct ProjectFolderEntry
{
    std::string name;
    bool isDirectory;
};

// Lists the files and folders directly inside a directory. Files are not
// opened until one is chosen with Enter or a double click. Choosing a folder
// (or '..') lists its contents instead.
class ProjectFolderWindow : public TWindow
{
public:

    // Invoked with the full path of a file chosen by the user.
    std::function<void (const std::string &path)> onOpenFile;
    // Invoked when the window is closed by the user.
    std::function<void ()> onClose;
    // Invoked when the user navigates to another directory.
    std::function<void (const std::string &dir)> onDirectoryChanged;

    ProjectFolderWindow(const TRect &bounds) noexcept;

    // Lists the contents of 'dir', focusing the entry named 'focus', if any.
    // Returns false (and fills 'error') if it cannot be read, in which case
    // the current list is kept.
    bool setDirectory(const std::string &dir, std::string &error, const std::string &focus = {});
    const std::string &directory() const noexcept { return dir; }
    void setTitle(const std::string &title) noexcept;

    void close() override;
    void shutDown() override;

    // Folders first, then files, each sorted by name ignoring case.
    static std::vector<ProjectFolderEntry> readDirectory(const std::string &dir, std::string &error);

private:

    class List;

    std::string dir;
    TParamText *pathText {nullptr};
    List *list {nullptr};
};

#endif // TURBO_PROJECTFOLDER_H
