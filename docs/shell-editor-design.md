# Shell editor

`gsshelleditor` (`SuShellEditor`) is the language plugin for shell scripts:

- suffixes `sh`, `bash`, `zsh` and `ksh`; exact names `.bashrc`, `.bash_profile`, `.bash_login`,
  `.zshrc`, `.zprofile` and `.zlogin`;
- a shell shebang (`sh`, `bash`, `zsh`, `ksh` or `dash`, directly or through `env` with options)
  claims an extension-less script through the registry's content probe; Python and Fish shebangs are not
  claimed;
- vendored `tree-sitter-bash` v0.25.1 (MIT), target `treesitterbash`; Fish is not claimed because
  the grammar is Bash, not Fish;
- curated predicate-free highlights for comments, strings/heredocs, command and function names,
  variables, keywords, numbers and operators; folds for functions, conditionals, loops, cases,
  compounds, subshells and heredocs;
- `#` line comments only, with no block-comment syntax;
- snapshot highlighting for diff/History through `SuSyntaxHighlightProvider`;
- no shell language service, execution, shellcheck or Outline. Above the 128 KiB tree-sitter cap
  the file opens as plain text; folding uses the shared indentation fallback.

Tests: `gusu_shell_editor_plugin_test`.
