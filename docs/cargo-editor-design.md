# TOML editor

`gstomleditor` (`SuTomlEditor`; the view type id is `gusu.SuCargoTomlEditor`,
kept stable so saved sessions restore) is the language plugin for TOML files:

- suffix `.toml`, plus the exact file name `Cargo.lock` (so `Cargo.toml` opens
  through the suffix);
- vendored [tree-sitter-toml](https://github.com/tree-sitter-grammars/tree-sitter-toml)
  v0.7.0 (MIT), parser/scanner and upstream highlights checked in;
- curated highlights: comments, table headers, keys (Field), strings,
  numbers, booleans (Builtin), dates; table/array/inline-table folds;
- Ctrl+click and Go to Definition (F12) open an existing quoted path: a
  directory resolves to its child `Cargo.toml`, so `path = "../dep"` and
  `[workspace] members = ["crates/foo"]` work. Non-path strings such as
  registry versions simply find no file; comments are ignored;
- while Ctrl is held over a link, it is underlined and shows the pointing-hand cursor;
- snapshot highlighting for diff/History and `#` line comments.

The editor does not interpret Cargo metadata (dependency resolution, feature
unification, workspace inheritance); it only navigates literal paths that
exist on disk. It also does not synchronize dependencies or members with
ProjectView.

Tests: `gusu_toml_highlighter_test` and `gusu_toml_editor_plugin_test`.
