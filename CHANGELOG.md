# Changelog

All notable changes are recorded here. gusu follows a simple pre-1.0 version series; the current
release is the `0.2.x` public preview.

## [0.2.0] - preview

### Added

- The Python IDE product (`gusu_python`): Python projects and language support, tree-sitter
  editing with comment and standalone docstring folding, a type-checker language service,
  interpreter management and the status-bar interpreter selector, Run/Debug Current File and
  module run configurations, debugpy debugging, and Ruff/Black formatting.
- Non-UTF-8 text encodings: UTF-8/16/32, Latin-1, System and legacy encodings through
  Core5Compat, with save, reopen and convert actions; project path encoding rules; and
  configurable decoding for build/tool output.
- A shared-folder welcome page with quick-start/help links and a ten-row Recent Files list, plus
  explicit IDE identity for the C/C++, Rust and Python products.
- One application icon for every window of a product, including detached views, plus per-product
  Windows executable icons.
- Copy, Select All, Find and independent zoom actions in the Markdown and HTML previews.
- Rust lexical highlighting and folding fallback for large files, rustc/compiler diagnostics
  parsing, and macro token-tree call symbols.

### Fixed

- rust-analyzer diagnostics publish after the workspace finishes loading.
- A restored window keeps the shared-folder welcome page when no tab is open.
- Triple-click in the HTML and Markdown previews selects the whole visual line instead of
  clearing the word selected by the double click.
- Cargo clean is scoped to the active profile and Cargo owns its target directory.
- Windows: lldb-dap no longer hangs on Python startup, versioned debugger executables and
  compiler suffixes are discovered, multi-config builds and CTest work, and atomic file
  replacement retries.
- Clangd compatibility for clang-format and fallback across clangd versions; caller paths stay
  clean.
- Editor: fixed-pitch default font, faded visible whitespace glyphs, HiDPI icon rendering, and
  live relabelling of view actions and Color/Outline filters.
- Python suite folding ranges and comment/docstring folding behaviour.
- VCS Git discovery output validation and service errors; the VCS console appears before the
  Build console; the selected process Stop label is red.
- Build Configure requires a generated build tree.
- MSVC build/link fixes and Windows tool resolution for Rust, Cargo and Python.

### Changed

- CI runs the full ctest suite on macOS and Windows as well as Linux; the release workflow
  publishes Linux and Windows packages.
- CI actions use Node.js 24-compatible releases, and the Windows LLDB setup provides Python 3.10.
- Built-in plugin versions now report the application version automatically.

## [0.1.1] - preview

### Added

- Per-editor zoom via Ctrl++/Ctrl+=, Ctrl+-, Ctrl+0 and Ctrl+wheel, with a status-bar percentage
  that resets to 100% when clicked.
- Word wrap with a continuation marker in the line-number gutter and Word Wrap toggles on the
  main tool bar, the console/run-console and diff top-right tool bars, and the Edit menu;
  consoles and the unified diff follow the setting, while side-by-side diff stays unwrapped for
  row alignment.
- Show Whitespace: spaces and tabs render as visible glyphs, toggled from the main tool bar,
  Edit menu and Preferences.

### Fixed

- Avoided an MSVC 19.52 Release crash while laying out inline content in the Markdown/HTML
  preview (the litehtml intrinsic-width workaround).
- Draw Markdown/HTML preview text on litehtml's baseline so mixed-script runs stay aligned.
- Fixed editor, preview, completion and debug issues found during 0.1.0 validation: Markdown
  preview selection colors and bold headings, block-comment fold previews, same-line YAML folds,
  LSP completion generation, selection highlight damage and GDB 15 breakpoint configuration.

### Changed

- CI uses Node.js 24-compatible action releases.

## [0.1.0] - preview

### Added

- C/C++ IDE with clangd language features, CMake/Meson/Make projects, build/run/debug and Git.
- Rust IDE with rust-analyzer, Cargo, lldb-dap and a separate Rust product/profile.
- Shared editor infrastructure: tabs, sessions, find/replace, tree-sitter highlighting and
  folding, Outline, navigation history, Vim mode and snapshot highlighting.
- Markdown editor with live litehtml preview, code-block copy, local image lightbox and heading
  Outline.
- Read-only image viewer for local image files.
- XML, HTML, CSS and Shell syntax editors with file-type detection and Open With support.
- Filterable **Open With > Other...** dialog over all text editors.
- English, Simplified Chinese and Traditional Chinese interface translations with live UI relabeling.
- Linux CI workflow and MkDocs-based user manual.

### Known limitations

- The preview is Linux-first; Windows and macOS are not validated.
- XML, HTML, CSS and Shell editors do not provide language services, previews, validation or
  formatting.
- Rust has manual formatting but no format-on-save switch.
- The image viewer is read-only and has no zoom/pan UI.
