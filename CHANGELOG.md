# Changelog

All notable changes are recorded here. gusu follows a simple pre-1.0 version series; the current
release is the `0.1.x` public preview.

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
