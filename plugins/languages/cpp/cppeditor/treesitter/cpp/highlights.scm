; Vendored/curated highlights for tree-sitter-cpp v0.23.4 (MIT).
; Capture names are mapped to SuHighlightRole by SuTreeSitterHighlighter.

(comment) @comment

(string_literal) @string
(system_lib_string) @string
(raw_string_literal) @string
(char_literal) @string
(number_literal) @number

(primitive_type) @type
(type_identifier) @type
(namespace_identifier) @namespace
(auto) @type

(this) @variable.builtin
(null "nullptr" @constant)
(true) @constant
(false) @constant
(type_qualifier) @keyword
(storage_class_specifier) @keyword

[
  "catch"
  "class"
  "co_await"
  "co_return"
  "co_yield"
  "constexpr"
  "constinit"
  "consteval"
  "delete"
  "explicit"
  "final"
  "friend"
  "mutable"
  "namespace"
  "noexcept"
  "new"
  "override"
  "private"
  "protected"
  "public"
  "template"
  "throw"
  "try"
  "typename"
  "using"
  "concept"
  "requires"
  "virtual"
  "return"
  "break"
  "case"
  "continue"
  "default"
  "do"
  "else"
  "enum"
  "extern"
  "for"
  "goto"
  "if"
  "inline"
  "operator"
  "sizeof"
  "struct"
  "switch"
  "typedef"
  "union"
  "while"
] @keyword

(preproc_directive) @preprocessor
(preproc_include) @preprocessor
(preproc_def) @preprocessor
(preproc_function_def) @preprocessor
(preproc_if) @preprocessor
(preproc_ifdef) @preprocessor
(preproc_else) @preprocessor
(preproc_elif) @preprocessor
(preproc_elifdef) @preprocessor

(preproc_def name: (identifier) @macro)
(preproc_function_def name: (identifier) @macro)

; A field declaration covers data members through direct, pointer, reference and array
; declarators; member functions are overridden by the function_declarator rule below.
(field_declaration (field_identifier) @field)
(field_declaration (pointer_declarator (field_identifier) @field))
(field_declaration (reference_declarator (field_identifier) @field))
(field_declaration (array_declarator (field_identifier) @field))
(field_expression field: (field_identifier) @field)

; The callee expression is captured precisely: a broad `(_)` would color the whole
; `impl->writeFile` (including the object) as the function name.
(call_expression function: (identifier) @function)
(call_expression function: (field_expression field: (field_identifier) @function))
(call_expression function: (qualified_identifier name: (identifier) @function))

(function_declarator declarator: (identifier) @function)
(function_declarator declarator: (qualified_identifier name: (identifier) @function))
(function_declarator declarator: (field_identifier) @function)
(template_function name: (identifier) @function)
(template_method name: (field_identifier) @function)

; A destructor name is the function name in both a declaration (`~Foo() override;`) and an
; out-of-class definition (`Foo::~Foo()`), so it gets the same Function role as a method.
(destructor_name) @function

; An out-of-line member definition such as `SuFindBar::SuFindBar(...)` or
; `void SuFindBar::showFind()`. The grammar has no symbol table, so it names the qualifier a
; namespace_identifier even when it is the class; color it like the class declaration (Type)
; instead of like a namespace. Only the immediate scope of the function name is captured, so
; the outer namespace in `ns::Foo::bar()` keeps its Namespace role. Namespace-qualified free
; functions (`ns::helper()`) are the unavoidable exception: they take the Type role too.
(function_definition
  declarator: (function_declarator
    declarator: (qualified_identifier
      scope: (namespace_identifier) @type
      name: (identifier))))
(function_definition
  declarator: (function_declarator
    declarator: (qualified_identifier
      scope: (namespace_identifier) @type
      name: (destructor_name))))

; Error recovery for a forward declaration that follows a macro the grammar does not know
; (for example QT_BEGIN_NAMESPACE). The class keyword stays a keyword; the name is a type.
(declaration
  (ERROR (identifier) @keyword)
  (identifier) @type)
