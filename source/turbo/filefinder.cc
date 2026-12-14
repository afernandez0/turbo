#define Uses_TDialog
#define Uses_TInputLine
#define Uses_TListViewer
#define Uses_TScrollBar
#define Uses_TDrawBuffer
#define Uses_TKeys
#define Uses_TEvent
#define Uses_TText
#include <tvision/tv.h>

#include "filefinder.h"
#include <turbo/fuzzy.h>
#include <turbo/lsp/process.h>
#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

namespace filefinder
{

// Not listed outside git repositories.
static bool isSkippedDirectory(const std::string &name)
{
    static const char *const skipped[] =
        {"node_modules", "__pycache__", "CMakeFiles", "build", "target", "venv"};
    if (!name.empty() && name[0] == '.')
        return true;
    for (auto *s : skipped)
        if (name == s)
            return true;
    return false;
}

// So that a huge directory (e.g. a home directory) can't take forever.
static constexpr size_t maxFiles = 200000;

// The files git knows about in 'root', or nothing if it isn't in a git
// repository (or git is not installed). Returns whether it is one.
static bool listGitFiles(const std::string &root, std::vector<std::string> &files)
{
    std::string error;
    // Errors are discarded, so that they never fill the pipe and block git.
    auto process = turbo::lsp::Process::spawn(
        {"/bin/sh", "-c", "exec git ls-files -z --cached --others --exclude-standard 2>/dev/null"},
        root, error );
    if (!process)
        return false;
    process->closeStdin();
    std::string out;
    char buf[65536];
    ssize_t n;
    while ((n = process->readStdout(buf, sizeof(buf))) > 0)
        out.append(buf, n);
    if (!process->waitForExit(5000) || process->exitStatus() != 0)
        return false;
    size_t start = 0, end;
    while ((end = out.find('\0', start)) != std::string::npos && files.size() < maxFiles)
    {
        std::string path = out.substr(start, end - start);
        start = end + 1;
        // Leave out deleted files, and submodules (which git lists as entries).
        std::error_code ec;
        if (fs::is_regular_file(fs::path(root) / path, ec))
            files.push_back(std::move(path));
    }
    return true;
}

static void listAllFiles(const std::string &root, std::vector<std::string> &files)
{
    std::error_code ec;
    auto opts = fs::directory_options::skip_permission_denied;
    for ( fs::recursive_directory_iterator it(root, opts, ec), end;
          !ec && it != end && files.size() < maxFiles; it.increment(ec) )
    {
        auto &entry = *it;
        std::error_code ec2;
        if (entry.is_directory(ec2))
        {
            if (isSkippedDirectory(entry.path().filename().string()))
                it.disable_recursion_pending();
        }
        else if (entry.is_regular_file(ec2))
            files.push_back(entry.path().lexically_relative(root).string());
    }
}

std::vector<std::string> listFiles(const std::string &root)
{
    std::vector<std::string> files;
    if (!listGitFiles(root, files))
    {
        files.clear();
        listAllFiles(root, files);
    }
    std::sort(files.begin(), files.end());
    return files;
}

/////////////////////////////////////////////////////////////////////////
// The popup

// At most this many matches are listed.
static constexpr size_t maxResults = 500;

class FinderList : public TListViewer
{
public:

    const std::vector<std::string> &paths;
    std::vector<turbo::fuzzy::Result> results;
    std::string query;

    FinderList(const TRect &bounds, TScrollBar *vScrollBar, const std::vector<std::string> &aPaths) noexcept :
        TListViewer(bounds, 1, nullptr, vScrollBar),
        paths(aPaths)
    {
        // The input line keeps the focus, so that typing always reaches it.
        options &= ~ofSelectable;
    }

    void search(std::string aQuery)
    {
        query = std::move(aQuery);
        results = turbo::fuzzy::search(query, paths, maxResults);
        setRange(results.size());
        focusItemNum(0);
        drawView();
    }

    const std::string *current() const noexcept
    {
        return 0 <= focused && focused < (int) results.size() ? &paths[results[focused].index] : nullptr;
    }

    void selectItem(short) override
    {
        endModal(cmOK);
    }

    void draw() override;

private:

    // Writes 'text' at column 'x' of 'b', highlighting the bytes whose
    // offsets (plus 'offset') are in 'positions'. Returns the next column.
    int drawText( TDrawBuffer &b, int x, TStringView text, size_t offset,
                  const std::vector<size_t> &positions, TColorAttr normal, TColorAttr highlight );
};

int FinderList::drawText( TDrawBuffer &b, int x, TStringView text, size_t offset,
                          const std::vector<size_t> &positions, TColorAttr normal, TColorAttr highlight )
{
    size_t i = 0;
    while (i < text.size() && x < size.x - 1)
    {
        size_t j = i, width = 0;
        if (!TText::next(text, j, width))
            break;
        bool matched = std::binary_search(positions.begin(), positions.end(), offset + i);
        x += b.moveStr(x, text.substr(i, j - i), matched ? highlight : normal, size.x - 1 - x);
        i = j;
    }
    return x;
}

void FinderList::draw()
{
    TColorAttr normal = getColor(1), focusedColor = getColor(3);
    std::vector<size_t> positions;
    for (int y = 0; y < size.y; ++y)
    {
        int item = topItem + y;
        TColorAttr color = item == focused && range > 0 ? focusedColor : normal;
        TColorAttr highlight = color;
        highlight.setStyle(slBold | slUnderline);
        TDrawBuffer b;
        b.moveChar(0, ' ', color, size.x);
        if (item < range)
        {
            const std::string &path = paths[results[item].index];
            if (!query.empty())
                turbo::fuzzy::score(query, path, &positions);
            // The file name first, then its directory.
            size_t slash = path.find_last_of('/');
            size_t nameStart = slash == std::string::npos ? 0 : slash + 1;
            TStringView name = TStringView(path).substr(nameStart);
            int x = drawText(b, 1, name, nameStart, positions, color, highlight);
            if (nameStart > 0)
            {
                x = std::max(x + 2, std::min(size.x / 2, 32));
                drawText(b, x, TStringView(path).substr(0, nameStart - 1), 0, positions, color, highlight);
            }
        }
        else if (y == 0 && range == 0)
            b.moveStr(1, paths.empty() ? "No files" : "No matching files", normal);
        writeLine(0, y, size.x, 1, b);
    }
}

class FinderDialog : public TDialog
{
public:

    FinderDialog(const TRect &bounds, const std::vector<std::string> &paths) noexcept :
        TWindowInit(&initFrame),
        TDialog(bounds, "Go to File")
    {
        TRect r = getExtent().grow(-2, -1);
        input = new TInputLine(TRect(r.a.x, r.a.y, r.b.x, r.a.y + 1), 256);
        insert(input);
        auto *vsb = new TScrollBar(TRect(size.x - 1, r.a.y + 2, size.x, size.y - 1));
        insert(vsb);
        list = new FinderList(TRect(1, r.a.y + 2, size.x - 1, size.y - 1), vsb, paths);
        insert(list);
        list->search({});
        input->select();
    }

    const std::string *current() const noexcept { return list->current(); }

    void handleEvent(TEvent &ev) override
    {
        // Moving through the list while the focus stays in the input line.
        if (ev.what == evKeyDown)
            switch (ev.keyDown.keyCode)
            {
                case kbUp: case kbDown: case kbPgUp: case kbPgDn: case kbCtrlPgUp: case kbCtrlPgDn:
                    list->handleEvent(ev);
                    return;
                case kbEnter:
                    if (list->current())
                        endModal(cmOK);
                    clearEvent(ev);
                    return;
            }
        TDialog::handleEvent(ev);
        std::string text = input->data;
        if (text != list->query)
            list->search(std::move(text));
    }

private:

    TInputLine *input;
    FinderList *list;
};

std::string execute(TGroup &owner, const std::string &root, const std::vector<std::string> &paths)
{
    // Near the top, like the command palettes of other editors.
    TRect r = owner.getExtent();
    int width = std::min(r.b.x - r.a.x - 4, 90);
    int height = std::min(r.b.y - r.a.y - 2, 22);
    r.a.x = (r.b.x - width) / 2;
    r.b.x = r.a.x + width;
    r.a.y += 1;
    r.b.y = r.a.y + height;
    auto *dialog = new FinderDialog(r, paths);
    std::string chosen;
    if (owner.execView(dialog) == cmOK)
        if (auto *path = dialog->current())
            chosen = (fs::path(root) / *path).string();
    TObject::destroy(dialog);
    return chosen;
}

} // namespace filefinder
