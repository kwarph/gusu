; Rust highlights for the predicate-free gusu engine.
;
; Upstream tree-sitter-rust selects uppercase constants, constructors and type paths with
; #match? predicates. The engine does not evaluate predicates, so those value rules live in
; SuRustHighlighter::refineCaptureRole() and this query only describes structure.

; Identifiers

(type_identifier) @type
(primitive_type) @type.builtin
(field_identifier) @property
(identifier) @variable
(parameter (identifier) @variable.parameter)
(self) @variable.builtin

; Calls and macros

(call_expression function: (identifier) @function)
(call_expression function: (field_expression field: (field_identifier) @function.method))
(call_expression function: (scoped_identifier name: (identifier) @function))

(generic_function function: (identifier) @function)
(generic_function function: (scoped_identifier name: (identifier) @function))
(generic_function function: (field_expression field: (field_identifier) @function.method))

; Macro arguments are parsed as token trees rather than expressions. A callee inside one is
; still a call; checking the nested tree's delimiter keeps indexing (`arr[0]`) out.
(token_tree
  (identifier) @function
  .
  (token_tree
    "("))

; Turbofish calls inside a token tree (`foo::<T>(...)`) have the type arguments between the
; callee and its argument list.
(token_tree
  (identifier) @function
  .
  "::"
  .
  "<")

(macro_invocation macro: (identifier) @function.macro)
(macro_definition name: (identifier) @function.macro)

; Definitions

(function_item name: (identifier) @function)
(function_signature_item name: (identifier) @function)

; Comments

(line_comment) @comment
(block_comment) @comment
(line_comment (doc_comment)) @comment.documentation
(block_comment (doc_comment)) @comment.documentation

; Literals

(char_literal) @string
(string_literal) @string
(raw_string_literal) @string
(boolean_literal) @constant.builtin
(integer_literal) @number
(float_literal) @number
(escape_sequence) @escape

; Attributes and lifetimes

(attribute_item) @attribute
(inner_attribute_item) @attribute
(lifetime) @label
(label) @label

; Keywords

"as" @keyword
"async" @keyword
"await" @keyword
"break" @keyword
"const" @keyword
"continue" @keyword
"default" @keyword
"dyn" @keyword
"else" @keyword
"enum" @keyword
"extern" @keyword
"fn" @keyword
"for" @keyword
"gen" @keyword
"if" @keyword
"impl" @keyword
"in" @keyword
"let" @keyword
"loop" @keyword
"macro_rules!" @keyword
"match" @keyword
"mod" @keyword
"move" @keyword
"pub" @keyword
"raw" @keyword
"ref" @keyword
"return" @keyword
"static" @keyword
"struct" @keyword
"trait" @keyword
"type" @keyword
"union" @keyword
"unsafe" @keyword
"use" @keyword
"where" @keyword
"while" @keyword
"yield" @keyword

(crate) @keyword
(super) @keyword
(mutable_specifier) @keyword
(use_list (self) @keyword)
(scoped_use_list (self) @keyword)
(scoped_identifier (self) @keyword)
