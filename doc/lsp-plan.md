# LSP support in Turbo

Status: Phases 0–6 implemented (2026-10-19).

## Decisions

| Topic | Decision |
|---|---|
| First language servers | C/C++ (`clangd`), Python (`pylsp`, falling back to `pyright-langserver` / `basedpyright-langserver`), Rust (`rust-analyzer`) |
| First deliverable | Phases 0–2: infrastructure, document sync, diagnostics |
| Platforms | macOS and Linux only (no Windows process layer) |
| JSON library | nlohmann/json v3.11.3, as the `deps/json` git submodule (header-only) |

## Constraints found in the codebase

- Scintilla's popup windows (`ListBox`, `Window::SetPosition/Show`, call tips) are stubs in
  `source/turbo-core/platform/`, so completion, hover and signature help (Phases 4–5) need
  Turbo Vision views.
- Scintilla's fine tickers are no-ops, so debouncing uses timestamps checked from `TApplication::idle()`.
- Background threads wake the UI thread with `TEventQueue::wakeUp()`. All Scintilla and Turbo Vision
  calls happen on the main thread.
- Only `INDIC_FULLBOX` indicators are drawable in a cell surface (they go through
  `TScintillaSurface::AlphaRectangle`). Diagnostics use `INDIC_FULLBOX`, with the text style
  (e.g. underline) passed through the indicator's fill alpha. This mirrors the existing hack that
  passes the foreground color through the outline alpha.
- Scintilla documents are UTF-8. The client offers `positionEncoding: ["utf-8", "utf-16"]` (LSP 3.17)
  and converts to and from UTF-16 code units when the server doesn't accept UTF-8.

## Architecture

```
include/turbo/lsp/, source/turbo-core/lsp/   (UI-free, unit-testable)
  process     fork/exec a server with piped stdin/stdout/stderr, in its own session
  jsonrpc     Content-Length framing (MessageReader / frameMessage)
  client      one per (server, workspace root): initialize/initialized handshake,
              request ids -> callbacks, queueing until initialized, replies to
              server->client requests, reader threads, graceful shutdown
  protocol    URI <-> path, UTF-8/UTF-16 position conversion against a Scintilla document
  docsync     document versions + incremental (or full) change tracking from SCN_MODIFIED

source/turbo/
  lspconfig   built-in server table + ~/.config/turbo/lsp.json overrides
  lspmanager  maps editor windows to clients, routes notifications, applies diagnostics,
              diagnostics list, server log, restart
```

### Threading

Each server has two reader threads (stdout and stderr). They push parsed messages and log lines
onto a mutex-protected queue and call `TEventQueue::wakeUp()`. `TurboApp::idle()` calls
`LspManager::idle()`, which empties every client's queue on the main thread. Writes happen on the
main thread.

### Document lifecycle

| Event | Hook | LSP message |
|---|---|---|
| Editor window created | `TurboApp::addEditor` | `didOpen` (after the server is initialized) |
| Text modified | `SCN_MODIFIED` (insert / before-delete) | buffered; `didChange` after 250 ms of inactivity |
| Saved | `EditorWindow` `cmSave`/`cmSaveAs` | `didSave` (pending changes are flushed first) |
| Path or language changed | `TurboApp::handleTitleChange` | `didClose` + `didOpen` |
| Window closed | `TurboApp::removeEditor` | `didClose` |
| App exit | `TurboApp::shutDown` | `shutdown` + `exit`, then SIGTERM/SIGKILL after a timeout |

### Workspace root

Walk up from the file to the nearest root marker (`compile_commands.json`, `compile_flags.txt`,
`Cargo.toml`, `pyproject.toml`, `setup.py`, `.git`, ...). Fall back to the file's directory.
Each (server, root) pair gets one client.

## Configuration: `~/.config/turbo/lsp.json`

Optional. Overrides or extends the built-in table. Keys are server groups, matched by language id.

```json
{
  "enabled": true,
  "servers": {
    "cpp":    { "command": ["clangd", "--background-index"] },
    "python": { "command": ["pyright-langserver", "--stdio"] },
    "rust":   { "command": ["rust-analyzer"], "rootMarkers": ["Cargo.toml", ".git"] }
  }
}
```

## Phases

### Phase 0: Groundwork
- `deps/json` submodule; CMake interface target.
- `Process` (POSIX), `MessageReader` / `frameMessage`, unit tests.

### Phase 1: Client lifecycle and document sync
- `Client` with handshake, request/response routing, a queue until initialized, replies to
  server requests (`workspace/configuration`, `window/workDoneProgress/create`,
  `client/registerCapability`, ...), graceful shutdown.
- `DocumentSync`: incremental sync when the server supports it, full sync otherwise.
- `LspManager` with lazy server start per language and root.
- Code menu: **Restart Language Server**, **Language Server Log**.

### Phase 2: Diagnostics
- `textDocument/publishDiagnostics` → indicators per severity (theme colors: new `ColorScheme`
  entries `sDiagError`, `sDiagWarning`, `sDiagInfo`).
- The diagnostic message under the caret (or the most severe one in its line) is shown in the
  application's status line, after the key hints. (The window's bottom border was the original
  idea, but the horizontal scroll bar covers it while the window is active.)
- Hint-severity diagnostics are ignored: servers mostly use them for related information
  (e.g. rust-analyzer's "expected due to this"), and underlining them is noise.
- Code menu: **Next Diagnostic** (F4), **Previous Diagnostic** (Shift-F4), **Diagnostics...** (list window).
- Deferred: gutter marker. Scintilla margin markers need surface primitives that aren't implemented yet.

### Phase 3: Navigation
- **Go to Definition** (`F12`, or `Alt-.`), **Go to Declaration** (`Ctrl-F12`), **Go to Type Definition** (`Alt-F12`): a single result
  is jumped to; several are shown in a list.
- **Go Back** (`Alt-,`): a stack of up to 100 positions (path + offset), pushed before each jump.
- **Find References** (`Shift-F12`): always a list, with the code at each location (read from the
  open document or from disk).
- **Document Symbols** (`Ctrl-Shift-O`, which only terminals with extended keyboard support can tell from `Ctrl-O`): hierarchical (indented) when the server supports it; the
  symbol at the caret is focused initially.
- **Workspace Symbols** (`Ctrl-T`, which replaces Scintilla's line transposition; `Alt-Up` does the same): asks for a query (prefilled with the word at the caret), then a list.
- Keys: `F12` for definition (the menu moved to `F10`), with the Emacs bindings (`M-.`, `M-,`)
  for definition/back too, and VS Code/JetBrains-like ones for references and symbols.
- Pending changes are sent before each request, so that the server sees the current text.
- Results are parsed by `parseLocations` (`Location`, `Location[]`, `LocationLink[]`) and
  `parseSymbols` (`DocumentSymbol[]`, `SymbolInformation[]`, `WorkspaceSymbol[]`) in turbo-core.
- Responses are matched to documents by id, so they are dropped if the window was closed.
  Lists are shown from `LspManager::idle` (deferred), never from within a client callback,
  because modal views run nested event loops.
- Locations in other files are opened (or focused) through `TurboApp::openOrFocus`.

### Phase 4: Hover and signature help
- `TooltipView` (`source/turbo/tooltip.*`): a frameless, non-selectable view in the desktop,
  placed next to an editor position (`SCI_POINTXFROMPOSITION` / `SCI_POINTYFROMPOSITION` in the
  editor view, converted to desktop coordinates). It is inserted with `ofPreProcess`, so it sees
  Esc before the editor. Text is wrapped at 80 columns; it shrinks to the available space.
- **Show Hover Information** (`Alt-K`, like Vim's `K`; `Ctrl-K` deletes the current line): placed below the word under the caret;
  closed by Esc, a click, caret movement, edits or scrolling. Dropped if the caret moved while
  the request was in flight.
- **Signature Help**: requested when typing one of the server's `triggerCharacters` (or
  `retriggerCharacters` while open), and from the Code menu. While open it is re-requested
  (50 ms after the last change, one request at a time) after edits and caret moves, so the
  active parameter follows the caret, and it closes when the server returns no signatures
  (e.g. after the closing parenthesis). Placed above the caret line; the active parameter is
  highlighted, and long labels are cropped so that it stays visible.
- Typed characters only: pasted text (including fast multi-character input, which Turbo Vision
  treats as a paste) produces no `SCN_CHARADDED` and doesn't trigger signature help.
- turbo-core: `markdownToPlain`, `contentToPlain`, `parseHover`, `parseSignatureHelp` (parameter
  labels as strings or as offsets in the negotiated encoding). The client declares Markdown
  support; without it, rust-analyzer sends lossy plain text.
- Removed tooltips are destroyed from `LspManager::idle`, never from within their own event
  handling, and without redrawing when their window is being destroyed.

### Phase 5: Completion
- `CompletionPopup` (`source/turbo/completionpopup.*`): like `TooltipView`, non-selectable and
  inserted with `ofPreProcess`. It takes only Up/Down/PgUp/PgDn, Enter/Tab (accept) and Esc;
  everything else goes to the editor. Columns: kind, label, detail; a scroll thumb when needed.
- Triggers: `Ctrl-Space` (sent by terminals as NUL, which Turbo Vision reads as `Ctrl-@`) or
  `Alt-/`; the server's `triggerCharacters`; and, unless `"autoCompletion": false`, typing 2+
  identifier characters (100 ms debounce). Pasted text doesn't trigger it.
- The list is filtered and sorted locally (`fuzzyScore`) as the user types, and requested again
  when the server marked it `isIncomplete`. The selection is kept by label across responses.
  It closes when the caret leaves the word, on non-identifier characters, when nothing
  matches, or when the only match is exactly what was typed (so that Enter isn't swallowed).
- Accepting replaces from the start of the item's range (or of the word) up to the caret: the
  end of the server's range refers to the text before what was typed since the request.
  `additionalTextEdits` (includes, imports) are applied in the same undo action.
- `completionItem/resolve` is used when the server supports it and the item has no edits:
  rust-analyzer only offers automatic imports to clients that declare resolve support for
  `additionalTextEdits`. The item is applied when the response arrives (1 s timeout), and
  dropped if the caret left the word meanwhile.
- Snippets are declared unsupported (there are no tab stops to move between); if a server
  sends one anyway, `snippetToText` inserts its text and selects the first placeholder.
- An item command `editor.action.triggerParameterHints` opens signature help.
- turbo-core: `parseCompletion` (with `itemDefaults`), `applyResolvedItem`, `snippetToText`,
  `fuzzyScore`, and `TextEdit`/`applyTextEdits` (for Phase 6 too).

### Phase 6: Edits
- `LspManager::applyWorkspaceEdit`: checks everything first (no file operations, URIs, and the
  `version` of open documents) and opens all the files, then applies the edits to each one as a
  single undo action, and focuses the window the operation started from. Files that weren't
  open are opened rather than written to disk, so that every change can be reviewed, undone
  and saved by the user. File operations (create/rename/delete) are declared unsupported
  (`resourceOperations: []`), so servers don't send them.
- **Format Document/Selection**: `textDocument/rangeFormatting` if there is a selection and the
  server supports it, `textDocument/formatting` otherwise, with the editor's tab settings.
  Discarded if the document changed while waiting.
- **Rename Symbol** (`Shift-F2`): `textDocument/prepareRename` when supported (it says whether
  the symbol can be renamed and gives its name), an input box, then `textDocument/rename`.
  Before renaming, the symbol's declaration, definition and references are requested; if some
  of those files are not changed by the rename, a warning lists them. (clangd without a
  `compile_commands.json` only knows the open files and silently renames only there.)
- **Code Actions** (`Alt-Enter`, like JetBrains): sent with the diagnostics in the selection or
  the caret's line as context; without a selection, the range covers those diagnostics,
  because servers only offer fixes for diagnostics in the requested range. Preferred actions
  come first. `codeAction/resolve` is used for actions without an edit (rust-analyzer computes
  them lazily); commands go through `workspace/executeCommand`.
- `workspace/applyEdit` requests from the server (usually following `executeCommand`) are
  answered through `Client::onApplyEdit`, with the same applier.
- turbo-core: `WorkspaceEdit`/`parseWorkspaceEdit` (`documentChanges` or `changes`).
- Not done: format on save, and Code Lens.

## Implementation notes

- Each diagnostic keeps its own start/end positions, shifted on every insertion and deletion
  (like Scintilla does with the indicators), for next/previous navigation, the list and the
  status line. The indicators are only used for drawing: diagnostics with the same severity
  often overlap (e.g. pyflakes and mypy reporting the same name), and an indicator can't tell
  them apart.
- Diagnostics are dropped if they were computed for an older document version (by the
  `version` field, or by unsent changes when there's no version). Servers republish after each change.
- The protocol allows one open document per file. When a file is open in several windows, only
  the first one is synced. The others say so in the status line, and one of them takes over
  when the synced window closes.
- `TURBO_LSP_LOG=<file>` mirrors the server log to a file.

## Turbo Vision patches

`deps/patches/tvision-*.patch` are applied to the `deps/tvision` submodule at configure time
(`deps/CMakeLists.txt`), unless they already are:

- `tvision-csi-subparameters.patch`: terminals implementing the kitty keyboard protocol (e.g.
  iTerm2) add `:` sub-parameters to the legacy key sequences (`ESC[12:0;2~` for Shift-F2),
  which Turbo Vision rejected, so every modified function key was typed as text. They are now
  dropped before interpreting the sequence. It should be proposed upstream (magiblot/tvision).

## Testing

- Unit tests (gtest, `test/turbo-core/lsp.test.cc`): framing, URI conversion, UTF-16 conversion,
  incremental sync replayed on a mirror of the text (both encodings), cancellable process reads.
- Integration tests: a scripted fake server (`test/lsp/fake-server.py`, needs `python3`) driven
  through `Client`: handshake, queueing before initialization, server->client requests, errors,
  graceful shutdown, and a crashing server.
- Build with `cmake . -DTURBO_BUILD_TESTS=ON` (requires googletest) and run `./turbo-test`.
- Manual: clangd, rust-analyzer and pylsp (with the pyflakes, pycodestyle, mypy and jedi plugins)
  on small projects.
