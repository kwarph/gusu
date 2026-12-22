# Changelog

All notable changes are recorded here. gusu follows a simple pre-1.0 version series; the current
release is the `0.1.x` public preview.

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
