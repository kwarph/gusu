; Python highlights for the predicate-free gusu engine.
;
; Upstream relies on #match? predicates for builtins, constructors and constants. The engine
; does not evaluate predicates, so those value rules live in
; SuPythonTreeSitterHighlighter::refineCaptureRole() and this query only describes structure.

(identifier) @variable

(attribute attribute: (identifier) @property)

(call function: (identifier) @function)
(call function: (attribute attribute: (identifier) @function.method))

(function_definition name: (identifier) @function)
(class_definition name: (identifier) @type)

(decorator (identifier) @function)
(decorator (attribute attribute: (identifier) @function))

(type (identifier) @type)

(none) @constant.builtin
(true) @constant.builtin
(false) @constant.builtin

(integer) @number
(float) @number

(comment) @comment
(string) @string
(escape_sequence) @escape

"as" @keyword
"assert" @keyword
"async" @keyword
"await" @keyword
"break" @keyword
"case" @keyword
"class" @keyword
"continue" @keyword
"def" @keyword
"del" @keyword
"elif" @keyword
"else" @keyword
"except" @keyword
"finally" @keyword
"for" @keyword
"from" @keyword
"global" @keyword
"if" @keyword
"import" @keyword
"lambda" @keyword
"match" @keyword
"nonlocal" @keyword
"pass" @keyword
"raise" @keyword
"return" @keyword
"try" @keyword
"while" @keyword
"with" @keyword
"yield" @keyword
