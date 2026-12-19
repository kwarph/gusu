# JSON editor

`gsjsoneditor` (`SuJsonEditor`) is the language plugin for `.json` files:

- suffix `json`, matched case-insensitively; an exact file name registered by another
  plugin takes precedence over the suffix;
- vendored [tree-sitter-json](https://github.com/tree-sitter/tree-sitter-json)
  v0.24.8 (MIT), with curated highlights and folds in `treesitter/json`;
- highlights keys as fields, string values as strings, numbers, booleans/null as
  builtins, escapes, and comments that already exist in a JSONC-style file;
- folds objects and arrays;
- strict JSON has no comment syntax, so `supportsLineComments()` and
  `supportsBlockComments()` are false: Ctrl+/ and the comment actions are not
  offered;
- snapshot highlighting for diff/History through `SuSyntaxHighlightProvider`;
- no LSP, validation, formatting, Outline or preview. The default 128 KiB
  tree-sitter cap applies; above it `SuJsonHighlighter` provides a stateless,
  viewport-driven lexical fallback (keys as fields, strings, numbers,
  true/false/null, single-line JSONC comments) and the shared brace/comment
  folding fallback keeps the object/array structure foldable (`{`/`}` and
  `[`/`]` ranges, strings skipped). A JSONC block comment that spans lines is
  not carried across blocks in this fallback.

Tests: `gusu_json_editor_plugin_test`.
