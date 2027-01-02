# gusu IDE User Manual

gusu is a native desktop IDE for C/C++, Rust and Python built on Qt 6 Widgets and the QCW
workbench. This manual explains the capabilities and the everyday workflows: opening projects,
editing and navigating code, building, running and debugging, version control, Markdown preview,
and preferences.

!!! note "Preview status"
    The current public preview is Linux-first. CI builds, packages and smoke-tests Windows;
    macOS builds and runs the test suite in CI but has no preview package. The full test suite
    and feature validation remain Linux-first. See [Troubleshooting and limitations](troubleshooting.md)
    for the exact boundaries of this release.

## Find a task

| I want to... | Read |
|---|---|
| Install or build gusu and open my first project | [Getting started](getting-started.md) |
| Work with workspaces, projects and the Project view | [Workspace and projects](workspace-projects.md) |
| Edit C, C++, Rust, XML, HTML, CSS, Shell, Markdown and other files | [Editors](editors.md) |
| Know which suffixes and file names open in which editor | [File types and language support](file-types.md) |
| Move around code and search a project | [Navigation and search](navigation-search.md) |
| Build, run and debug a project | [Build, run and debug](build-run-debug.md) |
| Stage, commit, pull and push with Git | [Version control](version-control.md) |
| Edit Markdown with live preview and view images | [Markdown and images](markdown-images.md) |
| Change themes, fonts, toolchains or key bindings | [Preferences and key bindings](preferences-keybindings.md) |
| Diagnose a missing tool, a stalled build or a known limitation | [Troubleshooting and limitations](troubleshooting.md) |

## How to read this manual

- Menu paths look like **File > Open**.
- Keyboard shortcuts use `Ctrl`, `Shift`, `Alt` and `F`-keys, for example `Ctrl+Shift+I`.
- A **project** is a CMake, Meson, Make or Cargo directory known to the current workspace. A
  **workspace** is the set of projects and window state kept by one running gusu process.
- Language support is described as it exists today. In particular, XML, HTML, CSS and Shell
  editors are syntax editors without a language server; C/C++ and Rust editors also connect to
  clangd and rust-analyzer respectively.

## Getting help and reporting issues

In the application, **Help > User Manual** opens this manual; **Help > About** shows the
application and Qt versions, platform, license and loaded plugins, and can copy the version
summary for a bug report.

Use the issue tracker for bug reports and feature requests, and include the gusu version, the
platform, the tool versions (compiler, clangd, rust-analyzer, CMake, GDB/LLDB), and the steps
that reproduce the problem. Design notes for maintainers live under `docs/`; they are not a
replacement for this user manual.
