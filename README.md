# gusu

gusu is a native desktop IDE for **C/C++, Rust and Python**, built with Qt 6 Widgets and the QCW
workbench. It combines project management, editors with tree-sitter syntax and language-server
intelligence, build/run/debug, search, version control, Markdown preview and an image viewer in
one application.

> **Preview status:** this is a `0.2.x` preview. Linux (X11/Wayland) is the reference platform.
> CI builds, packages and smoke-tests Windows; macOS builds, tests and packages Apple Silicon
> (arm64) bundles. The macOS package is unsigned and Intel Macs are not packaged yet. The full
> test suite and feature validation are still Linux-first. See the
> [user manual](docs/manual/index.md) for the complete capability and limitation list.

## Screenshots

Screenshots from the current Linux build; click an image to open it at full resolution.

| C/C++ workspace | Rust Debug |
|:---:|:---:|
| [![C/C++ workspace with the gusu project, clangd diagnostics, Outline and build targets](docs/images/cpp-workspace.png)](docs/images/cpp-workspace.png) | [![Rust Debug perspective with lldb-dap, breakpoints, locals and call stack](docs/images/rust-debug.png)](docs/images/rust-debug.png) |

| Find in Files | Markdown preview |
|:---:|:---:|
| [![Find in Files across the project with matches highlighted in the editor](docs/images/find-in-files.png)](docs/images/find-in-files.png) | [![Markdown editor with source and rendered preview side by side](docs/images/markdown-preview.png)](docs/images/markdown-preview.png) |

## Highlights

- **C/C++:** clangd diagnostics, completion, hover, definitions, references, Outline, type
  hierarchy, rename, code actions and formatting; CMake, Meson and Make project support.
- **Rust:** rust-analyzer diagnostics, completion with auto-import, navigation, Outline, rename
  and formatting; Cargo builds and lldb-dap debugging.
- **Editors:** shared tabs, sessions, find/replace, comments, folding, symbols and
  syntax-tree highlighting for C/C++, Rust, CMake, Meson, Make, TOML, JSON, YAML, SQL, XML, HTML,
  CSS and shell scripts; lexical source highlighting and a live preview for Markdown. Images
  open in a read-only viewer.
- **Text encodings:** UTF-8/16/32, Latin-1, the system locale and common legacy codecs, with
  per-project ordered path rules, BOM detection and save-preserving re-encoding; build, run and
  toolchain output use a separate configurable tool output encoding.
- **Vim mode:** built-in optional modal editing for every text editor, off by default. Supports
  Normal, Insert, Replace, Visual, VisualLine, VisualBlock, OperatorPending and CommandLine
  modes; counts, motions, operators and text objects; named, numbered and clipboard registers;
  marks and jumps; macros and `.` repeat; folds, bracket matching, indent and join; literal
  search; and a bottom `:` command line with ranges, regular-expression substitution, `:g`/`:v`,
  `:normal`, file commands, persistent command/search history and path completion. Toggle it
  from Editor preferences, Edit > Vim Mode or the main toolbar.
- **Build, Run and Debug:** CMake File API/CTest artifacts, Meson, Make and Cargo adapters, build
  steps, run configurations, consoles and DAP debugging through GDB or lldb-dap.
- **Navigation and search:** Find in Files, Replace in Files, Find References, project-wide
  search results, Outline, type hierarchy and navigation history.
- **Git:** status decorations, Changes and diff views, staging, commits, history, branches,
  remote operations and stash.
- **Markdown:** live litehtml preview with tables, code-block copy, local image lightbox,
  links and a heading Outline.
- **Extensible plugins:** language, editor, IDE profile and shared plugins under `plugins/`.
- **Localization:** the interface is available in English, Simplified Chinese and Traditional
  Chinese, with live relabeling of open windows and pages; choose a language in Appearance
  preferences. See [translations](docs/translations.md).

## Requirements

- Linux with X11 or Wayland, Windows or macOS
- Qt **6.10** or newer (Widgets, Concurrent, Svg, Core5Compat) to build from source
- CMake 3.23 or newer, a C++17 compiler and Ninja
- Git and the submodules under `thirdparty/`

On Windows, gusu builds with MSVC and compiles its C++ sources as UTF-8 (`/utf-8`). Build, run
and toolchain output is decoded with the configurable **Tool output encoding** preference.

The official preview packages bundle Qt **6.12.x**, so running them does not require a
separately installed Qt. Qt 6.10 is the source-build API compatibility floor.

C/C++ and Rust language features need the tools you would use from a terminal: `clangd`,
`rust-analyzer`, CMake/Meson/Make, Cargo/rustup, and GDB or lldb-dap. A missing tool is reported
in the UI and does not prevent the editor from opening the file.

## Build and run

```bash
git clone https://github.com/kwarph/gusu.git
cd gusu
git submodule update --init --recursive
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug -G Ninja
cmake --build build/debug -j6
```

Start the C/C++ product:

```bash
./build/debug/bin/gusu_cpp --workspace my-workspace
```

Start the Rust product:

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

Run the checks:

```bash
ctest --test-dir build/debug -j6 --output-on-failure
```

To inspect the gusu install tree on its own (Qt is added by the packaging scripts):

```bash
cmake --install build/debug --prefix "$HOME/gusu"
```

The tree puts executables in `bin/`, shared libraries in `lib/`, the gusu plugins in
`lib/gusu/plugins/<bucket>/`, and themes/translations in `share/gusu/`. The install step alone
does not add Qt; the packaging scripts below do.

Build a release package with the Qt runtime from a Release build:

```bash
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release -G Ninja
cmake --build build/release -j6
ctest --test-dir build/release -j6 --output-on-failure
scripts/package-linux.sh --build-dir build/release
```

The Linux script requires `patchelf`. It writes `dist/gusu-<version>-Linux-<arch>.tar.gz` with
the Qt libraries in `lib/`, the selected Qt plugins in `lib/qt6/plugins/`, Qt and gusu
translations in `share/gusu/translations/`, and `bin/qt.conf`. The package still relies on the
target's C/C++ runtime and graphics/display-driver stack (OpenGL, EGL, GLX and Vulkan); other
shared-library dependencies are bundled. Windows releases are built from an MSVC developer
environment with:

```powershell
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DGUSU_BUILD_TESTS=OFF -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl
cmake --build build/release -j6
.\scripts\package-windows.ps1 -BuildDir build/release
```

On Windows the Qt, gusu and QCW DLLs are placed next to the executables in `bin/` because the
Windows loader does not search `lib/` for an executable's imports; the gusu and Qt plugins stay
under `lib/`. With an MSVC build, the script copies the MSVC runtime DLLs from the MSVC
redistributable folder into `bin/` (app-local deployment), so the package does not require
installing or updating the machine-wide MSVC redistributable. The Universal CRT
is part of Windows 10 and Windows 11. The scripts run packaged smoke tests and validate the
staged layout before creating the archive.

macOS Apple Silicon releases are built with:

```bash
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release -G Ninja -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build/release -j6
ctest --test-dir build/release -j6 --output-on-failure
scripts/package-macos.sh --build-dir build/release
```

The macOS script writes `dist/gusu-<version>-macOS-<arch>.tar.gz` containing one self-contained
`.app` per product. The bundles carry the Qt frameworks and gusu/QCW libraries in
`Contents/Frameworks`, Qt plugins in `Contents/PlugIns`, the gusu plugins in
`Contents/lib/gusu/plugins/`, and themes, translations and the manual in `Contents/share/`.
The macOS package is unsigned and not notarized; Intel Macs are not packaged yet. The scripts
run packaged smoke tests and validate the staged layout before creating the archive.

See [Getting started](docs/manual/getting-started.md) for first-project instructions and
[Preferences and key bindings](docs/manual/preferences-keybindings.md) for toolchain setup.

## Documentation

- [User manual](docs/manual/index.md)
- Design and maintenance notes are under [`docs/`](docs/); these are developer documents, not a
  replacement for the user manual.
- [Third-party notices](THIRD_PARTY_NOTICES.md)
- [Changelog](CHANGELOG.md)
- [Release checklist](docs/release-checklist.md)

## Repository layout

| Path | Contents |
|---|---|
| `apps/` | The `gusu_cpp`, `gusu_rust` and `gusu_python` application entry points |
| `core/` | Editors, services, LSP client infrastructure, projects, VCS, workbench and contracts |
| `plugins/` | Language editors, build systems, debug, VCS, search and view plugins |
| `htmlview/` | Litehtml-backed HTML view used by Markdown preview |
| `thirdparty/` | QCW, tree-sitter grammars and runtime, md4c and litehtml |
| `translations/` | gusu's Simplified and Traditional Chinese translation sources and compiled catalogs |
| `tests/` | Offscreen CTest executables |
| `docs/` | User manual, screenshots and design notes |

## Contributing and issues

Bug reports and feature requests are welcome at
<https://github.com/kwarph/gusu/issues>. Include the gusu version, platform, tool versions and
reproduction steps. Before opening a large change, read [CONTRIBUTING.md](CONTRIBUTING.md) and
[AGENTS.md](AGENTS.md) for the module boundaries and build/test conventions. Security reports
are covered by [SECURITY.md](SECURITY.md).

## License

gusu is distributed under the BSD-3-Clause license; see [LICENSE](LICENSE). Third-party
components retain their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
