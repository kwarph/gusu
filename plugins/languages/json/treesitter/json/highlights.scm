; Keys, literals and comments for the JSON grammar (which also parses JSONC comments).

(pair
  key: (_) @property)

(string) @string

(number) @number

[
  (null)
  (true)
  (false)
] @constant

(escape_sequence) @escape

(comment) @comment
