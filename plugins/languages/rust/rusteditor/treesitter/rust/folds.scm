; Rust fold ranges.
;
; The first line of each capture stays visible; folding hides the lines after it. Single-line
; constructs produce no fold range and are skipped by SuFoldingController.

(block) @fold
(declaration_list) @fold
(field_declaration_list) @fold
(enum_variant_list) @fold
(use_list) @fold

; Multi-line block comments fold as one construct; consecutive `//` lines are grouped by
; SuFoldingController into a paragraph fold (three lines minimum). `@comment` is a grouping hint,
; not a fold range by itself.
(block_comment) @comment_fold
(line_comment) @comment
