; Predicate-free Make highlighting query. Upstream uses #eq?/#any-of?/#spell and
; #set! priority, which the gusu engine does not evaluate.

(comment) @comment

(conditional
  (_
    [
      "ifeq"
      "else"
      "ifneq"
      "ifdef"
      "ifndef"
    ] @keyword)
  "endif" @keyword)

(rule
  [
    ":"
    "::"
    "|"
    "&:"
  ] @operator)

(rule
  (targets
    (word) @function))

(rule
  (prerequisites
    (word) @string.special.path))

[
  "export"
  "unexport"
  "include"
  "-include"
  "define"
  "endef"
  "override"
] @keyword

(include_directive
  filenames: (list
    (word) @string.special.path))

(variable_assignment
  name: (word) @variable
  [
    "?="
    ":="
    "::="
    "+="
    "="
  ] @operator)

(shell_assignment
  name: (word) @variable
  "!=" @operator)

(define_directive
  name: (word) @function)

(variable_reference
  (word) @variable)

(automatic_variable) @variable

(recipe_line
  "@" @character.special)


"\\" @punctuation.special
