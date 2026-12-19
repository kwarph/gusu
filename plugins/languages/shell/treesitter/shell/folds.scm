; Fold shell command bodies. The controller ignores single-line nodes and falls back to
; indentation above the tree-sitter size cap. Consecutive `#` lines form a comment paragraph.

[
  (function_definition)
  (if_statement)
  (for_statement)
  (while_statement)
  (case_statement)
  (case_item)
  (c_style_for_statement)
  (compound_statement)
  (do_group)
  (subshell)
  (heredoc_redirect)
] @fold

(comment) @comment
