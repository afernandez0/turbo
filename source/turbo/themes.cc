#include <tvision/tv.h>

#include "themes.h"
#include "settings.h"
#include <string>
#include <stdlib.h>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

static constexpr Theme themeList[] =
{
    {"classic",   "Classic (16 colors)", &turbo::schemeDefault,   &turbo::windowSchemeDefault,   nullptr},
    {"lightplus", "Light+",              &turbo::schemeLightPlus, &turbo::windowSchemeLightPlus, nullptr},
    {"emacs",     "Emacs",               &turbo::schemeEmacs,     &turbo::windowSchemeEmacs,     nullptr},
    // An orange cursor, which stands out on the blue background.
    {"turbocpp",  "Turbo C++",           &turbo::schemeTurboCpp,  &turbo::windowSchemeTurboCpp,  "#FFAA00"},
};

extern const TSpan<const Theme> themes = themeList;

static const Theme &defaultTheme = themeList[1];

static const Theme *findTheme(TStringView id) noexcept
{
    for (const auto &theme : themes)
        if (theme.id == id)
            return &theme;
    return nullptr;
}

const Theme &loadTheme() noexcept
{
    if (const char *env = getenv("TURBO_THEME"))
        if (auto *theme = findTheme(env))
            return *theme;
    // Problems in the file are reported when the language servers' settings
    // are loaded.
    std::vector<std::string> warnings;
    if (auto *theme = findTheme(Settings::load(warnings).theme))
        return *theme;
    return defaultTheme;
}

void setTerminalCursorColor(const char *color) noexcept
{
#ifndef _WIN32
    // Where Turbo Vision draws, too. OSC 12 sets the color and OSC 112
    // restores it (xterm, iTerm2, kitty, WezTerm, VTE, Alacritty...).
    int fd = open("/dev/tty", O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return;
    std::string seq = color ? std::string("\x1B]12;") + color + "\x1B\\" : std::string("\x1B]112\x1B\\");
    (void) !write(fd, seq.data(), seq.size());
    close(fd);
#else
    (void) color;
#endif
}

bool saveTheme(const Theme &theme) noexcept
{
    return Settings::set("theme", std::string(theme.id.data(), theme.id.size()));
}
