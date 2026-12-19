; Fold from the line that owns a nested value. A block mapping node starts at its first key,
; which for `enable_if:` is the child line, so the pair/item is the foldable line instead.
; `fold_full` hides the whole nested body: YAML has no closing-line syntax to keep visible.
[
  (block_mapping_pair)
  (block_sequence_item)
] @fold_full
