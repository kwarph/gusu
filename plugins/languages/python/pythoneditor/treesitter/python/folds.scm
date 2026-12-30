; Python fold ranges.
;
; Statement folds start at the line that owns the suite and hide the whole suite. Python has no
; closing brace, so these use @fold_full; the old `(block)` capture put the marker on the first
; body line and duplicated the header fold. `decorated_definition` is deliberately not captured:
; its first line is a decorator, not the function header, and would produce a second marker above
; the def/class fold.

(function_definition) @fold_full
(class_definition) @fold_full

(if_statement) @fold_full
(elif_clause) @fold_full
(else_clause) @fold_full
(for_statement) @fold_full
(while_statement) @fold_full
(with_statement) @fold_full
(try_statement) @fold_full
(except_clause) @fold_full
(finally_clause) @fold_full
(match_statement) @fold_full
(case_clause) @fold_full

; Bracketed values still keep their closing bracket visible.
(list) @fold
(dictionary) @fold
(set) @fold
(tuple) @fold
(argument_list) @fold
(parameters) @fold
