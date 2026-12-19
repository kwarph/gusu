; Curated CSS highlighting for the CSS grammar. Predicate-free by design.

(comment) @comment

(tag_name) @type
(nesting_selector) @type
(universal_selector) @type

(class_name) @field
(id_name) @field
(namespace_name) @field
(property_name) @field
(feature_name) @field
(attribute_name) @field

(attribute_selector (plain_value) @string)
(string_value) @string
(color_value) @constant

(integer_value) @number
(float_value) @number
(unit) @type

(function_name) @function
(at_keyword) @keyword
"@media" @keyword
"@import" @keyword
"@charset" @keyword
"@namespace" @keyword
"@supports" @keyword
"@keyframes" @keyword
(important) @keyword
(to) @keyword
(from) @keyword

[
  "and"
  "or"
  "not"
  "only"
] @keyword

[
  "~"
  ">"
  "+"
  "-"
  "*"
  "/"
  "="
  "^="
  "|="
  "~="
  "$="
  "*="
] @operator
