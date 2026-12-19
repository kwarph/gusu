# YAML editor

`gsyamleditor` (`SuYamlEditor`) is the language plugin for `.yaml` and `.yml`
files:

- suffixes `yaml` and `yml`, matched case-insensitively;
- vendored [tree-sitter-yaml](https://github.com/tree-sitter-grammars/tree-sitter-yaml)
  v0.7.2 (MIT), built with the core schema, with curated highlights and folds in
  `treesitter/yaml`;
- highlights mapping keys as fields, string/number/boolean/null scalars, comments,
  anchors/aliases as variables, tags as types and directives as keywords; block scalar bodies
  (`key: |` / `key: >`) are left unformatted, because their lines are literal output rather
  than YAML structure (coloring them as structure would show a misleading stream of keys and
  numbers);
- folds `block_mapping_pair` and `block_sequence_item` ranges (`@fold_full`): the marker sits
  on the key/dash line and hides the whole nested value, including its last line;
- `#` line comments only (`supportsBlockComments()` is false), with the shared
  comment-paragraph folding prefix;
- snapshot highlighting for diff/History through `SuSyntaxHighlightProvider`;
- no LSP, schema validation, formatting, Outline or preview. The default 128 KiB
  tree-sitter cap applies; above it `SuYamlHighlighter` provides a stateless,
  viewport-driven lexical fallback (block-style keys, plain/quoted scalars,
  numbers, booleans/null, comments, anchors/aliases, tags and directives) and the
  shared indentation folding fallback keeps the mapping/sequence structure
  foldable. Block scalar bodies are left unformatted; their classification is built by an
  incremental forward scan only as far as the highest visible block needs it and
  reused across format-only repaints and invalidated by actual text edits, so scrolling never rescans
  the prefix for each visible line. Flow collections are left unformatted by this
  fallback.

Tests: `gusu_yaml_editor_plugin_test` and `gusu_yaml_highlighter_test`.
