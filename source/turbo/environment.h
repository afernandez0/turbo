#ifndef TURBO_ENVIRONMENT_H
#define TURBO_ENVIRONMENT_H

#include "settings.h"

class TGroup;

// The settings of the Options > Environment dialog.
struct EnvironmentOptions
{
    Settings::Editor editor;
    bool lspEnabled {true};
    bool lspAutoCompletion {true};
    size_t theme {0}; // Index in 'themes'.
};

// Shows the dialog with 'options', and updates them if OK is chosen.
// Returns whether it was.
bool executeEnvironmentDialog(TGroup &owner, EnvironmentOptions &options) noexcept;

#endif // TURBO_ENVIRONMENT_H
