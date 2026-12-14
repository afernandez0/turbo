#define Uses_TEventQueue
#define Uses_TKeys
#define Uses_TEvent
#define Uses_TScrollBar
#include <tvision/tv.h>

#include "compiler.h"
#include <turbo/lsp/process.h>
#include <algorithm>

/////////////////////////////////////////////////////////////////////////
// CompileJob

CompileJob::CompileJob() noexcept = default;

std::unique_ptr<CompileJob> CompileJob::start( const std::string &command, const std::string &dir,
                                               std::function<void ()> wakeUp, std::string &error )
{
    std::unique_ptr<CompileJob> job {new CompileJob};
    // stderr goes to the same pipe, so that errors stay next to their context.
    job->process = turbo::lsp::Process::spawn({"/bin/sh", "-c", "exec 2>&1\n" + command}, dir, error);
    if (!job->process)
        return nullptr;
    job->process->closeStdin();
    job->reader = std::thread([j = job.get(), wakeUp = std::move(wakeUp)] { j->read(wakeUp); });
    return job;
}

CompileJob::~CompileJob()
{
    process->terminate(500);
    process->cancelReads();
    if (reader.joinable())
        reader.join();
}

void CompileJob::read(std::function<void ()> wakeUp)
{
    std::string partial;
    char buf[4096];
    ssize_t n;
    while ((n = process->readStdout(buf, sizeof(buf))) > 0)
    {
        partial.append(buf, n);
        std::vector<std::string> complete;
        size_t start = 0, eol;
        while ((eol = partial.find('\n', start)) != std::string::npos)
        {
            complete.push_back(partial.substr(start, eol - start));
            start = eol + 1;
        }
        partial.erase(0, start);
        if (!complete.empty())
        {
            std::lock_guard<std::mutex> lock(mutex);
            for (auto &line : complete)
                lines.push_back(std::move(line));
        }
        wakeUp();
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!partial.empty())
            lines.push_back(std::move(partial));
        eof = true;
    }
    wakeUp();
}

std::vector<std::string> CompileJob::takeLines()
{
    std::lock_guard<std::mutex> lock(mutex);
    return std::exchange(lines, {});
}

bool CompileJob::finished() noexcept
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!eof || !lines.empty())
            return false;
    }
    return process->exited();
}

int CompileJob::exitStatus() const noexcept
{
    return process->exitStatus();
}

/////////////////////////////////////////////////////////////////////////
// CompilerListView

class CompilerListView : public TListViewer
{
public:

    CompilerListView(const TRect &bounds, TScrollBar *h, TScrollBar *v, CompilerWindow &w) noexcept :
        TListViewer(bounds, 1, h, v),
        window(w)
    {
    }

    void getText(char *dest, short item, short maxLen) override
    {
        strnzcpy(dest, window.entries[item].text, maxLen);
    }

    void selectItem(short item) override
    {
        window.choose(item);
    }

    void handleEvent(TEvent &ev) override
    {
        if (ev.what == evKeyDown && ev.keyDown.keyCode == kbEnter && range > 0)
        {
            window.choose(focused);
            clearEvent(ev);
            return;
        }
        TListViewer::handleEvent(ev);
    }

    // To be invoked after entries are added or removed.
    void update(bool followEnd)
    {
        int width = 0;
        for (auto &e : window.entries)
            width = std::max(width, (int) strwidth(e.text));
        if (hScrollBar)
            hScrollBar->setRange(0, std::max(0, width - size.x + 2));
        setRange(window.entries.size());
        if (followEnd && range > 0)
            focusItemNum(range - 1);
        drawView();
    }

private:

    CompilerWindow &window;
};

/////////////////////////////////////////////////////////////////////////
// CompilerWindow

CompilerWindow::CompilerWindow(const TRect &bounds, std::function<void (const Entry &)> aJumpTo) noexcept :
    TWindowInit(&initFrame),
    TWindow(bounds, "Compiler Messages", wnNoNumber),
    jumpTo(std::move(aJumpTo))
{
    auto *h = standardScrollBar(sbHorizontal | sbHandleKeyboard);
    auto *v = standardScrollBar(sbVertical | sbHandleKeyboard);
    list = new CompilerListView(getExtent().grow(-1, -1), h, v, *this);
    list->growMode = gfGrowHiX | gfGrowHiY;
    insert(list);
}

CompilerWindow::~CompilerWindow()
{
}

void CompilerWindow::shutDown()
{
    job.reset();
    list = nullptr;
    TWindow::shutDown();
}

void CompilerWindow::close()
{
    if (valid(cmClose))
    {
        job.reset();
        if (onClose)
            onClose();
        TWindow::close();
    }
}

bool CompilerWindow::compile( const std::string &command, const std::string &dir, std::string &error,
                              std::function<void (int status)> aDone )
{
    job.reset();
    done = std::move(aDone);
    entries.clear();
    current = -1;
    parser = std::make_unique<turbo::CompilerOutputParser>(dir);
    job = CompileJob::start(command, dir, [] { TEventQueue::wakeUp(); }, error);
    if (job)
    {
        addLine("Compiling: " + command, false);
        addLine("In: " + dir, false);
    }
    list->update(true);
    return job != nullptr;
}

void CompilerWindow::addLine(std::string text, bool parse)
{
    text = turbo::stripTerminalCodes(text);
    turbo::CompilerMessage message;
    if (parse && parser)
        message = parser->parse(text);
    entries.push_back({std::move(text), std::move(message)});
}

void CompilerWindow::idle()
{
    if (!job || !list)
        return;
    auto lines = job->takeLines();
    // Follow the output while the last line is selected.
    bool followEnd = list->range == 0 || list->focused == list->range - 1;
    for (auto &line : lines)
        addLine(std::move(line));
    if (job->finished())
    {
        auto count = [&] (turbo::CompilerMessage::Kind kind) {
            return std::to_string(std::count_if(entries.begin(), entries.end(), [&] (auto &e) {
                return e.message.kind == kind && e.message.hasLocation();
            }));
        };
        int status = job->exitStatus();
        std::string summary = status == 0 ? "Success" :
                              status > 0  ? "Failed with exit status " + std::to_string(status) :
                                            "Stopped";
        addLine( summary + ": " + count(turbo::CompilerMessage::Error) + " error(s), " +
                 count(turbo::CompilerMessage::Warning) + " warning(s).", false );
        job.reset();
        list->update(followEnd);
        if (auto then = std::exchange(done, {}))
            then(status);
        return;
    }
    if (!lines.empty())
        list->update(followEnd);
}

void CompilerWindow::choose(int index)
{
    if (0 <= index && index < (int) entries.size() && entries[index].message.hasLocation() && jumpTo)
    {
        current = index;
        jumpTo(entries[index]);
    }
}

bool CompilerWindow::goToError(bool forward)
{
    if (!list)
        return false;
    int n = entries.size();
    int start = current >= 0 ? current : forward ? -1 : n;
    for (int i = start + (forward ? 1 : -1); 0 <= i && i < n; i += forward ? 1 : -1)
        if (entries[i].message.isError())
        {
            list->focusItemNum(i);
            choose(i);
            return true;
        }
    return false;
}
