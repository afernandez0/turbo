#define Uses_TDialog
#define Uses_TCheckBoxes
#define Uses_TRadioButtons
#define Uses_TInputLine
#define Uses_TLabel
#define Uses_TButton
#define Uses_TStaticText
#define Uses_TSItem
#define Uses_TRangeValidator
#include <tvision/tv.h>

#include "environment.h"
#include "themes.h"
#include <stdio.h>
#include <stdlib.h>

// The bits of the check boxes.
enum : ushort
{
    edLineNumbers = 0x1,
    edLineWrapping = 0x2,
    edAutoIndent = 0x4,
    lsEnabled = 0x1,
    lsAutoCompletion = 0x2,
};

static TInputLine *widthInput(const TRect &bounds, int value) noexcept
{
    auto *input = new TInputLine(bounds, 2, new TRangeValidator(1, 16));
    char text[8];
    snprintf(text, sizeof(text), "%d", value);
    input->setData(text);
    return input;
}

static int widthOf(TInputLine *input, int fallback) noexcept
{
    int value = atoi(input->data);
    return 1 <= value && value <= 16 ? value : fallback;
}

bool executeEnvironmentDialog(TGroup &owner, EnvironmentOptions &options) noexcept
{
    int themeRows = (int) themes.size();
    int height = 15 + (themeRows > 3 ? themeRows - 3 : 0);
    auto *dialog = new TDialog(TRect(0, 0, 60, height), "Environment");
    dialog->options |= ofCentered;

    // Editor (left) and Tabs (right).
    auto *editor = new TCheckBoxes( TRect(3, 3, 26, 6),
        new TSItem( "Line ~n~umbers",
        new TSItem( "Line ~w~rapping",
        new TSItem( "~A~uto indent", nullptr ))) );
    dialog->insert(editor);
    dialog->insert(new TLabel(TRect(2, 2, 26, 3), "Editor (new files)", editor));

    auto *tabWidth = widthInput(TRect(44, 3, 49, 4), options.editor.tabWidth);
    dialog->insert(tabWidth);
    dialog->insert(new TLabel(TRect(28, 3, 43, 4), "~T~ab width", tabWidth));
    auto *indentWidth = widthInput(TRect(44, 4, 49, 5), options.editor.indentWidth);
    dialog->insert(indentWidth);
    dialog->insert(new TLabel(TRect(28, 4, 43, 5), "In~d~ent width", indentWidth));
    auto *spaces = new TCheckBoxes(TRect(29, 5, 57, 6), new TSItem("Indent with ~s~paces", nullptr));
    dialog->insert(spaces);
    dialog->insert(new TStaticText(TRect(28, 2, 57, 3), "Tabs"));

    // Language servers (left) and Theme (right).
    auto *lsp = new TCheckBoxes( TRect(3, 8, 26, 10),
        new TSItem( "~E~nabled",
        new TSItem( "Auto ~c~ompletion", nullptr )) );
    dialog->insert(lsp);
    dialog->insert(new TLabel(TRect(2, 7, 26, 8), "Language servers", lsp));
    dialog->insert(new TStaticText(TRect(3, 10, 26, 12), "Enabled applies after\nrestarting Turbo."));

    TSItem *themeItems = nullptr;
    for (size_t i = themes.size(); i-- > 0;)
        themeItems = new TSItem(themes[i].name, themeItems);
    auto *theme = new TRadioButtons(TRect(29, 8, 57, 8 + themeRows), themeItems);
    dialog->insert(theme);
    dialog->insert(new TLabel(TRect(28, 7, 57, 8), "T~h~eme", theme));

    int buttons = height - 3;
    dialog->insert(new TButton(TRect(18, buttons, 28, buttons + 2), "O~K~", cmOK, bfDefault));
    dialog->insert(new TButton(TRect(31, buttons, 41, buttons + 2), "Cancel", cmCancel, bfNormal));

    ushort value = (options.editor.lineNumbers ? edLineNumbers : 0) |
                   (options.editor.lineWrapping ? edLineWrapping : 0) |
                   (options.editor.autoIndent ? edAutoIndent : 0);
    editor->setData(&value);
    value = options.editor.useSpaces;
    spaces->setData(&value);
    value = (options.lspEnabled ? lsEnabled : 0) | (options.lspAutoCompletion ? lsAutoCompletion : 0);
    lsp->setData(&value);
    value = (ushort) options.theme;
    theme->setData(&value);
    editor->select();

    bool ok = owner.execView(dialog) == cmOK;
    if (ok)
    {
        editor->getData(&value);
        options.editor.lineNumbers = value & edLineNumbers;
        options.editor.lineWrapping = value & edLineWrapping;
        options.editor.autoIndent = value & edAutoIndent;
        spaces->getData(&value);
        options.editor.useSpaces = value & 1;
        options.editor.tabWidth = widthOf(tabWidth, options.editor.tabWidth);
        options.editor.indentWidth = widthOf(indentWidth, options.editor.indentWidth);
        lsp->getData(&value);
        options.lspEnabled = value & lsEnabled;
        options.lspAutoCompletion = value & lsAutoCompletion;
        theme->getData(&value);
        options.theme = value;
    }
    TObject::destroy(dialog);
    return ok;
}
