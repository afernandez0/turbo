#define Uses_MsgBox
#include <tvision/tv.h>

#include "editor.h"
#include "editwindow.h"

Settings::Editor TurboEditor::defaults;

void TurboEditor::onFilePathSet() noexcept
{
    bool noLastLanguage = !language;
    super::onFilePathSet();
    if (noLastLanguage && language && defaults.lineNumbers)
        lineNumbers.setState(true);
}

void TurboEditor::applyTabs(const Settings::Editor &settings) noexcept
{
    turbo::call(scintilla, SCI_SETUSETABS, !settings.useSpaces, 0U);
    turbo::call(scintilla, SCI_SETINDENT, settings.indentWidth, 0U);
    turbo::call(scintilla, SCI_SETTABWIDTH, settings.tabWidth, 0U);
}

ushort TurboFileDialogs::confirmSaveUntitled(turbo::FileEditor &editor) noexcept
{
    if (auto *window = (EditorWindow *) editor.parent)
    {
        auto *title = window->formatTitle(EditorWindow::tfNoSavePoint);
        return messageBox( mfConfirmation | mfYesNoCancel,
                           "Save '%s'?", title );
    }
    return super::confirmSaveUntitled(editor);
}

void TurboFileDialogs::getOpenPath(TFuncView<bool (const char *)> accept) noexcept
{
    CwdGuard cwd {app.getFileDialogDir()};
    super::getOpenPath(accept);
}

void TurboFileDialogs::getSaveAsPath(turbo::FileEditor &editor, TFuncView<bool (const char *)> accept) noexcept
{
    CwdGuard cwd {app.getFileDialogDir()};
    super::getSaveAsPath(editor, accept);
}

void TurboFileDialogs::getRenamePath(turbo::FileEditor &editor, TFuncView<bool (const char *)> accept) noexcept
{
    CwdGuard cwd {app.getFileDialogDir()};
    super::getRenamePath(editor, accept);
}
