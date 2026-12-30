; Python fold ranges.
;
; Each suite (`block`) folds from the header that owns it and hides its whole body. The
; controller anchors the range at the parent node, so `try` hides only its own body while
; `except`/`finally` stay visible, and `if`/`elif`/`else` keep separate markers. This avoids
; capturing the first body line (which produced duplicate markers under the header) and avoids
; capturing a whole statement node (which hid sibling clauses). Decorators are not captured, so
; a decorated function folds at its def line rather than at the decorator.

(block) @fold_suite

; Bracketed values still keep their closing bracket visible.
(list) @fold
(dictionary) @fold
(set) @fold
(tuple) @fold
(argument_list) @fold
(parameters) @fold
