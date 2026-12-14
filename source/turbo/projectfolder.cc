#define Uses_TKeys
#define Uses_TEvent
#define Uses_TPalette
#define Uses_TParamText
#define Uses_TScrollBar
#define Uses_TText
#define Uses_MsgBox
#define Uses_TFrame
#include <tvision/tv.h>

#include "projectfolder.h"
#include <algorithm>
#include <filesystem>
#include <strings.h>

namespace fs = std::filesystem;

class ProjectFolderWindow::List : public TListViewer
{
public:

    std::vector<ProjectFolderEntry> entries;
    std::function<void (size_t)> onChoose;

    List(const TRect &bounds, TScrollBar *vScrollBar) noexcept :
        TListViewer(bounds, 1, nullptr, vScrollBar)
    {
    }

    void setEntries(std::vector<ProjectFolderEntry> aEntries, const std::string &focus) noexcept
    {
        entries = std::move(aEntries);
        setRange((short) std::min<size_t>(entries.size(), SHRT_MAX));
        short item = 0;
        for (size_t i = 0; i < entries.size() && i < (size_t) range; ++i)
            if (!focus.empty() && entries[i].name == focus)
                item = (short) i;
        topItem = 0;
        focusItem(item);
        drawView();
    }

    void getText(char *dest, short item, short maxLen) override
    {
        if (0 <= item && (size_t) item < entries.size())
        {
            auto &e = entries[item];
            std::string text = e.isDirectory ? e.name + "/" : e.name;
            strnzcpy(dest, text, maxLen);
        }
        else
            strnzcpy(dest, "", maxLen);
    }

    TPalette &getPalette() const override
    {
        // Active, inactive, focused, selected and divider, mapped into the
        // window's palette (normal and selected scroller text).
        static TPalette palette("\x06\x06\x07\x07\x06", 5);
        return palette;
    }

    void selectItem(short item) override // Double click.
    {
        if (onChoose && 0 <= item && (size_t) item < entries.size())
            onChoose((size_t) item);
    }

    void handleEvent(TEvent &ev) override
    {
        if (ev.what == evKeyDown && ev.keyDown.keyCode == kbEnter && range > 0)
        {
            selectItem(focused);
            clearEvent(ev);
            return;
        }
        TListViewer::handleEvent(ev);
    }
};

ProjectFolderWindow::ProjectFolderWindow(const TRect &bounds) noexcept :
    TWindowInit(&initFrame),
    TWindow(bounds, "Project Folder", wnNoNumber)
{
    flags = wfClose | wfMove;
    TRect r = getExtent().grow(-1, -1);
    // The directory's path in the first line, the list below it.
    pathText = new TParamText(TRect(r.a.x, r.a.y, r.b.x, r.a.y + 1));
    pathText->growMode = gfGrowHiX;
    insert(pathText);
    // Next to the list only, not the path.
    auto *vsb = new TScrollBar(TRect(size.x - 1, r.a.y + 1, size.x, r.b.y));
    vsb->options |= ofPostProcess;
    vsb->growMode = gfGrowLoX | gfGrowHiX | gfGrowHiY;
    insert(vsb);
    list = new List(TRect(r.a.x, r.a.y + 1, r.b.x, r.b.y), vsb);
    list->growMode = gfGrowHiX | gfGrowHiY;
    list->onChoose = [this] (size_t i) {
        auto e = list->entries[i];
        if (!e.isDirectory)
        {
            if (onOpenFile)
                onOpenFile((fs::path(dir) / e.name).string());
            return;
        }
        // Folders are entered. Going up focuses the folder we come from.
        bool up = e.name == "..";
        fs::path target = up ? fs::path(dir).parent_path() : fs::path(dir) / e.name;
        std::string focus = up ? fs::path(dir).filename().string() : std::string();
        std::string error;
        if (!setDirectory(target.string(), error, focus))
        {
            messageBox(("Cannot read '" + target.string() + "': " + error + ".").c_str(), mfError | mfOKButton);
            return;
        }
        if (onDirectoryChanged)
            onDirectoryChanged(dir);
    };
    insert(list);
}

std::vector<ProjectFolderEntry> ProjectFolderWindow::readDirectory(const std::string &dir, std::string &error)
{
    std::vector<ProjectFolderEntry> entries;
    std::error_code ec;
    fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
    if (ec)
    {
        error = ec.message();
        return entries;
    }
    for (; it != fs::directory_iterator(); it.increment(ec))
    {
        if (ec)
            break;
        std::error_code typeEc;
        bool isDir = it->is_directory(typeEc);
        entries.push_back({it->path().filename().string(), isDir});
    }
    std::sort(entries.begin(), entries.end(), [] (auto &a, auto &b) {
        if (a.isDirectory != b.isDirectory)
            return a.isDirectory;
        int c = strcasecmp(a.name.c_str(), b.name.c_str());
        return c != 0 ? c < 0 : a.name < b.name;
    });
    return entries;
}

bool ProjectFolderWindow::setDirectory(const std::string &aDir, std::string &error, const std::string &focus)
{
    // Without '.' or '..' components or a trailing slash (except for '/').
    std::string normal = fs::path(aDir).lexically_normal().string();
    while (normal.size() > 1 && normal.back() == '/')
        normal.pop_back();
    auto entries = readDirectory(normal, error);
    if (!error.empty())
        return false;
    if (normal != "/")
        entries.insert(entries.begin(), {"..", true});
    dir = normal;
    // The end of the path (the directory's own name) is the most useful part.
    std::string shown = dir;
    int width = pathText->size.x;
    if (width > 1 && (int) strwidth(shown) > width)
    {
        TStringView s = shown;
        size_t start = 0;
        while (start < s.size() && (int) strwidth(s.substr(start)) > width - 1)
        {
            size_t next = start, w = 0;
            TText::next(s, next, w);
            start = next;
        }
        shown = "…" + shown.substr(start);
    }
    pathText->setText("%s", shown.c_str());
    list->setEntries(std::move(entries), focus);
    return true;
}

void ProjectFolderWindow::setTitle(const std::string &aTitle) noexcept
{
    delete[] (char *) title;
    title = newStr(aTitle);
    if (frame)
        frame->drawView();
}

void ProjectFolderWindow::close()
{
    if (onClose)
        onClose();
    TWindow::close();
}

void ProjectFolderWindow::shutDown()
{
    onOpenFile = nullptr;
    onClose = nullptr;
    onDirectoryChanged = nullptr;
    pathText = nullptr;
    list = nullptr;
    TWindow::shutDown();
}
