; Fold ranges for SQL.
;
; A statement folds from its first line to its last, keeping the first line visible.
; Single-line statements produce no fold range and are skipped by SuFoldingController.
(statement) @fold
(block) @fold
(column_definitions) @fold
(case) @fold
(subquery) @fold
(cte) @fold

; SQL block comments fold as one construct; consecutive `--` lines are grouped into one
; paragraph fold by SuFoldingController (three lines minimum).
(comment) @comment_fold
(comment) @comment
