# Turbo

Turbo is an experimental text editor for the terminal, based on the [Scintilla](https://www.scintilla.org/index.html) code editing component by Neil Hodgson and the [Turbo Vision](https://github.com/magiblot/tvision) application framework.

It was created to demonstrate new features in Turbo Vision. In particular, it has served as testing ground for Turbo Vision's Unicode capabilities.

As a text editor, Turbo aims at being intuitive and easy to use. Usability and productivity are its two other major objectives, although it has not got that far yet. And only for being a Turbo Vision application, it offers a vintage look and feel.

The original location of this project is https://github.com/magiblot/turbo.

![Turbo](https://user-images.githubusercontent.com/20713561/89552632-b7053380-d80c-11ea-92e0-a8c30f80cd49.png)

## Downloads

* Unix systems: you'll have to build Turbo yourself. You may follow the build instructions in the next section.
* Windows: you can find up-to-date binaries in the [Actions](https://github.com/magiblot/turbo/actions?query=branch:master+event:push) page. Click on the first successful workflow (with a green tick) in the list. At the bottom of the workflow page, as long as you have logged in to GitHub, you'll find an *Artifacts* section with the following files:
    * `turbo-x86.zip`: 32-bit executable built with MSVC. Windows Vista or later required.
    * `turbo-x64.zip`: 64-bit executable built with MSVC. x64 Windows Vista or later required.

## Building

First of all, you should clone this repository along its submodules with the `--recursive` option of `git clone`.

Then, make sure the following dependencies are installed:

* CMake.
* A compiler supporting C++17.
* `libncursesw` (note the 'w') (Unix only).

Additionally, you may also want to install these optional dependencies:

* `libmagic` for better recognition of file types (Unix only).
* `libgpm` for mouse support on the linux console (Linux only).
* `xsel`, `xclip` and/or `wl-clipboard` for system clipboard integration (Unix only, except macOS).

Turbo can be built with the following commands:

```sh
cmake . -DCMAKE_BUILD_TYPE=Release && # Or 'RelWithDebInfo', or 'MinSizeRel', or 'Debug'.
cmake --build .
```

The above will generate the `turbo` binary.

<details>
<summary><b>Detailed build instructions for Ubuntu 20.04</b></summary>

```sh
sudo apt update && sudo apt upgrade
sudo apt install build-essential cmake gettext-base git libgpm-dev libmagic-dev libncursesw5-dev xsel
git clone --recursive https://github.com/magiblot/turbo.git
cd turbo
cmake . -DCMAKE_BUILD_TYPE=Release
cmake --build . -- -j$(nproc) # Build Turbo.
sudo cp turbo /usr/local/bin/ # Install (optional).
```
</details>
<details>
<summary><b>Detailed build instructions for Ubuntu 18.04</b></summary>

```sh
sudo apt update && sudo apt upgrade
sudo apt install build-essential cmake g++-8 gettext-base git libgpm-dev libmagic-dev libncursesw5-dev xsel
git clone --recursive https://github.com/magiblot/turbo.git
cd turbo
CXX=g++-8 cmake . -DCMAKE_BUILD_TYPE=Release
cmake --build . -- -j$(nproc) # Build Turbo.
sudo cp turbo /usr/local/bin/ # Install (optional).
```
</details>

## Usage

### From the command line

* **turbo** [**-l**] [**-p** *dir*] [*file*...]

When Turbo is closed, the files that are open are saved to `last.json` in the configuration directory (e.g. `~/.config/turbo/last.json`). The **-l** option opens them again, followed by any other *file* given.

The **-p** option opens *dir* as a project (see [Projects](#projects)). Without it, Turbo opens the project that contains the current directory, if any.

In order to open several files in a directory tree you should use wildcards or subcommands, if they are supported by your command shell. For example, in Unix:

```sh
# Open all .c and .h files in the current directory and its subdirectories
turbo `find . -type f -name '*.c' -o -name '*.h'`
# Open all files in the current directory and its subdirectories, excluding executables and hidden files or directories
turbo `find . -type f \! -executable \! -path '*/.*'`
```

### In-app

The menu bar is laid out like Turbo C++'s: **≡** (`Alt+Space`: About, Repaint), **File**, **Edit**, **Search**, **Code** (`Alt+D`: language server features), **Run**, **Compile**, **Project**, **Options**, **Window** and **Help**.

As said earlier, Turbo has been designed to be intuitive. So you probably already know how to use it!

Some keybindings are:

* `Ctrl+C`/`Ctrl+Ins`: copy.
* `Ctrl+V`/`Shift+Ins`: paste.
* `Ctrl+X`/`Shift+Del`: cut.
* `Ctrl+Z`, `Ctrl+Y`: undo/redo.
* `Tab`, `Shift+Tab`: indent/unindent.
* `Ctrl+E`: toggle comment.
* `Ctrl+A`: select all.
* `Shift+Arrow`: extend selection.
* `Ctrl+F`: find.
* `Ctrl+R`: replace.
* `Ctrl+G`: go to line.
* `Ctrl+Enter`: open the file included in the current line (C/C++ `#include`). It asks the language server, if any, and otherwise looks next to the file, in its parent directories (and their `include` subdirectories) and in the system directories. It needs a terminal with extended keyboard support, since otherwise `Ctrl+Enter` is the same as `Enter`.
* `Ctrl+Back`/`Alt+Back`, `Ctrl+Del`: erase one word left/right.
* `Ctrl+Left`/`Alt+Left`, `Ctrl+Right`/`Alt+Right`: move one word left/right.
* `Alt+Up`, `Alt+Down`: move selected lines up/down.
* `Alt+Shift+Up`, `Alt+Shift+Down`: duplicate selected lines (the selection stays on the upper/lower copy).
* `Ctrl+Shift+Up`, `Ctrl+Shift+Down`: previous/next document in the tree view.
* `Ctrl+N`: create new document.
* `Ctrl+O`: "open file" dialog.
* **File > Open Recent**: the last 5 opened files, kept between sessions in `~/.config/turbo/recents.json` (or `$XDG_CONFIG_HOME/turbo/recents.json`).
* **Project > Open Project...**: lists the files and folders of a directory in the **Project Folder** window, on the right side above the document tree (any directory works; see [Projects](#projects)). Files are opened from there with `Enter` or a double click; on a folder (or `../`), they show its contents instead.
* `Ctrl+S`: save document.
* **File > Save All**: saves all the modified documents that have a file, without asking. Untitled documents are left unsaved.
* `Ctrl+W`: close focused document.
* `F6`, `Shift+F6`: next/previous document (in MRU order).
* **Window > Tile**, **Window > Cascade**: arrange the editors in the space left by the side and bottom windows.
* **Window > List...** (`Alt+0`): the editors, numbered. Each editor's number is shown in its frame, and `Alt+1` ... `Alt+9` switch to it.
* **Window > Open Terminal**: runs your shell (`$SHELL`) in a window at the bottom of the editor area, in the **Project Folder**'s directory if it is open, or else in Turbo's. Editors make room for it, and the window closes when the shell exits. Keys go to the shell, except those of Turbo's menus and status line (e.g. `F10`, `Alt+letter`, `Ctrl+Q`). Unix only.
* `Ctrl+Q`/`Alt+X`: exit the application.

In environments with extended keyboard support (e.g. the Linux console, Windows or Kitty ≥ 0.20.0), the following key shortcuts may also work:

* `Ctrl+Shift+Z`: redo.
* `Ctrl+Tab`/`Alt+Tab`, `Ctrl+Shift+Tab`/`Alt+Shift+Tab`: next/previous document (in MRU order).
* `Shift+Enter`: find previous (in the "find" text box).
* `Ctrl+/`/`Ctrl+_`: toggle comment.

Support for these key combinations may vary among terminal applications, but any issue on this should be reported to [Turbo Vision](https://github.com/magiblot/tvision/issues) instead.

### Clipboard support

See the Turbo Vision [documentation](https://github.com/magiblot/tvision#clipboard).

### Language servers (Unix only)

Turbo provides code completion, diagnostics (errors and warnings), documentation, signatures, code navigation, refactoring and formatting with a [language server](https://microsoft.github.io/language-server-protocol/), if one is installed for the file's language:

* C/C++: `clangd`.
* Python: `pylsp`, `pyright-langserver` or `basedpyright-langserver` (the first one found).
* Rust: `rust-analyzer`.

The Python server is started with Turbo, in the project of the current directory. The others are started when the first file of their language is opened. Each server runs in the directory of the closest project marker (e.g. `compile_commands.json`, `Cargo.toml`, `pyproject.toml` or `.git`). Diagnostics are underlined in the text, and the one under the cursor is shown in the status line.

* `F12` (or `Alt+.`): go to definition. `Ctrl+F12`: go to declaration. `Alt+F12`: go to type definition.
* `Alt+,`: go back to where the last jump started.
* `Shift+F12`: find references.
* `Ctrl+Shift+O`: list of the document's symbols (only in terminals with extended keyboard support; elsewhere it is the same as `Ctrl+O`, so use **Search > Document Symbols...**). `Ctrl+T`: search symbols in the whole project.
* Code completion appears automatically while typing (after `.`, `->`, `::`... or a few letters of a name), and also with `Ctrl+Space` or `Alt+/`. `Up`/`Down` choose, `Enter`/`Tab` accept and `Esc` closes it; anything else is typed normally. Completions may also add the necessary `#include`, `use` or `import`.
* `Alt+K`: show information about the symbol under the cursor (type, documentation...).
* `Ctrl+F1` (**Help > Topic Search**): help about the word under the cursor in a help window, like Turbo C++: a short description of C and C++ keywords and preprocessor directives, the man page of C library functions and system calls, or else the language server's documentation.
* Signature help (the parameters of the function being called) appears automatically while typing a call, and also through **Code > Signature Help**.
* `Esc` closes these tooltips.
* `Alt+Enter`: code actions (quick fixes and refactorings) for the cursor or the selection.
* `Shift+F2`: rename the symbol under the cursor in the whole project. Servers only rename in the files they know about: clangd, for example, needs a `compile_commands.json` (e.g. `cmake -DCMAKE_EXPORT_COMPILE_COMMANDS=ON`) to know more than the open files. Turbo warns when the symbol appears in files that the rename didn't change.
* **Code > Format Document/Selection**: format the selection or, if there is none, the whole document.
* Changes to other files (e.g. when renaming) open them, so that they can be reviewed, undone and saved.
* `F4`, `Shift+F4`: next/previous diagnostic.
* **Code > Diagnostics...**: list of the document's diagnostics.
* **Code > Restart Language Server**, **Code > Language Server Log...**: when something goes wrong.

When there are several results (e.g. references), they are shown in a list along with the code at each location. Locations in other files open them.

Language servers are configured in `~/.config/turbo/settings.json` (or `$XDG_CONFIG_HOME/turbo/settings.json`), which Turbo creates on first use. It also holds the editor settings and the color theme, which **Options > Environment...** changes in a dialog (keeping the rest of the file, including comments):

```jsonc
{
    // "classic", "lightplus", "emacs" or "turbocpp" (Turbo C++). The TURBO_THEME environment variable overrides it.
    "theme": "lightplus",
    // How new editors start (F8 and the other toggles change it for each one).
    "editor": {
        "lineNumbers": true,     // In source files.
        "lineWrapping": true,
        "autoIndent": true,
        "tabWidth": 4,           // 1 to 16. Also applied to the open editors.
        "indentWidth": 4,
        "useSpaces": true        // Indent with spaces rather than tabs.
    },
    "lsp": {
        "enabled": true,
        // Set to false to open the completion list only after '.', '->', etc., or with Ctrl+Space.
        "autoCompletion": true,
        "servers": {
            // Override a built-in server (e.g. the location of the Python server)...
            "python": { "command": ["~/venvs/pylsp/bin/pylsp"] },
            "cpp": { "command": ["clangd", "--background-index"] },
            "rust": { "enabled": false },
            // ...or add a new one.
            "go": { "command": ["gopls"], "languages": ["go"], "rootMarkers": ["go.mod", ".git"] }
        }
    },
    "run": {
        // Run by the shell, so pipes and '&&' work.
        "compileCommand": "make",   // Compile > Compile.
        "makeCommand": "make",      // Compile > Make, and Run > Run before running.
        "runCommand": "./main",     // Run > Run: the program...
        "arguments": "--verbose"    // ...and its arguments (Run > Arguments...).
    }
}
```

### Projects

A project is a directory with a `.project.json` file, which holds the project's settings. They override the same items of `settings.json`; for now, only `run`:

```json
{
    "run": {
        "compileCommand": "cmake --build build -j8"
    }
}
```

* **Project > New Project...** creates `.project.json` in a directory (with the current compile command) and opens it.
* **Project > Open Project...** lists a directory in the **Project Folder** window. It is opened as a project if it has a `.project.json`, and as a plain folder otherwise.
* **Project > Open Recent Project** reopens one of the last 5 projects.
* **Project > Close Project** closes the Project Folder. The open files stay open.
* **Search > Go to File...** (`Ctrl+P`) opens a file of the project by typing some letters of its path, in order (e.g. `stcc` finds `source/turbo/compiler.cc`). Matches at the start of words and in the file name come first, and the project's recently opened files are listed first until something is typed. In a git repository, the files git knows about are listed (so ignored ones are not); otherwise, all of them except those in hidden folders and in `build`, `node_modules` and the like.
* **Project > Settings** opens the project's `.project.json` in an editor. Changes take effect once it is saved.

While a project is open, the Project Folder's title shows its name, the compile command runs in its directory, and the language servers that start with Turbo run in it.

### Compiling

**Compile > Compile** (`Alt+F9`) saves the modified files and runs `run.compileCommand` from the project's `.project.json` or `settings.json` (`make` by default). It runs in the project's directory or, if there is none, in the Project Folder's directory or the one Turbo was started from. Its output is shown in the **Compiler Messages** window, at the bottom. `Enter` or a double-click on an error or warning opens its file at that line, and `Alt+F8`/`Alt+F7` (**Compile > Next Error**/**Previous Error**) go through them. GCC, Clang, Go and Rust messages, Python tracebacks and `make`'s directory changes are recognized.

**Compile > Make** (`F9`) does the same with `run.makeCommand` (or else the compile command). **Run > Run** (`Ctrl+F9`) runs the make command and, if it succeeds, the program in `run.runCommand` followed by `run.arguments`, like Turbo C++: Turbo steps aside while it runs, and comes back when a key is pressed afterwards. **Run > Arguments...** sets the arguments, in the project's `.project.json` (or else in `settings.json`). **Window > User Screen** (`Alt+F5`) shows the program's output again, until a key is pressed.

Full example of settings.json

```json
{
    // Language server (LSP) configuration.
    "lsp": {
        // false turns off all language servers.
        "enabled": true,

        // false: the completion list opens only after '.', '->', '::', etc.,
        // or with Ctrl+Space / Alt+/. true: it also opens while typing a name.
        "autoCompletion": true,

        // One entry per server. The keys "cpp", "python" and "rust" override the
        // built-in servers; any other key adds a new server.
        "servers": {

            // Built-in server: every element is optional, and the ones left out
            // keep their built-in values.
            "python": {
                // false: never start this server.
                "enabled": true,
                // The executable and its arguments. '~' is expanded in the first item.
                // It replaces the built-in candidates (pylsp, pyright-langserver,
                // basedpyright-langserver).
                "command": ["~/venvs/dummy/bin/pylsp", "--verbose"],
                // The LSP language identifiers it handles.
                "languages": ["python"],
                // Files or folders that mark a project's root: the server runs in
                // the closest folder above the file that contains one of them.
                "rootMarkers": ["pyproject.toml", "setup.py", ".git"],
                // Sent to the server as-is when it starts (each server has its own format).
                "initializationOptions": {
                    "dummyOption": "dummy-value",
                    "dummyNumber": 42,
                    "dummyNested": { "dummyFlag": false }
                }
            },

            "cpp": {
                "command": ["clangd", "--background-index", "--dummy-flag"],
                "languages": ["c", "cpp", "objective-c", "objective-cpp"],
                "rootMarkers": ["compile_commands.json", "compile_flags.txt", ".clangd", ".git"]
            },

            "rust": {
                "enabled": false
            },

            // New server: "command" and "languages" are required.
            // "rootMarkers" defaults to [".git"].
            "dummy-go": {
                "command": ["/opt/dummy/bin/gopls", "serve"],
                "languages": ["go"],
                "rootMarkers": ["go.mod", ".git"],
                "initializationOptions": { "dummyKey": "dummy-value" }
            }
        }
    }
}
```

The language identifiers turbo can send to a server are: c, cpp, objective-c, objective-cpp, python, rust, go, javascript, json, html, xml, css, shellscript, lua, ruby, php, csharp, yaml, markdown, sql, perl, makefile, latex, pascal and erlang. A new server only gets files whose language is in its "languages" list.

Only the Python server starts with turbo. The others start when the first file of their language is opened. That can't be changed from settings.json.


Setting the `TURBO_LSP_LOG` environment variable to a file path makes Turbo copy the language server log into that file.

## Features

Scintilla has [lots of features](https://www.scintilla.org/ScintillaDoc.html), of which Turbo only offers a few. Making more of them available is just a matter of time, so contributions are welcome.

Below is a TO-DO list of features I would like to implement in Turbo:

- [x] Several files open at the same time.
- [x] Line numbers.
- [x] Word wrap.
- [x] Suspend to shell.
- [x] Unicode in documents (in particular, UTF-8).
- [x] Double-width characters.
- [x] Opening binary files without freaking out.
- [x] List of open documents in MRU order.
- [x] Tree view of open documents.
- [x] Tree view sorted alphabetically.
- [x] Case-insensitive search.
- [x] Find as you type.
- [x] Replace.
- [x] Go to line.
- [ ] List of recently opened files.
- [x] Remove trailing whitespaces on save.
- [x] Ensure newline at end of file.
- [ ] Detect open files modified on disk.
- [ ] Persistent configuration.
- [ ] Keybinding customization.
- [ ] Color scheme customization.
- [x] Syntax highlighting for some languages (C/C++, Rust, Python, JavaScript, Make, Bash, Ruby, JSON, YAML, HTML, INI, Go, PHP).
- [ ] Syntax highlighting for the rest of [languages supported by Scintilla](https://github.com/ScintillaOrg/lexilla/blob/master/include/SciLexer.h).
- [x] Comment toggling.
- [x] Brace match highlighting.
- [x] Language server diagnostics.
- [x] Language server navigation (definitions, references, symbols).
- [x] Language server hover and signature help.
- [x] Language server completion.
- [x] Language server rename, code actions and formatting.
- [ ] VIM input mode.
- [ ] Localization.
- [x] Integration with the system clipboard.
- [x] Unicode in dialog text boxes (this depends on Turbo Vision).
- [x] True Color support (this depends on Turbo Vision).

### COMPILING

The Run menu is in the main menu bar between Code and Windows, with Compile (Alt-F9), a separator, Next Error (Alt-F8) and Previous Error (Alt-F7). All 69 unit tests pass, including 5 new ones for reading compiler output, and I tested it in the real app with a small project whose make produced one error and one warning.

- Compile: it first saves modified files, then runs the command set in settings.json, or make if none is set:
`"run": { "compileCommand": "make" }`
  The command runs through the shell, so && and pipes work. It runs in the Project Folder's directory, or where turbo was started if no folder is open.
- Compiler Messages window: the output appears in a window across the bottom third of the editor area, the same place as the terminal, and the editors shrink to make room. It ends with a summary line, e.g. Failed with exit status 2: 1 error(s), 1 warning(s). The focus stays in your editor.
- Opening messages: Enter or a double-click on an error or warning opens the file at that line and column.
- Next/Previous Error: after a compile, Next Error starts at the first error and Previous Error at the last. Both stop at errors and warnings, but skip notes. In the test, Next went to bad.c then warn.c, stayed there when there were no more, and Previous went back to bad.c.
- Recognised formats: GCC and Clang (including "In file included from"), Go, Rust, Python tracebacks, and make changing into subdirectories. Colour codes in the output are removed.

Things you might not expect:
- Compiling again while a compile is still running stops the old one.
- Your current settings.json has no "run" section. That's fine, since it falls back to make; new files that turbo creates include it.
- Help: the F1 help screen and the README describe the new keys.

To run the unit tests I had to build googletest from source, since it isn't installed here. It's in your temp folder (/var/folders/07/p4y423353bdgm51dwchr0ff80000gn/T/gtest), not installed system-wide, and the test build is next to it. I also made one small change outside the Run menu code: the process helper the language servers use can now report a program's exit status.

Nothing is committed yet. When you ask, I'll make it one commit, leaving out your README notes as usual.


### PROJECTS

Projects are working: a directory with a .project.json is a project, and its "run" settings override settings.json's, item by item. I tested it in the real app with a separate config folder, and all 69 unit tests still pass.

What .project.json looks like:
```sh
{
    "run": {
        "compileCommand": "cmake --build build -j8"
    }
}
```

Comments are allowed. Anything it leaves out comes from settings.json.

Opening a project:
- File > New Project...: pick a directory, and turbo creates .project.json in it and opens it. The new file starts with your current compile command, so compiling behaves the same until you edit it.
- File > Open Project...: this replaces Open Directory... and works as before for any directory. It opens the directory as a project only if it has a .project.json, otherwise as a plain folder.
- At start-up: turbo opens the project containing the directory you start it from, so starting in myapp/src opens myapp. Or use turbo -p ~/src/myapp.
- File > Open Recent Project: reopens one of your last 5 projects. They're saved in recents.json next to the recent files, which are kept.

While a project is open:
- The Project Folder's title shows "Project: myapp".
- Run > Compile uses the project's command and runs in the project's root, even if you've browsed into a subfolder in the Project Folder.
- The Python language server starts in the project's root.
- File > Close Project closes the Project Folder and goes back to the global settings; your open files stay open. Closing the Project Folder window has the same effect. Close Project is greyed out when no project is open.

#### Search files in a Project

Fuzzy file search is working: Project > Go to File... (Ctrl-P) lets you open any file of the project by typing some of its letters. It's greyed out, and Ctrl-P does nothing, when no project is open. All 73 unit tests pass, including 4 new ones for the matching, and I tested it in the real app.

The new Project menu sits between Code and Run, and holds the project items moved from File:

Project
  New Project...
  Open Project...
  Open Recent Project   ►
  Close Project
  ─────────────────────
  Go to File...   Ctrl-P

How the search works:
- The popup opens near the top of the screen. Each result shows the file name with its folder beside it, and the matched letters are underlined and bold. Up/Down move through the list while you keep typing, Enter opens the file (or switches to it if it's already open), Esc cancels, and a double-click also opens.
- Matching: your letters must appear in the file's path in order, ignoring case, so stcc finds source/turbo/compiler.cc. Letters that start a word, sit next to each other or fall in the file name rank higher. On a tie, shorter paths come first.
- Before you type, the project's recently opened files are listed first, then the rest alphabetically.
- Which files: in a git repository, the files git knows about, tracked or new but not ignored. In the test, an ignored build/junk.o didn't appear. Outside git, every file except those in hidden folders and in build, node_modules, target, CMakeFiles, __pycache__ and venv.

Things you might not expect:
- Submodules aren't searched. In turbo's own repository, that means nothing under deps/tvision or the other submodules.
- The list is rebuilt each time you press Ctrl-P, so new files show up straight away. It stops at 200,000 files, in case a project is something huge like a home directory.
- The README describes the Project menu and Go to File, and the F1 help lists Ctrl-P. The "OTHER NOTES" section you added still says File > New Project and so on; I left it alone since it's yours.

















## OTHER NOTES

Your changes are 25 commits on the themes-and-lsp branch, on top of upstream master. That's all you need to move: the submodule versions (Turbo Vision, tvterm, json) are all published upstream, and your two Turbo Vision patches are committed in deps/patches. The simplest way is a git bundle, a single file holding the branch and its full history.

On this computer

```sh
cd ~/xXXX/turbo
git bundle create ~/turbo-themes-and-lsp.bundle themes-and-lsp
git bundle verify ~/turbo-themes-and-lsp.bundle
```
Copy the file to the other computer 

On the other computer
```sh
git clone -b themes-and-lsp ~/turbo-themes-and-lsp.bundle turbo
cd turbo
git remote set-url origin https://github.com/magiblot/turbo.git   # Point origin back to upstream, not the bundle file.
git submodule update --init --recursive                           # tvision, json, tvterm (and libvterm inside it).
cmake . -DCMAKE_BUILD_TYPE=Release && make -j8
cmake applies the Turbo Vision patches when it configures.
```

Alternatives

- Patch files, if the other computer already has a turbo clone at upstream master:
```sh
git format-patch origin/master..themes-and-lsp -o ~/turbo-patches            # Here: 25 .patch files.
git checkout -b themes-and-lsp origin/master && git am ~/turbo-patches/*.patch   # There.
```
- A remote repository: push the branch to a repository on GitHub Enterprise and clone it from there. Don't push to the current origin. 

What the commits don't include

- Your notes at the top of README.md: they're deliberately uncommitted, so copy that block by hand if you want it.
- Your configuration in ~/.config/turbo:
  - settings.json, with your theme and pylsp path. Copy it over and fix the pylsp path for that computer.
  - recents.json and last.json, which are specific to this computer and don't need to move.
- pylsp itself: install it on the other computer, or set its path in settings.json.

### Bundle created

On the other computer, after copying the file:
```sh
git clone -b themes-and-lsp ~/turbo-themes-and-lsp.bundle turbo
cd turbo
git remote set-url origin https://github.com/magiblot/turbo.git
git submodule update --init --recursive
cmake . -DCMAKE_BUILD_TYPE=Release && make -j8
```

The bundle doesn't include your uncommitted README notes or ~/.config/turbo/settings.json, so copy those separately if you want them there.


What I tested:
- start-up detection from a subfolder, and -p
- the project command versus the global one, and a plain folder using the global one
- New Project, Open Recent Project and Close Project
- recents.json keeping the recent files when the projects were added

Turbo itself had no bugs, but my test terminal emulator decoded the screen output wrongly and showed a bogus window title. I fixed the emulator and noted the problem in my memory so it doesn't mislead later tests.

The README has a new "Projects" section and the -p option. Nothing is committed yet.

Ideas for later, if you want them:
- a Project > Edit Settings item that opens .project.json
- remembering each project's open files
- project-specific language-server settings, through the lsp section in .project.json

In the app I checked:
- the Project menu
- the full list before typing, and the ranked, highlighted results for edw
- Down and Enter opening the second result
- a recently opened file coming first the next time
- a project that isn't a git repository
- Ctrl-P doing nothing without a project
