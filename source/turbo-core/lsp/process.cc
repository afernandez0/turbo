#include <turbo/lsp/process.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

namespace turbo {
namespace lsp {

static void closeFd(int &fd) noexcept
{
    if (fd >= 0)
    {
        ::close(fd);
        fd = -1;
    }
}

static bool makePipe(int fds[2]) noexcept
{
    if (::pipe(fds) != 0)
        return false;
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    return true;
}

static void ignoreSigPipe() noexcept
{
    // Writing to a server that has exited must not kill turbo.
    struct sigaction sa;
    if (sigaction(SIGPIPE, nullptr, &sa) == 0 && sa.sa_handler == SIG_DFL)
    {
        sa.sa_handler = SIG_IGN;
        sigaction(SIGPIPE, &sa, nullptr);
    }
}

std::string Process::findExecutable(const std::string &name) noexcept
{
    auto isExecutable = [] (const std::string &path) {
        struct stat st;
        return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && access(path.c_str(), X_OK) == 0;
    };
    if (name.empty())
        return {};
    if (name.find('/') != std::string::npos)
        return isExecutable(name) ? name : std::string();
    const char *path = getenv("PATH");
    std::string_view dirs = path ? path : "/usr/local/bin:/usr/bin:/bin";
    while (true)
    {
        size_t end = dirs.find(':');
        std::string_view dir = dirs.substr(0, end);
        std::string candidate = std::string(dir.empty() ? "." : dir) + "/" + name;
        if (isExecutable(candidate))
            return candidate;
        if (end == std::string_view::npos)
            break;
        dirs = dirs.substr(end + 1);
    }
    return {};
}

std::unique_ptr<Process> Process::spawn( const std::vector<std::string> &argv,
                                         const std::string &cwd,
                                         std::string &error ) noexcept
{
    if (argv.empty())
    {
        error = "empty command";
        return nullptr;
    }
    std::string exe = findExecutable(argv[0]);
    if (exe.empty())
    {
        error = "'" + argv[0] + "' not found in PATH";
        return nullptr;
    }

    // Everything the child needs is prepared before 'fork', because only
    // async-signal-safe functions may be invoked in the child.
    std::vector<char *> cargv;
    for (auto &arg : argv)
        cargv.push_back(const_cast<char *>(arg.c_str()));
    cargv.push_back(nullptr);
    long maxFd = sysconf(_SC_OPEN_MAX);
    if (maxFd < 0 || maxFd > 4096)
        maxFd = 4096;

    int in[2], out[2], err[2], status[2];
    if (!makePipe(in))
    {
        error = strerror(errno);
        return nullptr;
    }
    if (!makePipe(out))
    {
        error = strerror(errno);
        ::close(in[0]); ::close(in[1]);
        return nullptr;
    }
    if (!makePipe(err))
    {
        error = strerror(errno);
        ::close(in[0]); ::close(in[1]); ::close(out[0]); ::close(out[1]);
        return nullptr;
    }
    // Reports 'exec' failures: it gets closed without being written to on success.
    if (!makePipe(status))
    {
        error = strerror(errno);
        ::close(in[0]); ::close(in[1]); ::close(out[0]); ::close(out[1]);
        ::close(err[0]); ::close(err[1]);
        return nullptr;
    }

    ignoreSigPipe();

    pid_t pid = fork();
    if (pid == 0)
    {
        setsid();
        dup2(in[0], STDIN_FILENO);
        dup2(out[1], STDOUT_FILENO);
        dup2(err[1], STDERR_FILENO);
        for (int fd = STDERR_FILENO + 1; fd < maxFd; ++fd)
            if (fd != status[1])
                ::close(fd);
        signal(SIGPIPE, SIG_DFL);
        if (!cwd.empty() && chdir(cwd.c_str()) != 0)
        {
            int e = errno;
            (void) !::write(status[1], &e, sizeof(e));
            _exit(127);
        }
        execv(exe.c_str(), cargv.data());
        int e = errno;
        (void) !::write(status[1], &e, sizeof(e));
        _exit(127);
    }

    ::close(in[0]);
    ::close(out[1]);
    ::close(err[1]);
    ::close(status[1]);

    if (pid < 0)
    {
        error = strerror(errno);
        ::close(in[1]); ::close(out[0]); ::close(err[0]); ::close(status[0]);
        return nullptr;
    }

    int childErrno = 0;
    ssize_t n;
    do
        n = ::read(status[0], &childErrno, sizeof(childErrno));
    while (n < 0 && errno == EINTR);
    ::close(status[0]);

    std::unique_ptr<Process> p {new Process};
    if (!makePipe(p->cancelFds))
        p->cancelFds[0] = p->cancelFds[1] = -1;
    p->childPid = pid;
    p->stdinFd = in[1];
    p->stdoutFd = out[0];
    p->stderrFd = err[0];
    if (n == sizeof(childErrno))
    {
        error = "cannot run '" + exe + "': " + strerror(childErrno);
        p->waitForExit(1000);
        return nullptr;
    }
    return p;
}

Process::~Process()
{
    closeStdin();
    if (!exited())
        terminate(500);
    closeFd(stdoutFd);
    closeFd(stderrFd);
    closeFd(cancelFds[0]);
    closeFd(cancelFds[1]);
}

bool Process::write(std::string_view data) noexcept
{
    while (!data.empty())
    {
        if (stdinFd < 0)
            return false;
        ssize_t n = ::write(stdinFd, data.data(), data.size());
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            return false;
        }
        data.remove_prefix(n);
    }
    return true;
}

ssize_t Process::readFd(int fd, char *buf, size_t size) noexcept
{
    if (fd < 0)
        return -1;
    struct pollfd fds[2] = {{fd, POLLIN, 0}, {cancelFds[0], POLLIN, 0}};
    while (true)
    {
        int r = poll(fds, cancelFds[0] >= 0 ? 2 : 1, -1);
        if (r < 0)
        {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (cancelFds[0] >= 0 && fds[1].revents)
            return -1;
        if (fds[0].revents)
            break;
    }
    ssize_t n;
    do
        n = ::read(fd, buf, size);
    while (n < 0 && errno == EINTR);
    return n;
}

void Process::cancelReads() noexcept
{
    if (cancelFds[1] >= 0)
    {
        char c = 0;
        (void) !::write(cancelFds[1], &c, 1);
    }
}

ssize_t Process::readStdout(char *buf, size_t size) noexcept
{
    return readFd(stdoutFd, buf, size);
}

ssize_t Process::readStderr(char *buf, size_t size) noexcept
{
    return readFd(stderrFd, buf, size);
}

void Process::closeStdin() noexcept
{
    closeFd(stdinFd);
}

bool Process::exited() noexcept
{
    if (!reaped && childPid > 0)
    {
        int wstatus;
        pid_t r = waitpid(childPid, &wstatus, WNOHANG);
        if (r == childPid && WIFEXITED(wstatus))
            status = WEXITSTATUS(wstatus);
        if (r == childPid || (r < 0 && errno == ECHILD))
            reaped = true;
    }
    return reaped || childPid <= 0;
}

bool Process::waitForExit(int timeoutMs) noexcept
{
    const struct timespec step {0, 10 * 1000 * 1000};
    for (int elapsed = 0; ; elapsed += 10)
    {
        if (exited())
            return true;
        if (elapsed >= timeoutMs)
            return false;
        nanosleep(&step, nullptr);
    }
}

void Process::terminate(int timeoutMs) noexcept
{
    if (exited())
        return;
    // The child is the leader of its own process group (see 'setsid').
    kill(-childPid, SIGTERM);
    if (!waitForExit(timeoutMs))
    {
        kill(-childPid, SIGKILL);
        waitForExit(1000);
    }
}

} // namespace lsp
} // namespace turbo
