; Python fold ranges.
;
; Each suite (`block`) folds from the header that owns it and hides its whole body. The
; controller anchors the range at the parent node, so `try` hides only its own body while
; `except`/`finally` stay visible, and `if`/`elif`/`else` keep separate markers. This avoids
; capturing the first body line (which produced duplicate markers under the header) and avoids
; capturing a whole statement node (which hid sibling clauses). Decorators are not captured, so
; a decorated function folds at its def line rather than at the decorator.
;
; Consecutive `#` lines become one paragraph fold (three lines minimum, handled by the shared
; controller). A standalone string expression is a module/class/function docstring or another
; comment-like block; only multiline ranges fold, and strings assigned to variables or passed
; as arguments stay with their code.

(block) @fold_suite
(comment) @comment
(module (string) @comment_fold_full)
(block (string) @comment_fold_full)

; Bracketed values still keep their closing bracket visible.
(list) @fold
(dictionary) @fold
(set) @fold
(tuple) @fold
(argument_list) @fold
(parameters) @fold
