#ifndef TURBO_HELP_H
#define TURBO_HELP_H

#include <string>
#include <vector>

class TGroup;

class TurboHelp
{
public:

    struct Paragraph
    {
        std::string text; // Lines end with '\n'.
        bool wrap; // Whether long lines are wrapped (prose) or not (code).
    };

    static void executeAboutDialog(TGroup &owner) noexcept;
    static void showOrFocusHelpWindow(TGroup &owner) noexcept;
    // Shows 'paragraphs' in a help window titled 'title', replacing the
    // previous one, if any (e.g. for Help > Topic Search).
    static void showTopic( TGroup &owner, const std::string &title,
                           const std::vector<Paragraph> &paragraphs ) noexcept;
};

#endif // TURBO_HELP_H
