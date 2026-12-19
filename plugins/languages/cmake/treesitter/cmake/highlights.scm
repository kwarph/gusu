; Curated CMake highlighting query: predicate-free, because the gusu engine maps capture names
; and node ranges only (no #match?/#any-of? evaluation). Keep this file in sync with
; docs/cmake-editor-design.md §3.

(normal_command (identifier) @function)

(function_command (function) @keyword)
(endfunction_command (endfunction) @keyword)
(macro_command (macro) @keyword)
(endmacro_command (endmacro) @keyword)
(if_command (if) @keyword)
(elseif_command (elseif) @keyword)
(else_command (else) @keyword)
(endif_command (endif) @keyword)
(foreach_command (foreach) @keyword)
(endforeach_command (endforeach) @keyword)
(while_command (while) @keyword)
(endwhile_command (endwhile) @keyword)
(block_command (block) @keyword)
(endblock_command (endblock) @keyword)

(quoted_argument) @string
(bracket_argument) @string
(escape_sequence) @string.escape
(line_comment) @comment
(bracket_comment) @comment
(variable) @variable

; Source-list keywords (PRIVATE, FILE_SET, HEADERS, ...) are plain arguments the predicate-free
; query cannot select; the plugin's SuCmakeHighlighter re-colors this capture by its text
; (SuTreeSitterLanguage::refineCaptureRoles). Unknown values keep the Normal role.
(unquoted_argument) @_argument
