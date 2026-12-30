# C/C++ Syntax Highlighting Design

## 1. Context and goal

`SuTextEditor` owns a `SuDocument` (a `QTextDocument`) and a `SuPlainTextViewer`; the C++ plugin
(`SuCppEditor`) adds clangd, the Outline model and the highlighter. `gusucore` links the vendored
tree-sitter runtime only; the `tree-sitter-cpp` grammar and the curated highlights query are
linked into `gscppeditor`, so the core engine classes never name a language.

Semantic coloring (clangd semantic tokens) is out of scope. Syntax role colors and theme
selection are managed by [`editor-theme-design.md`](editor-theme-design.md); the highlighter
consumes `SuEditorTheme`.

## 2. Architecture

```text
SuCppEditor
  ├─ SuTextEditor ─ SuDocument ─ QTextDocument
  │                  └─ SuDocumentSyntax          (one tree, the only writer)
  │                       └─ SuHighlighter : QSyntaxHighlighter
  │                            ├─ SuTreeSitterHighlighter  (≤128 KiB, query captures)
  │                            └─ SuCppHighlighter          (larger files / fallback)
  └─ SuPlainTextViewer
       └─ extra selections: current line + owner-keyed SuTextDecoration lists
```

- The highlighter attaches to the `QTextDocument`; it never changes text or the undo stack.
  `QSyntaxHighlighter::setFormat()` is the presentation path. SuHighlighter is the seam: theme,
  role formats and `isAvailable()`.
- `SuCppEditor::documentOpened()` installs a `SuDocumentSyntax` built from
  `suCppTreeSitterLanguage()` and then asks the session whether the file fits and parses. The
  highlighter is recreated from that session; when the session is unavailable the editor keeps
  the lexical engine. The highlighter is a child of the document and is destroyed with it.
  The constructor does not install the lexical fallback first: `setPlainText()` would format
  every block for a highlighter that `documentOpened()` immediately replaces.
- Compiled tree-sitter queries are shared process-wide by grammar, purpose and query text, so a
  `SuDocumentSyntax` session reuses the same `TSQuery` while keeping its own tree and generation
  counter.
- The tree belongs to the session, not to the highlighter: the highlighter only reads it, so a
  second consumer can reuse the same tree instead of parsing again. `SuCppOutlineMetadata`
  borrows the session tree for the current document (it falls back to a local parse when the
  session is unavailable or behind the buffer) and parses included headers from disk with a
  `(canonical path, mtime)` LRU cache. Folding reuses the same session through
  `SuFoldingController` (see [`folding-design.md`](folding-design.md)).
- `SuTextEditor` itself stays language-neutral; it owns the optional session and destroys it
  before the document, because `QSyntaxHighlighter` emits `contentsChange` while detaching.
  `SuGenericEditor` gets neither a session nor a syntax highlighter.

- Decorations (current line, pair matching, find hits, search matches, occurrences and
  diagnostics) are owned by `SuPlainTextViewer`, which composes one `setExtraSelections()` list.
  Owners use a stable string key so they cannot overwrite each other.

## 3. Theme

`SuEditorTheme` holds one color and an optional glyph style per `SuHighlightRole`. The built-in
defaults are:

| Role | Light default | Dark default |
|---|---|---|
| Normal | `#1f1f1f` | `#d4d4d4` |
| Keyword | `#0000c0` | `#569cd6` |
| Type | `#267f99` | `#4ec9b0` |
| Builtin | `#7a3e9d` | `#c586c0` |
| Number | `#098658` | `#b5cea8` |
| String | `#a31515` | `#ce9178` |
| Comment | `#6f6f6f`, italic | `#9a9a9a`, italic |
| Preprocessor | `#808000` | `#d7ba7d` |
| Function | `#795e26` | `#dcdcaa` |
| Field | `#b45309` | `#e0a060` |
| Variable | `#001080` | `#9cdcfe` |
| Namespace | `#267f99` | `#4ec9b0` |
| Macro | `#795e26` | `#d7ba7d` |
| Operator | `#1f1f1f` | `#d4d4d4` |

`SuEditorThemeManager` supplies the active theme from the theme files, and
`SuEditorTheme::fromPalette()` resolves it from the UI palette (or from the pinned theme when
follow-UI is off). `SuCppEditor` refreshes the theme on
`PaletteChange`/`ApplicationPaletteChange` and on the theme-changed topic; a theme change
rehighlights without touching the document. `QSyntaxHighlighter::rehighlight()` emits
`QTextDocument::contentsChanged` (but not `contentsChange`), so a consumer that treats
`contentsChanged` as "the text was edited" must compare the text. `SuLspEditorSupport` does
this, so a theme switch does not send a didChange or clear the Problems records.
`SuTextViewer::textChanged` is emitted from `QTextDocument::contentsChange`, not
`QPlainTextEdit::textChanged`, so format-only highlighter repaints are not reported as edits and
do not schedule pair matching or occurrence updates. The viewer adjusts its stored decoration
ranges before emitting, so consumers still see the edits in order.

A theme switch repolishes every widget and delivers a burst of `StyleChange` events per viewer
(one per stylesheet pass), not just one `PaletteChange`. The refresh is therefore coalesced:
`SuPlainTextViewer` repairs its extra selections and notifies decoration owners once per
event-loop turn, and a hidden tab defers both that repair and `SuCppEditor`'s rehighlight until
it is shown. `SuEditorProblems` only repaints its existing mapped ranges on a palette change
(the ranges do not move); it does not remap every record. The cost of a switch therefore tracks
the visible editor content instead of the number of open files.

Theme files and the **Appearance > Editor** selection are the user-facing theme configuration;
the highlighter only needs `setTheme()` and the role formats. Per-role color and glyph editing
lives in the theme JSON rather than an application dialog
(see [`editor-theme-design.md`](editor-theme-design.md)).

## 4. Lexical fallback (`SuCppHighlighter`)

The fallback is intentionally lexical and cheap. It colors:

- line comments and block comments (block state spans lines);
- string and character literals, including escaped quotes;
- numbers, including digit separators and exponent signs;
- preprocessor lines (a `#` at the first non-space position), with the path of an
  `#include`/`#include_next`/`#import` directive in the String role;
- C/C++ keywords, builtin types and builtin constants;
- function names recognized by a following `(`;
- all-uppercase identifiers as macro-like tokens.

It leaves other identifiers at the normal text color; true variable/type/namespace classification
needs a syntax tree or semantic information. Limits:

- multi-line raw strings are not tracked across blocks;
- preprocessor continuation lines are not joined;
- comments inside strings and strings inside comments are handled correctly by the scanner, but
  there is no macro expansion;
- user-defined types, namespaces and variables are not classified.

Files within the tree-sitter size cap use the engine in §5, where these lexical limits do not
apply.

Rust has a plugin-local fallback, `SuRustHighlighter`, with the same viewport mechanism. It is
stateful like the C/C++ fallback but additionally tracks nested block-comment depth and the hash
delimiter of a raw/byte string across blocks. It colors line/block comments, regular and raw
strings, character literals versus lifetimes, numbers, keywords, primitive types, attributes,
macros, function definitions/calls, fields and uppercase constants/constructors. User-defined
types in type positions and unresolved paths stay unclassified, and a multi-line attribute is
colored only through its first line. The editor and `suRustHighlightSnapshot()` use this
fallback above the cap or when the grammar/query is unavailable.

Python has the analogous `SuPythonHighlighter` / `SuPythonTreeSitterHighlighter` pair. The
fallback tracks triple-quoted and backslash-continued strings across blocks and colors comments,
strings with r/b/f/u prefixes, keywords, builtins, function/class definitions, decorators, calls
and attribute fields. The tree-sitter query is curated predicate-free; builtin functions/types,
`self`/`cls` and SCREAMING_SNAKE constants are refined to Builtin.

## 5. Tree-sitter engine

`SuSyntaxTree` (`core/editor`) owns `TSParser`/`TSTree`, a UTF-8 source mirror, and UTF-16/UTF-8
line-start maps. Its constructor takes a `const TSLanguage*`, so it never names a grammar.
`reset()` performs a full parse and accepts a UTF-8 byte cap (over the cap it returns false
without parsing); `applyEdit()` reads the edit's old byte range and points from the maps, rebuilds
the mirror from the current document text, calls `ts_tree_edit()` and reparses incrementally. It
returns the changed byte ranges and a `fullReparse` flag. All UTF-16/UTF-8 conversions live in
this class, never in capture code.

A language may install a `SourceNormalizer` on the tree (`SuTreeSitterLanguage::sourceNormalizer`).
It rewrites the parse mirror **without changing its byte length** and returns the original byte
ranges it rewrote. `gscppeditor` uses it to neutralize Qt/C++ macros the grammar cannot parse:
`GUSU_EXPORT`, `Q_OBJECT`, `Q_GADGET`, `Q_NAMESPACE`, `QT_BEGIN_NAMESPACE`, `QT_END_NAMESPACE`,
`signals:`/`slots:`/`Q_SIGNALS:`/`Q_SLOTS:` (including `public/private/protected` access sections),
`emit`/`Q_EMIT`, the common `Q_*` declaration macros and every `Q_*_EXPORT` module macro
(`Q_CORE_EXPORT`, `Q_GUI_EXPORT`, ...) become same-length C++ placeholders. The export macros
matter because tree-sitter-cpp otherwise parses `class Q_CORE_EXPORT QString { friend class
::tst_QString; }` as a function definition, which also mis-parses the friend declaration. The document text and every
byte offset stay unchanged; the tree simply parses the class instead of an ERROR. The mirror is
rebuilt from the authoritative text on every edit, so an undo that restores a macro gets
normalized again. An edit that intersects a rewritten token forces a full parse, because
re-normalization can change bytes outside the edited span; every other edit stays incremental.
The returned ranges travel to the highlighter, which paints the original text as Macro.

`SuTreeSitterLanguage` (`core/editor`) is the data a document needs: an id, the grammar function,
a query map keyed by purpose (`"highlights"`, `"folds"`), capture overrides and the size cap.
`gscppeditor` supplies the C++ one through `suCppTreeSitterLanguage()`: the grammar, the curated
`treesitter/cpp/highlights.scm` as a plugin resource, and the C++ capture overrides.

`SuDocumentSyntax` (`core/editor`) is the document-level session and the only writer. It applies
every `QTextDocument::contentsChange` to the tree, bumps a generation counter and emits
`changed(generation)` after the tree is current; it also compiles and caches queries on demand.
Consumers only read. A reparse invalidates `TSNode` values, so a consumer must consume them
immediately or store UTF-16 offsets together with the generation.

`SuTreeSitterHighlighter` is a consumer: it takes the session, resolves the `"highlights"` query,
converts each query capture id to a role once, and on every generation change walks the query
cursor, converts each capture's node to UTF-16 and clips the range into one span per intersecting
text block. Spans overlap (a preprocessor line and its include string, a field declaration and a
member function, a type and a constructor call), so each character gets the role with the highest
priority; equal priorities keep the capture applied last. The order is Comment, Function, Field, String,
Macro, Keyword, Type, Number, Preprocessor, Builtin, Namespace, Variable, Operator, Normal; the
normalizer's macro ranges are applied after the query but lose to Comment, Function, Field and
String.
`highlightBlock()` then applies the resolved spans with `SuHighlighter`. Capture names map by
"exact override, then exact default, then the longest dotted prefix":

| Capture (or prefix) | Role |
|---|---|
| `comment*` | Comment |
| `string*`, `char*`, `escape*` | String |
| `number` | Number |
| `keyword*` | Keyword |
| `type*` | Type |
| `namespace` | Namespace |
| `function*` | Function |
| `field*`, `property*` | Field |
| `variable*` | Variable |
| `constant*` | Builtin |
| `preproc`, `preprocessor` | Preprocessor |
| `macro` | Macro |
| `operator` | Operator |

The curated C++ query also captures `system_lib_string` as String (so `<QObject>` and
`"SuGlobal.h"` agree), `field_declaration`/`field_expression` field identifiers as Field,
`destructor_name` as Function (so `~Foo()` matches the method/constructor color in both a class
declaration and an out-of-class definition), and an error-recovery declaration whose class
keyword is inside an ERROR node and whose name is the following identifier as Type. Normalized
macro ranges are applied after the query; Comment, Function, Field and String outrank them.

Callee captures are node-specific: an identifier, a `field_expression`'s `field`, or a
`qualified_identifier`'s `name`. A broad `(call_expression function: (_) @function)` would color
the whole `impl->writeFile` expression (the object as well as the method), so the object's color
would change between a field read and a method call. With the specific captures, `impl` remains a bare
identifier (Normal), `readOnly`/`path` are Field, and `writeFile` is Function. An unqualified
member object in a `.cpp` is still not semantically known as a field; only declarations and
explicit `.`/`->` field names get the Field role.

A qualified function definition is captured separately: the immediate `scope` of
`Foo::Foo(...)`, `void Foo::run()` and `Foo::~Foo()` is the class, but the grammar names it a
`namespace_identifier` because it has no symbol table. The curated query therefore paints that
scope as Type, matching the class declaration, while the constructor/method name keeps its
Function capture. Only the innermost scope is targeted, so the `ns` in `ns::Foo::bar()` stays
Namespace; a namespace-qualified free function such as `ns::helper()` also takes the Type role,
which is the unavoidable limit of a predicate-free query.

C++ overrides `variable.builtin` (`this`) and `type.builtin` to Builtin, `function.macro` to Macro
and `keyword.operator` to Operator, so the tree-sitter colors match the lexical fallback. It
also sets `refineCaptureRoles` and uses `SuCppTreeSitterHighlighter`: an uppercase
`namespace_identifier` qualifier becomes Type (`QAnyStringView::toQChar`) while a lowercase one
stays Namespace (`std::`), and a keyword-shaped identifier left by error recovery returns to
Keyword. Any other capture (punctuation, brackets, attributes) stays Normal and is deliberately
not colored.

The query covers comments, string/char/raw strings, numbers, primitive and user-defined types,
namespaces, `this`, booleans/nullptr, control/storage/qualifier keywords, preprocessor
directives, macros, function declarations and call targets. It has no predicates; the C API
capture names are the only mapping input.

The session applies the edit before the highlighter repaints — the session is created first and
Qt delivers `contentsChange` to receivers in connection order — and the highlighter then rebuilds
its spans and calls `rehighlight()`; QSyntaxHighlighter's own changed-block pass may run first,
but the explicit rehighlight makes the final state correct. Parsing and span building stay on the
GUI thread.

### Engine selection and fallback

- `SuCppEditor::documentOpened()` creates the session from `suCppTreeSitterLanguage()`. The
  session's `isAvailable()` is false for a missing grammar, an incomplete language descriptor or
  a document over `sizeLimit` UTF-8 bytes; a missing or invalid query makes the highlighter
  unavailable instead. The cap is the measured interactive cut-off, not a hard file limit, and
  lives in the language data rather than in the editor.
- A larger file, a missing/invalid query, a missing tree-sitter language or a null initial parse
  selects the lexical `SuCppHighlighter` silently. The fallback uses viewport-driven formatting
  for large documents: `SuDocumentSyntax` marks the session `isSizeCapped()`, `SuCppEditor`
  installs `SuViewportHighlighter` on the lexical fallback, and
  `SuHighlighter::setViewportBlockRange()` keeps the lexer state pass over every block while
  `setRoleFormat()` ranges are produced only for the visible blocks plus an 80-block margin. The
  highlighter caches which blocks it has formatted for the active theme and text; as the view
  scrolls, the coordinator refreshes the range and only visible blocks that are not cached go
  through `QSyntaxHighlighter::rehighlightBlock()`. A few-line scroll therefore formats a few new
  blocks instead of the whole visible range. Real `contentsChange` edits, theme changes,
  `highlightPass()` and clearing the viewport range invalidate the cache. The
  occurrence/overview decorations stay independent. The LSP support listens to
  `QTextDocument::contentsChange` when the document has a layout, with `contentsChanged` only as
  a layout-less fallback, so these format-only repaints do not copy and compare the whole
  document.
- JSON, YAML and SQL use the same `SuViewportHighlighter` mechanism with plugin-local fallbacks.
  `SuJsonHighlighter` is stateless: keys, strings, numbers, true/false/null and single-line
  JSONC comments; a block comment spanning lines is not carried across blocks. `SuYamlHighlighter`
  covers block-style keys, plain/quoted scalars, numbers, booleans/null, comments,
  anchors/aliases, tags and directives. It has no document-wide state pass: block scalar bodies
  are left unformatted, and their classification is an incremental forward prefix scan built
  only to the highest block queried so far, then reused across format-only repaints; only an
  actual text edit invalidates it. Flow collections are left unformatted. `SuSqlHighlighter` is
  stateless as well and leaves a block comment that spans lines to the tree-sitter engine. These
  highlighters are created while the document is still empty and their automatic
  `QSyntaxHighlighter::contentsChange` reformat is disconnected; the editor refreshes only the
  visible range on edits. That disconnect removes every document-to-highlighter connection, so
  the editor's own `contentsChange` handler also calls `invalidateViewportFormatCache()` before
  scheduling the refresh (YAML re-arms its block-scalar invalidation there as well). This avoids
  the queued full-document `rehighlight()` that `QSyntaxHighlighter` schedules when it is
  attached to a non-empty document. The invalidation signal is
  `QTextDocument::contentsChange`, not the document revision: `QSyntaxHighlighter` formatting
  itself bumps the revision, so a revision-keyed cache would be discarded after every visible
  block.
- `SuHighlighter::refreshVisibleBlocks()` skips hidden blocks and blocks already in the
  per-block formatted cache. After a large fold the visible range can span hundreds of thousands
  of block numbers with everything between hidden; the visibility check keeps each scroll to the
  visible blocks. Hidden blocks are not marked as formatted, so revealing them (even inside an
  unchanged visible block-number range) still formats them on the next refresh.
- The per-block cache keeps a line scroll limited to newly exposed blocks. `gusu_editor_open_bench
  --scroll` jumps to the end and measures 120 three-line steps and 20 page steps as GUI-thread
  CPU and wall time. In the debug build on the 14 MB C++ header, 120 line steps take 0.9-1.0 s;
  on the 11.7 MB JSON 0.33-0.36 s; and on the 45,838-line `CMakeConfigureLog.yaml` 0.73-0.76 s.
  The cost is the newly exposed blocks plus Qt's visible-line painting.
- A file that grows past the cap after opening keeps its current engine until the next open;
  the cap is checked when the session is created.
- The editor destroys the session before the document, because `QSyntaxHighlighter` emits
  `contentsChange` while detaching and the session must not see a half-destroyed document. The
  highlighter holds a `QPointer` to the session, so replacing or destroying it in either order is
  safe.

### Performance

`gusu_highlight_bench` (manual, not a ctest) builds a 131,236-byte/2,917-block C++ document
(24-statement functions, a comment on every statement line) with the plain document layout and
measures a Release build. `gusu_highlight_bench --file <path>` runs the same loops on a real
document, and the size can be chosen with `gusu_highlight_bench <KiB>`:

| Operation | Median | p95 |
|---|---|---|
| Full parse (`SuSyntaxTree::reset`) | 25.3 ms | 26.2 ms |
| Full rehighlight | 6.4 ms | 7.2 ms |
| Insert one character (highlighter only) | 20.7 ms | 22.7 ms |
| Insert one character (+ folding) | 22.1 ms | 23.3 ms |
| Folds query alone (once per rebuild, not per edit) | 6.1 ms | 6.6 ms |
| C++ source normalizer alone | 0.6 ms | 0.6 ms |

The edit loop is deliberately pessimistic: a comment on every line. The folding controller
defers its rebuild by 100 ms, so the folds query is not part of the key-press path and the edit
row with folding is within a millisecond of the highlighter-only row. The 128 KiB cap keeps the
per-edit cost around 20 ms in Release on this machine; a Debug build is roughly three
times slower.

For the huge-file path, `gusu_editor_open_bench` opens the file through the real language
editor and reports `open_ms`/`settled_ms` plus whether the syntax session is capped. On the
197,797-line Qt header the lexical viewport refresh is tens of milliseconds; the pure
`QPlainTextEdit` document construction takes about 0.7 s for that file.

With the caret at `{`, `SuTextEditorPrivate::updatePairMatch` scans up to 100k characters.
Because the viewer emits `textChanged` from `contentsChange`, format-only viewport refreshes do
not schedule that scan or occurrence updates. `gusu_editor_open_bench` reports roughly 1.7-2.2 s
for the 14 MB C++ header, 1.7-2.1 s for the 11.7 MB `compile_commands.json`, and 2.0-2.5 s for
an 11.5 MB / 500k-block YAML fixture (debug build, variable with machine load).

### Known limits

- The query is syntactic; clangd semantic tokens are out of scope.
- A pathological single tree-sitter parse is not interruptible; the 128 KiB cap keeps the
  interactive risk bounded.
- Overlapping query captures are resolved by the role priority order above; equal roles keep the
  capture applied last. There is no semantic precedence beyond that role table.
- Files above the cap use the lexical engine, so user-defined types/variables remain
  unclassified there.
- The size cap is evaluated when a document is opened, not on every subsequent edit.
- Above the cap, C/C++ and Rust (stateful lexers), JSON and SQL (stateless collectors) and YAML
  (prefix-scan block-scalar classification) have viewport-driven lexical formatting; the other
  language editors have no lexical fallback. The C++ and Rust whole-file lexer-state passes run
  synchronously on open (about 0.24 s for the 14 MB header in the debug build); the JSON, YAML
  and SQL fallbacks skip it. The shared folding fallback covers every size-capped language:
  brace/comment ranges for C/C++, JSON, SQL and Rust, indentation ranges for YAML, XML, HTML and
  the other formats.

## 6. Viewer decorations

`SuTextViewer` declares:

```cpp
struct SuTextDecoration
{
    int start { 0 };
    int length { 0 };
    QColor background;
    QColor foreground;
    SuUnderlineStyle underline { SuUnderlineStyle::None };
    QColor underlineColor;
    bool fullWidth { false };
};

virtual void setDecorations(const QString& owner, const QList<SuTextDecoration>& decorations) = 0;
virtual void clearDecorations(const QString& owner) = 0;
```

`SuPlainTextViewer` keeps a `QHash<owner, list>` and appends them after the current-line
selection in `updateExtraSelections()`. This is the only place that calls
`QPlainTextEdit::setExtraSelections()`. Find hits, diagnostics, search matches, occurrences and
pair matching use their own owner keys and cannot erase the current line or each other.

The stored ranges follow document edits: on `QTextDocument::contentsChange` the viewer shifts
`start`/`length` (and the overview mark's character position and block) before the edit's
`textChanged` repaints the selections. Without that, a decoration would keep its absolute
offset and highlight unrelated text after an insertion or deletion above it. This is also why a
search payload is not replayed on a theme change: the payload keeps the search snapshot's
line/column ranges while the live decoration has already followed the edits.

Qt reports a multi-cursor edit block (Rename, Replace All, a multi-line comment toggle) as one
coalesced `contentsChange` range covering every edit in the block, not one signal per edit. A
decoration that starts inside that range cannot be mapped from the aggregate, so the viewer
drops it when it ends inside the range or starts strictly inside it (an overview mark at a
position inside the range is dropped too) instead of collapsing it onto the range's left edge;
a decoration anchored on that left edge that extends past the range keeps covering the
surviving text. An owner republishes the exact range on its next update. This keeps a partially
mapped hit from expanding across the whole edited block.

Syntax colors do not use extra selections: they are `QTextCharFormat` ranges managed by
`QSyntaxHighlighter`.

The viewer has an optional line-number gutter. `SuTextEditor` enables it; `SuConsole`
leaves it off. The gutter is a child of the wrapped `QPlainTextEdit` with its own viewport
margin, painted from `firstVisibleBlock()`/`blockBoundingGeometry()`, and updates on block-count,
scroll and cursor changes. It is independent of the highlighter and theme API; it uses the
viewer palette for its background and number colors.

## 7. Tests

| Test | Covers |
|---|---|
| `gusu_cpp_highlighter_test` | keyword/type/function/number/string/comment/preprocessor formats, quoted and angle include paths, multi-line block comments, escaped quotes, Unicode comments and ranges, light/dark theme switching, document text/undo untouched |
| `gusu_rust_lexical_highlighter_test` | Rust keywords/types/functions/macros/fields/attributes, nested block comments, raw strings across lines, character literals versus lifetimes, viewport formatting and lexer state across offscreen blocks |
| `gusu_python_highlighter_test` | Python tree-sitter roles/refinements, triple-quoted strings across lines, f-string prefixes and the lexical fallback; folding ranges start on function/class and control-suite headers, hide only the owning suite (`try` leaves `except`/`finally` visible), fold 3+ line `#` paragraphs and standalone docstrings as comments, and do not duplicate markers on body statements |
| `gusu_rust_highlighter_test` | the curated Rust query, predicate-free value refinements, function calls inside macro token trees and indexed identifiers staying Variable |
| `gusu_yaml_highlighter_test` | block scalar bodies and nested header-looking lines stay plain, highlighting resumes after the scalar, an edit invalidates the classification, and a 60k-line list scrolled near the end stays in the linear prefix-scan budget |
| `gusu_syntax_tree_test` | language-injected construction, a null language, the UTF-8 byte cap, full parse, UTF-16/UTF-8 round trips with Chinese/emoji, incremental insertion/deletion and mapping after edits |
| `gusu_document_syntax_test` | the session is the single writer: available/capped/incomplete language, query cache shared across sessions and still valid after one session is destroyed, generation on edits and on a full replacement, teardown order |
| `gusu_tree_sitter_capture_test` | the capture vocabulary: dotted names fall back to their prefix, language overrides win, unknown captures stay Normal, and every capture in the shipped C++ query maps to a role |
| `gusu_tree_sitter_highlighter_test` | session-driven query captures, comment/preprocessor/type/function/number/string/keyword/namespace/builtin roles, theme switching, edit/undo updates, a different query driving the same engine, no document mutation |
| `gusu_cpp_outline_metadata_test` | the C++ grammar descriptor drives the Outline access/macro metadata |
| `gusu_cpp_tree_sitter_highlighter_test` | Qt/C++ normalization of GUSU_EXPORT/Q_OBJECT/QT_* namespace macros and `Q_*_EXPORT`, consistent quoted and angle include strings, forward-declared class types, Field for data members, Function for member functions, edit/undo through the normalizer, and the qstring.h `friend class ::tst_QString` / qualified-type snippet |
| `gusu_text_viewer_test` | current line plus two owner-keyed decorations compose and clear independently; line-number gutter |
| `gusu_cpp_editor_plugin_test` | the real `SuCppEditor` uses tree-sitter for a small file and the lexical fallback above the cap; line-number gutter |
| `gusu_rust_editor_plugin_test` | the real `SuRustEditor` uses tree-sitter for a small file, the lexical fallback above the cap, and applies formats while scrolling |
| `gusu_highlight_bench` (manual) | `[KiB]` or `--file <path>`: parse/rehighlight/edit latency with and without the folding consumer, the folds query alone and the C++ normalizer alone; not a ctest |

## 8. Design decisions

1. The lexical fallback remains available wherever tree-sitter is unavailable, so C/C++ and Rust
   files are always colored and the tree-sitter engine has a safe fallback at the size cap or
   after a missing grammar/query or failed parse.
2. Tree-sitter is foundational, not an interchangeable backend. The seam (`SuHighlighter`: theme
   roles plus `isAvailable()`) stays, but the engine and the CST are part of the editor
   infrastructure. Language data — grammar, queries, capture overrides, cap — belongs to the
   language plugin (`gscppeditor`), and `gusucore` links the runtime only. Replacing the engine
   is not a design goal.
3. Theme colors and role glyphs come from theme files; the highlighter consumes the resolved
   `SuEditorTheme` and does not read theme files or preferences itself.
4. Tree-sitter remains a vendored build dependency; no runtime download or node toolchain.
5. The measured 128 KiB cap: full parse ~25 ms, full rehighlight
   ~6.5 ms and one-character edits ~20 ms median (about 22 ms with folding) on the benchmark
   machine. The folds query runs off the key-press path because the folding controller defers its
   rebuild. A growing document keeps its engine until the next open. The cap is UTF-8 bytes and
   lives in `SuTreeSitterLanguage`.
6. The query is curated in the plugin's `treesitter/cpp/highlights.scm` resource rather than read
   from the vendored grammar directory at runtime; Qt resources keep deployment deterministic.
7. The tree is owned by a document-level session with a single writer, a generation counter and
   query handles, so the highlighter, the Outline metadata and folding read the same parse
   instead of starting another one. Compiled queries are shared process-wide per
   grammar/purpose/query text and live for the process lifetime. Consumers must not hold
   `TSNode` values across a `changed()` signal; they store UTF-16 offsets and the generation
   instead.
