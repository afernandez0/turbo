#ifndef TURBO_LSP_PROCESS_H
#define TURBO_LSP_PROCESS_H

#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <sys/types.h>

namespace turbo {
namespace lsp {

// A child process with piped stdin, stdout and stderr (POSIX only).
//
// The child runs in its own session, so that it doesn't receive signals meant
// for the terminal's foreground process group (e.g. Ctrl+C while turbo is
// suspended), and it never writes to the terminal directly.
class Process
{
public:

    // Spawns 'argv[0]', searching it in 'PATH' if it contains no slashes.
    // 'cwd' may be empty. Returns null and fills 'error' on failure.
    static std::unique_ptr<Process> spawn( const std::vector<std::string> &argv,
                                           const std::string &cwd,
                                           std::string &error ) noexcept;

    // Closes the pipes and kills the process if it is still running.
    ~Process();

    // Blocking. Returns false if the pipe was closed.
    bool write(std::string_view data) noexcept;
    // Blocking. Return the number of bytes read, 0 on EOF and -1 on error or
    // after 'cancelReads' has been invoked. Thread-safe.
    ssize_t readStdout(char *buf, size_t size) noexcept;
    ssize_t readStderr(char *buf, size_t size) noexcept;
    // Makes current and future reads return -1. Thread-safe.
    void cancelReads() noexcept;

    void closeStdin() noexcept;
    // Waits up to 'timeoutMs' for the process to exit. Returns whether it exited.
    bool waitForExit(int timeoutMs) noexcept;
    // Sends SIGTERM to the process group, waits up to 'timeoutMs', then sends SIGKILL.
    void terminate(int timeoutMs) noexcept;

    bool exited() noexcept;
    // After 'exited' returned true: the exit status, or -1 if the process was
    // killed by a signal (or its status is unknown).
    int exitStatus() const noexcept { return status; }
    pid_t pid() const noexcept { return childPid; }

    // Returns the full path of 'name' as found in 'PATH', or an empty string.
    static std::string findExecutable(const std::string &name) noexcept;

private:

    pid_t childPid {-1};
    bool reaped {false};
    int status {-1};
    int stdinFd {-1}, stdoutFd {-1}, stderrFd {-1};
    int cancelFds[2] {-1, -1};

    ssize_t readFd(int fd, char *buf, size_t size) noexcept;

    Process() noexcept = default;
};

} // namespace lsp
} // namespace turbo

#endif // TURBO_LSP_PROCESS_H
