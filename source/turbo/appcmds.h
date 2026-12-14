#ifndef TURBO_APPCMDS_H
#define TURBO_APPCMDS_H

// Commands 0..255 support being disabled while the rest don't. However,
// command ranges 0..99 and 256..999 are reserved by Turbo Vision, so custom
// commands must be defined in the ranges 100..255 and 1000..65535.

enum : ushort
{
    // Commands that can be disabled.
    cmEditorNext = 100,
    cmEditorPrev,
    cmToggleWrap,
    cmToggleLineNums,
    cmSearchPrev,
    cmToggleIndent,
    cmTreeNext,
    cmTreePrev,
    cmCloseEditor,
    cmRename,
    cmSelUppercase,
    cmSelLowercase,
    cmSelCapitalize,
    cmSelSortLines,
    cmSelDuplicateUp,
    cmSelDuplicateDown,
    cmToggleComment,
    cmGoToLine,
    cmReplaceOne,
    cmReplaceAll,
    cmNextDiagnostic,
    cmPrevDiagnostic,
    cmShowDiagnostics,
    cmLspRestart,
    cmGoToDefinition,
    cmGoToDeclaration,
    cmGoToTypeDefinition,
    cmFindReferences,
    cmGoBack,
    cmDocumentSymbols,
    cmWorkspaceSymbols,
    cmShowHover,
    cmSignatureHelp,
    cmShowCompletion,
    cmFormatDocument,
    cmRenameSymbol,
    cmCodeActions,
    cmOpenInclude,
    cmWindowList,
    cmTopicSearch,
    // Terminal commands enabled while a terminal window is focused.
    cmTermGrabInput,
    cmTermReleaseInput,
    cmTermStartSelection,
    cmNoRecentFiles, // Always disabled.
    cmNoRecentProjects, // Always disabled.
    cmCloseProject,
    cmGoToFile,
    cmProjectSettings,
    // Commands that cannot be disabled.
    cmToggleTree = 1000,
    cmStateChanged,
    cmFindFindBox,
    cmFindGoToLineBox,
    cmCloseView ,
    cmSearchIncr,
    cmFindReplaceBox,
    cmClearReplace,
    cmAbout,
    cmFindHelpWindow,
    cmEnvironment,
    cmLspLog,
    cmNewProject,
    cmOpenProject,
    cmOpenTerminal,
    cmCheckTerminalUpdates,
    cmTerminalUpdated,
    cmTermCopySelection,
    cmTermCancelSelection,
    cmCompile,
    cmMake,
    cmRun,
    cmRunArguments,
    cmRunProgram, // After a successful build for Run > Run.
    cmUserScreen,
    cmRepaint,
    cmNextError,
    cmPrevError,
    // File > Open Recent, one per entry (up to 'RecentFiles::maxFiles').
    cmOpenRecent1,
    cmOpenRecentLast = cmOpenRecent1 + 4,
    // File > Open Recent Project, likewise.
    cmOpenRecentProject1,
    cmOpenRecentProjectLast = cmOpenRecentProject1 + 4,
};

// Help contexts.
enum : ushort
{
    hcTermInputGrabbed = 1000,
    hcTermSelecting,
};

// History list ids.
enum : uchar
{
    hiOpenDirectory = 100,
};

#endif // TURBO_APPCMDS_H
