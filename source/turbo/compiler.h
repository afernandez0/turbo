#ifndef TURBO_COMPILER_H
#define TURBO_COMPILER_H

#define Uses_TWindow
#define Uses_TListViewer
#include <tvision/tv.h>

#include <turbo/compilermessages.h>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace turbo { namespace lsp { class Process; } }

// Runs a shell command in the background and collects its output (stdout
// and stderr together) line by line.
class CompileJob
{
public:

    // 'wakeUp' is invoked from another thread when there is new output.
    // Returns null and fills 'error' on failure.
    static std::unique_ptr<CompileJob> start( const std::string &command, const std::string &dir,
                                              std::function<void ()> wakeUp, std::string &error );
    // Kills the command if it is still running.
    ~CompileJob();

    // The complete lines received since the last invocation.
    std::vector<std::string> takeLines();
    // Whether the command exited and all of its output was taken.
    bool finished() noexcept;
    // After 'finished' returned true. -1 if it was killed by a signal.
    int exitStatus() const noexcept;

private:

    std::unique_ptr<turbo::lsp::Process> process;
    std::thread reader;
    std::mutex mutex;
    std::vector<std::string> lines; // Guarded by 'mutex'.
    bool eof {false};               // Guarded by 'mutex'.

    CompileJob() noexcept;
    void read(std::function<void ()> wakeUp);
};

class CompilerListView;

// The output of Run > Compile, at the bottom of the screen. Messages with a
// location open the file at that line when chosen.
class CompilerWindow : public TWindow
{
public:

    struct Entry
    {
        std::string text;
        turbo::CompilerMessage message;
    };

    // 'jumpTo' opens the location of an entry.
    CompilerWindow(const TRect &bounds, std::function<void (const Entry &)> jumpTo) noexcept;
    ~CompilerWindow();

    // Starts 'command' in 'dir', replacing the current output. Returns false
    // and fills 'error' if it could not be run. 'done', if any, receives
    // the exit status once it finishes (-1 if it was stopped), from 'idle'.
    bool compile( const std::string &command, const std::string &dir, std::string &error,
                  std::function<void (int status)> done = {} );
    // To be invoked from 'TApplication::idle'.
    void idle();

    // Selects the next (or previous) error and opens its location. Returns
    // false if there is none.
    bool goToError(bool forward);

    void shutDown() override;
    void close() override;

    // Invoked when the window is closed by the user.
    std::function<void ()> onClose;

private:

    CompilerListView *list;
    std::vector<Entry> entries;
    std::unique_ptr<CompileJob> job;
    std::unique_ptr<turbo::CompilerOutputParser> parser;
    std::function<void (const Entry &)> jumpTo;
    std::function<void (int status)> done;
    // The entry last opened, or -1 if none since the last compilation, so
    // that 'Next Error' starts at the first one and 'Previous Error' at the
    // last one.
    int current {-1};

    void addLine(std::string text, bool parse = true);
    void choose(int index);

    friend class CompilerListView;
};

#endif // TURBO_COMPILER_H
