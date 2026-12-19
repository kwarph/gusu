; Curated shell highlighting for the Bash grammar.

(comment) @comment

[
  (string)
  (raw_string)
  (heredoc_body)
  (heredoc_start)
] @string

(command_name) @function
(variable_name) @variable
(function_definition name: (word) @function)
(file_descriptor) @number
(number) @number

[
  (command_substitution)
  (process_substitution)
  (expansion)
] @variable

[
  "case"
  "do"
  "done"
  "elif"
  "else"
  "esac"
  "export"
  "fi"
  "for"
  "function"
  "if"
  "in"
  "select"
  "then"
  "unset"
  "until"
  "while"
] @keyword

[
  "$"
  "&&"
  ">"
  ">>"
  "<"
  "|"
] @operator
