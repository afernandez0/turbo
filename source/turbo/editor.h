#ifndef TURBO_APP_EDITOR_H
#define TURBO_APP_EDITOR_H

#include <turbo/fileeditor.h>
#include "settings.h"

struct EditorWindowParent;

class TurboFileDialogs : public turbo::ShowAllDialogs
{
    using super = turbo::ShowAllDialogs;

    EditorWindowParent &app;

    ushort confirmSaveUntitled(turbo::FileEditor &) noexcept override;
    void getOpenPath(TFuncView<bool (const char *)> accept) noexcept override;
    void getSaveAsPath(turbo::FileEditor &, TFuncView<bool (const char *)> accept) noexcept override;
    void getRenamePath(turbo::FileEditor &, TFuncView<bool (const char *)> accept) noexcept override;

public:

    TurboFileDialogs(EditorWindowParent &aApp) :
        app(aApp)
    {
    }
};

class TurboEditor : public turbo::FileEditor
{
    using super = turbo::FileEditor;

public:

    // The initial state of new editors (see 'settings.json').
    static Settings::Editor defaults;

    template <class... Args>
    TurboEditor(Args&&... args) noexcept :
        super(static_cast<Args&&>(args)...)
    {
        if (language && defaults.lineNumbers)
            lineNumbers.setState(true);
        wrapping.setState(defaults.lineWrapping, scintilla, [] (...) { return false; });
        autoIndent.setState(defaults.autoIndent);
        applyTabs(defaults);
    }

    void onFilePathSet() noexcept override;
    void applyTabs(const Settings::Editor &settings) noexcept;
};

#endif // TURBO_APP_EDITOR_H
