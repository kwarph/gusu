; Fold ranges for C/C++.
;
; The first line of each capture stays visible; folding hides the lines after it. A construct
; with the opening brace on its signature line therefore folds from the line below the signature.
; Single-line constructs produce no fold range and are skipped by SuFoldingController.

(compound_statement) @fold
(field_declaration_list) @fold
(enumerator_list) @fold
(namespace_definition) @fold
(linkage_specification) @fold
(preproc_if) @fold
(preproc_ifdef) @fold
(preproc_elif) @fold
(preproc_elifdef) @fold
(preproc_else) @fold
(comment) @comment_fold

; Consecutive `//` lines are grouped by SuFoldingController into one paragraph fold (three
; lines minimum). `@comment` is not a fold range by itself, so a single comment line adds no
; marker.
(comment) @comment
