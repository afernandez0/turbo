#ifndef TURBO_THEMES_H
#define TURBO_THEMES_H

#define Uses_TGroup
#include <tvision/tv.h>

#include <turbo/styles.h>
#include <turbo/basicwindow.h>

struct Theme
{
    TStringView id; // Stored in the configuration file.
    TStringView name; // Shown to the user.
    const turbo::ColorScheme *editor;
    const turbo::WindowColorScheme *window;
    // The color of the terminal's cursor (e.g. "#FFFF55"), or null to keep
    // the terminal's own.
    const char *cursorColor;
};

extern const TSpan<const Theme> themes;

// Asks the terminal to draw its cursor in 'color' (e.g. "#FFFF55"), or in
// its own color if null. Terminals that don't support it ignore it.
void setTerminalCursorColor(const char *color) noexcept;

// Returns the theme to use at startup, in order of precedence: the one
// named by the 'TURBO_THEME' environment variable, the one in
// 'settings.json', or the default one ('lightplus').
const Theme &loadTheme() noexcept;

// Stores 'theme' in 'settings.json'. Returns whether it succeeded.
bool saveTheme(const Theme &theme) noexcept;

#endif // TURBO_THEMES_H
