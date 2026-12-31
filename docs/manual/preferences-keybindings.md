# Preferences and key bindings

Open **Preferences** from the application menu. Pages are grouped by Global, Appearance, C/C++,
Rust, Editor, Language Service, Notifications, Version Control and Key Bindings. The page tree
has a filter box; a group with no page of its own opens an overview page with links to its
children. Changes are saved as you edit them.

## Global preferences

The **Global** page controls whether the workspace chooser appears at startup, whether modified
files are saved before a build, whether Run and Debug build first, and whether autosave is
enabled (stored but not active in this release). It also sets the **Tool output encoding** used
for build, run and toolchain output. **System Default** follows the current locale; choose the
encoding your tools emit when their output appears garbled.

## Editor preferences

The **Editor** page controls:

- the editor font (system fixed font unless a font is selected);
- monospaced-only font listing;
- tab width and Insert spaces;
- the overview ruler;
- the default text encoding, UTF-8 BOM for new files and new-file line ending;
- automatic completion and the completion character threshold;
- inline Problems, gutter marks, full error-line tint and information diagnostics;
- Vim mode.

Formatting style is not stored here. The project's `.clang-format` remains authoritative; when
no `.clang-format` is found, clangd uses the fallback style selected on the clangd page (LLVM by
default). **Editor > C/C++** owns the separate Format On Save switch; it is off by default. Rust
has a manual Format command but no Format On Save switch in this release.

A project can override the encoding and add ordered **Path encoding overrides** under its
**File Encodings** project settings page. The project value is the fallback for files without a
BOM; a matching path rule takes precedence, the first rule in the table wins, and an individual
document can still be reopened with another encoding from the editor context menu.

The **Appearance** pages choose the UI language (System Default, English, Simplified Chinese or
Traditional Chinese), the UI theme and editor colors; the **Appearance > Version Control** page
edits the VCS status colors. **Notifications** controls the in-app notification placement and
history. The main window, editors, preference pages and modeless dialogs update in place when the
language changes. A modal dialog picks up the new language the next time it is opened.

## C/C++, Rust and Python

- **C/C++ > Build & Run > Tool Chains** discovers GCC, Clang, MinGW and MSVC; entries can be added
  or removed.
- **C/C++ > Build & Run > Build Systems** has a page for CMake, Meson and Make. Configure the
  generator, toolchain, build directory, parallel jobs and extra arguments there.
- **C/C++ > Build & Run > Debugger** discovers GDB/lldb-dap and lets you choose a default or
  manual adapter.
- **C/C++ > File Naming**, **File Header** and **File Templates** control the C++ New commands.
- **Rust > Build & Run > Tool Chains** discovers rustup toolchains and manual rustc entries.
- **Rust > Build & Run > Build Systems** configures Cargo; **Rust > Build & Run > Debugger**
  configures lldb-dap.
- **Python > Interpreter** discovers System, Virtualenv, Conda, Pipenv, Poetry, uv and Hatch
  interpreters and lets you add an interpreter path manually. The project interpreter is chosen
  in the Python main-toolbar selector; Python has no Build Systems page, build configuration or
  Debug/Release choice.

Project-level pages repeat the build and debugger settings that can vary by project. The
machine-level toolchain and debugger lists are shared; a project selects one entry from them.

## Language Service

The clangd page edits the executable, extra arguments, formatting fallback preset and background
index. The formatting fallback dropdown offers **LLVM**, **Google**, **Chromium**, **Mozilla**,
**WebKit**, **Microsoft** and **GNU**; it applies only when the file and its parent directories
have no `.clang-format`. Extra arguments are appended after the fixed clangd arguments; a
`--fallback-style` there overrides the dropdown. The page also offers Browse and Detect for the
executable. Changing the fallback style or background index restarts running clangd sessions;
executable and extra-argument edits apply when the field is committed.

The rust-analyzer page edits the executable, extra arguments, cargo check on save and the check
command (`check` or `clippy`). Check on save is off by default because it can race the IDE's own
Cargo build.

The Python Tools page selects the primary type checker (basedpyright, pyright, pyrefly or ty),
shows where the tool lookup found it, and edits extra arguments or an executable override. It
also selects the code formatter (Ruff or Black), shows where the formatter lookup found it, and
offers its own executable override. The lookup order is the selected interpreter's environment,
then PATH, then uvx; the same interpreter is passed to the server as `pythonPath`.

## Version Control

**Version Control > Git** sets the Git executable; **Appearance > Version Control** edits the
status colors. Pull mode (Fast-forward only, Merge, Rebase) is set per project from
**Vcs > Pull Mode** and falls back to the workspace default.

## Key bindings

The **Key Bindings** page manages the QCW key-binding schema: search commands, view their current
shortcuts, assign a new sequence and restore defaults. Command conflicts are shown before a
binding is saved. The built-in editor shortcuts are listed in the [Editors](editors.md) page.

## Vim mode

Enable Vim mode from **Edit > Vim Mode** or the main-toolbar toggle. The Vim editor uses normal,
insert and visual modes, supports counts, motions, text objects, named registers, marks, macros,
`.` repeat, `f`/`t` character motions, folds, `J`, the jump list, `%`, and the `:` command line.
The command line supports `:w`, `:q`, `:wq`, `:e`, `:saveas`, `:noh`, line jumps, ranges,
`normal`, path completion, substitution (`:s` and regex) and `:g`/`:v`. Vim mode is off by
default and can be toggled at runtime; edits through Vim commands use the same undo stack and
saving rules as ordinary editing.
