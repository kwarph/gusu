# Troubleshooting and limitations

## A tool is missing

The IDE reports missing tools in the relevant preference page and in the service status rather
than crashing:

- clangd: C/C++ diagnostics, completion, navigation, Outline, rename and formatting disappear;
  the C/C++ editor still edits files.
- rust-analyzer: Rust language features disappear; the Rust editor still highlights, folds and
  edits.
- The build systems (CMake, Meson, Make, Cargo), GDB and lldb-dap: the corresponding
  Build/Run/Debug action reports the reason. Check the executable path on the preferences page
  or install the tool and restart the related service.
- Integration tests skip when a tool is absent (exit/skip code 77); this is not a test failure.

## Build fails immediately

1. Check the selected build configuration and build directory on the project's build-system
   page.
2. Run the configure step or **Build > Build Settings** and inspect the Build Console.
3. Verify the compiler/toolchain entry and the build-system page's extra arguments.
4. For Make projects, the generated Makefile uses POSIX shell conventions (`mkdir -p`,
   `install -D`, `lib<name>.so`/`.a`); those generated projects target Linux-style toolchains in
   this preview.

## A C/C++ project has no diagnostics or navigation

Check the clangd executable on **Language Service > clangd** and the Processes view for the
clangd process. clangd uses the build service's compile-commands directory when one is
configured; otherwise it discovers a `compile_commands.json` or falls back to its own flags. The
background index is required for cross-file Find References; if it is off, references stay
within the current index. For Make projects, configure the optional `bear` export command to
generate compile commands.

## Large files open without colors or folds

Above 128 KiB the tree-sitter parser is not run. C/C++, JSON and YAML have a lexical fallback;
XML, HTML, CSS, Shell, CMake, Meson and Rust fall back to plain text for highlighting and use
approximate folding (braces for C-like formats, indentation for the others). Files above 32 MB
or invalid UTF-8 open read-only. The status bar explains the read-only state.

## A file changed on disk

A clean document reloads silently after a short debounce. A modified document shows the external
change prompt and does not overwrite the disk behind your back. If a file is deleted while its
buffer is modified, the close prompt offers **Save As** for the missing file; choosing Save is
not offered by a file removal, because the file is deleted immediately after approval.

## Formatting changes the wrong style

Formatting uses the project's `.clang-format`, found by searching the file's directory and its
parents. If no such file exists, the fallback style on the clangd page applies (LLVM by default).
The LLVM preset uses two-space indentation, attached braces and right-aligned pointers
(`int *p`). Add a project `.clang-format` or change the fallback preset and restart clangd.

Rust formatting is rustfmt's standard style, configured by `rustfmt.toml`/`.rustfmt.toml` in the
project. gusu does not currently expose rustfmt preset choices or a Rust format-on-save switch.

## Text is missing after a save or close

The editor keeps unsaved changes in memory and prompts for Save/Discard/Cancel on close. A
project file removal prompts Discard/Cancel only and leaves the file on disk untouched until the
operation actually deletes it. If a save fails, read the error dialog before closing; a failed
reload leaves the unsaved buffer intact. See [Workspace and projects](workspace-projects.md) and
[Editors](editors.md).

## Supported platform and known boundaries

- The public preview is Linux-first. CI builds, packages and smoke-tests Windows, but the full
  test suite and feature validation remain Linux-first; macOS is not yet validated. POSIX
  shell commands and path assumptions remain in some build and test paths.
- Language features for XML, CSS and Shell are syntax-only: no language server, preview,
  validation, formatter or Outline. HTML has a static preview but no language server,
  validation, formatter or Outline.
- Markdown and HTML previews are offline and read-only; they do not run JavaScript or fetch remote
  images/resources. The Markdown preview does not support embedded diagrams.
- The image viewer is read-only and has no zoom/pan, editing or EXIF UI.
- There is no autosave; saving is the user's action unless a language service's format-on-save
  switch is enabled.
- C++ has format-on-save; Rust currently has manual Format only.
- VCS credentials and network authentication are handled by Git itself.

## Reporting a problem

Include the gusu version, Linux distribution and display server (X11/Wayland), Qt version,
compiler/clangd/rust-analyzer/CMake/GDB versions, the exact menu path or shortcut, and whether
the problem reproduces with an existing project or a new empty project. Attach the Build or VCS
console excerpt when the failure comes from an external tool.
