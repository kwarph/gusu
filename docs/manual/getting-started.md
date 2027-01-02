# Getting started

## Requirements

Building the preview from source needs:

- Linux (X11 or Wayland), Windows or macOS; official preview packages target Linux, Windows and
  Apple Silicon (arm64) macOS, and the full feature validation remains Linux-first;
- CMake 3.23 or newer and a C++17 compiler;
- Qt 6.10 or newer with the `Widgets`, `Concurrent`, `Svg` and `Core5Compat` components (the minimum for
  source builds; the official preview packages bundle Qt 6.12.x);
- Ninja (recommended generator) and Git;
- the bundled submodules under `thirdparty/qcw` and `thirdparty/qcw/third_party/qcw-docking`.

The IDE can work without external toolchains, but C/C++ and Rust language features need the
tools you would normally use from a terminal:

| Tool | Used for |
|---|---|
| clangd | C/C++ diagnostics, completion, navigation, Outline, rename, formatting |
| rust-analyzer | Rust diagnostics, completion, navigation, Outline, rename, formatting |
| CMake, Meson, Make | C/C++ project configuration and builds |
| Cargo / rustup | Rust builds, tests, toolchains and rust-analyzer |
| basedpyright / pyright / pyrefly / ty | Python diagnostics, completion, navigation and Outline (one primary type checker) |
| debugpy | Python debugging through the selected interpreter |
| GDB or lldb-dap | C/C++ and Rust debugging |
| bear | optional compile-commands export for Make projects |

A missing tool is not fatal: the affected service shows an explanation and the editor remains
usable as a text editor. Tests that need a missing tool are skipped.

## Build from source

```bash
git clone https://github.com/kwarph/gusu.git
cd gusu
git submodule update --init --recursive
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug -G Ninja
cmake --build build/debug -j6
```

The bundled QCW and qcw-docking submodules use HTTPS URLs, so the recursive update needs no
extra configuration. `git clone --recurse-submodules` also works.

Run the C/C++ product:

```bash
./build/debug/bin/gusu_cpp --workspace my-workspace
```

Run the Rust product:

```bash
./build/debug/bin/gusu_rust --workspace my-workspace
```

Run the Python product:

```bash
./build/debug/bin/gusu_python --workspace my-workspace
```

On macOS the applications are built as `.app` bundles; start one from the bundle, for example:

```bash
open ./build/debug/bin/gusu_cpp.app --args --workspace my-workspace
```

`--workspace` takes the workspace name. The platforms' application data locations hold the
workspace lock, project list, settings and session state.

Run the test suite:

```bash
ctest --test-dir build/debug -j6 --output-on-failure
```

Stage the gusu install layout (applications, plugins, themes, translations, documentation
and notices) on its own (Qt is added by the packaging scripts) with:

```bash
cmake --install build/debug --prefix "$HOME/gusu"
```

The staged layout uses one application prefix: executables in `bin/`, shared libraries in
`lib/`, gusu plugins in `lib/gusu/plugins/<bucket>/`, and themes/translations in
`share/gusu/`. The install step does not add Qt.

Create a release package with the Qt runtime from a Release build with `scripts/package-linux.sh`
(requires `patchelf`), `scripts/package-windows.ps1` on Windows or `scripts/package-macos.sh`
on macOS. The scripts add the Qt runtime, validate the layout and run packaged smoke tests.
Linux packages keep the Qt libraries in `lib/` and the Qt plugins in `lib/qt6/plugins/`; Windows
packages put the Qt, gusu and QCW DLLs in `bin/` because the Windows loader does not search
`lib/` for an executable's imports. An MSVC Windows package also carries the MSVC runtime DLLs
in `bin/` (app-local deployment), so it does not need the MSVC redistributable installer. The
Universal CRT is part of Windows 10 and 11. macOS packages contain one self-contained `.app` per
product (Apple Silicon arm64), with the Qt frameworks and gusu/QCW libraries in
`Contents/Frameworks`, Qt plugins in `Contents/PlugIns`, gusu plugins in
`Contents/lib/gusu/plugins/`, and themes, translations and the manual in `Contents/share/`.
The macOS package is unsigned and not notarized, and Intel Macs are not packaged yet.

The test suite uses the offscreen Qt platform and its own per-test configuration roots. Real
clangd/Git/GDB/LLDB/Meson/Make tests are skipped with code 77 when the corresponding tool is
not installed.

## First launch and first project

1. Start `gusu_cpp`, `gusu_rust` or `gusu_python` with a workspace name.
2. Choose **File > New Project...** if no project is open yet. Pick the project type (for
   example CMake, Make, Meson, Cargo or Python) and a name/location.
3. The wizard recognizes an existing project at the chosen location when the project type can
   identify it; this lets a normal CMake, Make, Meson or Cargo directory be added without
   recreating it.
4. The project appears in the **Project** view. Double-click a file (or select it and press
   Enter) to open it.
5. Use **Edit > Find**, the editor Find bar, or **Search** views to inspect the project.
6. For C/C++ and Rust, use **Build**, **Run** and **Debug** from the menus or the main toolbar
   once a configuration is selected. For Python, choose the project interpreter in the status
   bar and use **Run Current File** / **Debug Current File** from the editor or the Run menu.

The Project view's **Link with Editor** mode (toolbar toggle, on by default) expands and selects
the active editor's file. The view's filter bar and **Project Filters...** can hide dotfiles,
build output, compiled artifacts, Python caches/environments or custom glob patterns. Built-in
filters start off in the C/C++ and Rust views; the Python view starts with Python caches and
environments hidden.

## Where to go next

- Open a C/C++ project and use `Ctrl+Shift+Space`, `F2`, `F12`, `Shift+F12`, `Ctrl+Shift+I` and the
  Outline: see [Editors](editors.md).
- Open a Rust project and use rust-analyzer completion, navigation, automatic imports and
  Outline: see [Editors](editors.md).
- Open a Python project, choose its interpreter on the main toolbar and run/debug the current file
  or a saved run configuration: see [Build, run and debug](build-run-debug.md#python-projects).
- Configure toolchains, compilers and debuggers under **Preferences**: see
  [Preferences and key bindings](preferences-keybindings.md).
