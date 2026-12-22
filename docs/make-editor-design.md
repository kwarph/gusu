# Makefile editor

`gsmakeeditor` (`gusu.SuMakeEditor`) is the language plugin for plain Make:

- exact names `GNUmakefile`, `Makefile`, `makefile`, plus `*.mk`;
- vendored [tree-sitter-make](https://github.com/tree-sitter-grammars/tree-sitter-make) v1.1.1
  (MIT), parser and upstream queries checked in;
- curated, predicate-free highlights: comments, conditionals, targets, prerequisites,
  variable assignments/references, include paths, recipe `@`;
- folds from the conditional/rule/define nodes;
- Ctrl+click and Go to Definition (F12) open an existing file token at the cursor:
  prerequisites and `include` paths are the common cases. Tokens containing `$`, `%`,
  `*` or `?` are not expanded; comments are ignored;
- while Ctrl is held over a link, it is underlined and shows the pointing-hand cursor;
- snapshot highlighting for diff/History;
- `#` line/end-of-line comments;
- Tab always inserts a literal tab in this editor, regardless of the global
  Editor `Insert spaces` preference: Make recipes require tabs. The preference
  controls other editors.

There is no Makefile build-file synchronizer. Plain Make has no portable source-list model
(variables, wildcards, pattern rules and includes all participate), so project-resource
synchronization is CMake/Meson-only by design. The Make build adapter is described in
`docs/build-system-design.md` §8.4.

Tests: `gusu_make_highlighter_test` and `gusu_make_editor_plugin_test` cover the queries,
plugin/file-type registration, editor syntax and Ctrl+click navigation.
