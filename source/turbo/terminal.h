#ifndef TURBO_TERMINAL_H
#define TURBO_TERMINAL_H

#ifdef TURBO_HAVE_TERMINAL

#include <tvterm/termwnd.h>
#include <tvterm/consts.h>

#include <functional>
#include <string>

// A window running the user's shell ($SHELL), based on tvterm.
class TerminalWindow : public tvterm::BasicTerminalWindow
{
    using Super = tvterm::BasicTerminalWindow;

public:

    static const tvterm::TVTermConstants consts;

    // Starts the shell in 'dir' (turbo's working directory is restored
    // afterwards). Returns null and fills 'error' on failure.
    static TerminalWindow *create(const TRect &bounds, const std::string &dir, std::string &error) noexcept;

    // Invoked when the window is closed.
    std::function<void ()> onClose;

    // Whether the shell has exited.
    bool disconnected() const noexcept { return isDisconnected(); }

    void close() override;
    void shutDown() override;

private:

    TerminalWindow(const TRect &bounds, tvterm::TerminalController &termCtrl) noexcept;
};

#endif // TURBO_HAVE_TERMINAL

#endif // TURBO_TERMINAL_H
