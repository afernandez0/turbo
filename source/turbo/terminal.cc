#ifdef TURBO_HAVE_TERMINAL

#include <tvterm/termctrl.h>
#include <tvterm/vtermemu.h>

#include "terminal.h"
#include "appcmds.h"
#include <limits.h>
#include <unistd.h>

const tvterm::TVTermConstants TerminalWindow::consts =
{
    cmCheckTerminalUpdates,
    cmTerminalUpdated,
    cmTermCopySelection,
    cmTermCancelSelection,
    cmTermGrabInput,
    cmTermReleaseInput,
    cmTermStartSelection,
    hcTermInputGrabbed,
    hcTermSelecting,
};

TerminalWindow::TerminalWindow(const TRect &bounds, tvterm::TerminalController &termCtrl) noexcept :
    TWindowInit(&initFrame),
    Super(bounds, termCtrl, consts)
{
}

// 'TerminalController::create' wants a function, not a closure.
static std::string lastError;

static void onTermError(const char *reason)
{
    lastError = reason ? reason : "unknown error";
}

TerminalWindow *TerminalWindow::create(const TRect &bounds, const std::string &dir, std::string &error) noexcept
{
    // The shell inherits the working directory when it is forked.
    char oldDir[PATH_MAX] = {};
    bool haveOldDir = getcwd(oldDir, sizeof(oldDir)) != nullptr;
    if (!dir.empty() && chdir(dir.c_str()) != 0)
    {
        error = "cannot enter '" + dir + "'";
        return nullptr;
    }
    lastError.clear();
    tvterm::VTermEmulatorFactory factory;
    auto *termCtrl = tvterm::TerminalController::create(viewSize(bounds), factory, onTermError);
    if (haveOldDir)
        (void) !chdir(oldDir);
    if (!termCtrl)
    {
        error = lastError.empty() ? "cannot start the shell" : lastError;
        return nullptr;
    }
    return new TerminalWindow(bounds, *termCtrl);
}

void TerminalWindow::close()
{
    if (onClose)
        onClose();
    Super::close();
}

void TerminalWindow::shutDown()
{
    onClose = nullptr;
    Super::shutDown();
}

#endif // TURBO_HAVE_TERMINAL
