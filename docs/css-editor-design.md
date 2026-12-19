# CSS editor

`gscsseditor` (`SuCssEditor`) is the language plugin for plain CSS:

- suffix `css`; SCSS and Less are deliberately not claimed because they are different languages;
- vendored `tree-sitter-css` v0.25.0 (MIT), target `treesittercss`;
- curated predicate-free highlights for comments, selectors, properties, values, at-rules,
  functions and operators; folds for declaration and at-rule blocks;
- `/* ... */` block comments; CSS has no line-comment syntax;
- snapshot highlighting for diff/History through `SuSyntaxHighlightProvider`;
- no CSS language service, validation, formatting or Outline. Above the 128 KiB tree-sitter cap
  the file opens as plain text; folding uses the shared indentation fallback.

Tests: `gusu_css_editor_plugin_test`.
