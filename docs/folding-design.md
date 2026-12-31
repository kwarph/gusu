# Code Folding Design

Folding reads the shared document syntax session: the highlighter, the Outline metadata and the
fold controller consume the same tree.

## 1. Shape

```text
SuDocumentSyntax                     one tree per document, one writer, generation counter
  └─ SuFoldingController             the "folds" query → SuFoldRange, collapsed state, visibility
       ├─ SuTextViewer::setFoldMarkers   gutter markers and the fold column
       └─ SuTextEditor                   shortcuts, reveal, cursor safety net
```

- Folding is language data: `SuTreeSitterLanguage::queries["folds"]`. C++ ships
  [`plugins/languages/cpp/cppeditor/treesitter/cpp/folds.scm`](../plugins/languages/cpp/cppeditor/treesitter/cpp/folds.scm)
  with the plugin, next to `highlights.scm`.
- Both ends stay visible: folding hides `startBlock + 1` through `endBlock - 1` with
  `QTextBlock::setVisible(false)`, so a braced construct keeps its opening `{` line and its
  closing `}` line on screen (the reference IDE's behavior). A range with no line between the two
  ends is not foldable. `QPlainTextDocumentLayout` honours block visibility, so folding needs no
  custom layout or painting of the text.
- The controller never edits text and never touches the undo stack; folding is presentation
  state of the document, like syntax formats.

## 2. Ranges

- Every fold capture (`@fold`, `@fold_full`, `@fold_suite`, `@comment_fold`,
  `@comment_fold_full`) is one range. Captures without at least one line between the opening and
  closing lines are skipped, so a one-line `if (x) y++;`, a `//` comment or an empty `{}` body
  gets no marker.
- A language can additionally capture line comments with `@comment` and set
  `SuTreeSitterLanguage::lineCommentPrefix`. Consecutive single-line comments that start with
  that prefix are grouped into one paragraph range when there are at least **three** lines;
  blank lines and code split paragraphs. A paragraph sets `keepLastLine = false`, so folding
  keeps its first line and hides the lines after its first (unlike a braced construct, whose closing
  line stays visible), and `isComment = true`, which powers the comment-only commands. Two-line comments deliberately stay unfolded: they are common above small
  declarations and folding them adds markers without saving meaningful space. C/C++ and Rust set
  the prefix to `//`; Python sets it to `#` and captures `(comment) @comment`; a language without
  a prefix does not group line comments.
- Duplicate ranges are dropped and the list is sorted by first block (outermost end first).
  Nested ranges are independent and the gutter shows one marker per foldable first line,
  outermost. Several captures can start on the same block (a YAML sequence item and the mapping
  pair inside it); they share that marker and fold/unfold/toggle together, so expanding a line
  cannot leave a same-line range hidden behind the marker.
- `@fold` keeps both ends visible (a braced construct). `@fold_full` hides the last line too,
  for formats where the nested node has no closing line of its own: YAML captures
  `block_mapping_pair` and `block_sequence_item` with it, so the fold starts on the key/dash line
  and hides the whole nested value.
- `@fold_suite` is the third form: the captured node is a suite/body and the range starts at the
  start of its parent node (the header that owns it) while the end is the captured node's end.
  It always hides the whole suite. Python uses it because `try_statement` and `if_statement`
  include sibling clauses; anchoring at the parent while ending at the block keeps `except`,
  `finally`, `elif` and `else` visible and foldable on their own lines.
- `@comment_fold_full` is the comment-only form that also hides its last line. Python uses it for
  a standalone multiline triple-quoted string expression (a module, class or function docstring):
  the whole docstring collapses to its first line and participates in Fold All Comments. Strings
  assigned to variables or passed as arguments are not standalone children of `module`/`block`
  and are not captured.
- The C++ query lists `compound_statement`, `field_declaration_list`, `enumerator_list`,
  `namespace_definition`, `linkage_specification`, `preproc_if`/`ifdef`/`elif`/`elifdef`/`else`
  and `(comment) @comment_fold`; `(comment) @comment` marks single-line candidates for paragraph
  grouping. Capturing the body nodes instead of `function_definition`/`class_specifier` means the
  signature line stays visible, which is what folding from the opening brace wants. Rust lists
  `block`, `declaration_list`, `field_declaration_list`, `enum_variant_list`, `use_list`,
  `(block_comment) @comment_fold` and `(line_comment) @comment`.
- Python has no closing brace, so its query captures each suite with `(block) @fold_suite`; the
  controller anchors the range at the block's parent header and hides the whole block. This
  gives one marker at `def`/`class`/`if`/`elif`/`else`/`for`/`while`/`with`/`try`/`except`/
  `finally`/`case` and makes `try` hide only its own body while `except` and `finally` stay
  visible. It does not capture `block` directly (that would start at the first body line and
  duplicate the header marker) or `decorated_definition` (its first line is a decorator and
  would add a second marker above the `def`/`class` fold). It captures `(comment) @comment` for
  consecutive `#` paragraph folds, and standalone multiline strings with
  `(module (string) @comment_fold_full)` / `(block (string) @comment_fold_full)` so docstrings
  collapse like comments. Bracketed values (`list`,
  `dictionary`, `set`, `tuple`, `argument_list`, `parameters`) keep the closing bracket visible
  with `@fold`.
- Positions are UTF-16 offsets converted from tree-sitter bytes by `SuSyntaxTree`, and the block
  numbers are resolved against the document at rebuild time.

## 3. State and updates

- The controller listens to `SuDocumentSyntax::changed(generation)`, but an edit only marks the
  ranges stale: a single-shot 100 ms timer rebuilds them, coalescing a burst of keystrokes into
  one folds query. The timer is not restarted per edit, so continuous typing still refreshes the
  ranges once per interval instead of waiting for a pause. Every method that reads or changes fold
  state (`ranges()`, `markers()`, `rangeAt()`, `foldAt()`, `unfoldPosition()`, ...) flushes a
  pending rebuild first, so a fold operation always sees the current tree; only the gutter markers
  trail typing by up to the rebuild delay. Visibility is applied only when a block's state
  actually changes, so typing inside visible text does not invalidate the layout.
- Collapsed state is keyed by the range's start position, not its block number. An edit after a
  folded construct keeps it folded; an edit before it moves the start and unfolds it. That is the
  documented limit of the position key.
- `unfoldAt()` unfolds the innermost collapsed range containing a block (the keyboard command).
  `unfoldPosition()` unfolds **every** ancestor, which is what revealing a line needs: unfolding
  only the innermost range would leave the line hidden under an outer fold.

## 4. UI

- The line-number gutter grows a fold column to the right of the numbers (next to the text)
  whenever the document has markers. Each foldable
  first line gets a triangle: down when expanded, right when collapsed. A click in the fold
  column toggles it. If line numbers are turned off the fold column stays, because folding does
  not depend on them.
- `Ctrl+Shift+[` folds the range at the cursor: its own first line when the cursor is on it,
  otherwise the innermost range containing it. `Ctrl+Shift+]` unfolds the innermost collapsed
  range.
- Every collapsed fold whose first line is visible gets an inline `...` box on that line;
  clicking it unfolds that range. The box sits at the end of the first line with the trailing
  spaces removed. For a braced construct whose opening `{` ends the line it therefore sits just
  after that brace; a construct such as a shell `if ...; then` line, a comment, a namespace
  whose brace is on the next line, or a `#if` block has no trailing brace and gets the box after
  its last token. Hovering the box previews the hidden lines as an HTML
  tooltip: the source indentation is kept (tabs expanded with the viewer's tab width), long
  lines are capped at 160 characters, the preview ends at the last **hidden** line (a comment
  paragraph or YAML body does not lose its final line, while a braced construct still omits
  its visible closing line), and the number of lines follows the available height
  (about 70% of the screen, at most 760 px of content) instead of a fixed count; a trailing
  `...` marks the rest. The tooltip's `<pre>` wrapper names the editor font family and size
  (point size, or pixel size when the font has none), and each role span carries the theme
  colour plus bold and italic, so the preview matches the code style instead of the tooltip's
  default font. When the editor plugin installed
  `SuTextViewer::setFoldPreviewHighlighter()`, the hidden text is coloured by the same engine as
  the document: the tooltip is built from a slice with 20 lines of context above and below the
  hidden range (the trailing context closes a folded block comment whose `*/` line stays
  visible), the returned roles are mapped onto the trimmed/truncated preview lines and turned
  into `<span>` colours with
  `SuEditorTheme::fromPalette()`. The C/C++ editor installs `suCppHighlightSnapshot()` (the same
  engine choice as its own highlighter), so tree-sitter and the lexical fallback both work.
  The HTML is built lazily on the `QEvent::ToolTip` of the box and cached per fold until the
  text, the palette, the font or the markers change, so editing and scrolling never run the
  snapshot highlighter. Without a highlighter the tooltip stays plain text, but still uses the
  editor font from the `<pre>` wrapper.
- The cursor is never allowed to sit in a hidden block. After a fold the editor moves it to the
  first line when needed, and a cursor move from Find, Problems, the Outline, Search Results or a
  programmatic reveal unfolds the containing ranges first (`revealPosition`/`revealRange` call
  `unfoldPosition`).
- Four editor-local commands live in **Edit** and the editor context menu: **Fold All** /
  **Unfold All** (`gusu/Edit/foldAll`, `gusu/Edit/unfoldAll`) and **Fold All Comments** /
  **Unfold All Comments** (`gusu/Edit/foldComments`, `gusu/Edit/unfoldComments`). `SuWindow`
  contributes the Edit entries, the current editor supplies the handlers and enabled state, and
  the context menu shows all four after the comment toggles. The comment commands touch only
  ranges with `isComment = true`, so code folds stay as they were, and vice versa. `Ctrl+Shift+[`/
  `]` remain the cursor-relative folds. On documents above **20 000 blocks**
  (`SuFoldingController::BulkFoldBlockLimit`) the four bulk commands are disabled and the
  controller ignores them: applying visibility to a 200k/400k-line document makes
  `QTextDocument::markContentsDirty` re-lay out a huge block range (a noticeable one-time
  stall). Cursor-relative and gutter-click folds stay available. Fold state is per editor session
  and is not persisted.

## 5. Limits

- A document above the 128 KiB syntax-session cap has no tree. The fallback is chosen by the
  language's `SuTreeSitterLanguage::FoldFallback`:
  - C/C++, JSON, SQL and Rust use the brace/comment scanner (`Braces`). Matching `{`/`}`
    (and `[`/`]` for JSON and SQL) keep the closing line visible; string literals (including C++
    character literals) and comments are skipped so braces inside them do not count. Multi-line
    block comments keep their closing line, consecutive comment lines with the language's
    `lineCommentPrefix` (`//` for C/C++ and Rust, `--` for SQL) form a paragraph fold with the
    rest hidden, and C++ `#if`/`#ifdef`/`#ifndef` fold to their matching `#endif` (keeping
    `#endif` visible). Block comments and preprocessor blocks are only foldable when they span
    enough lines.
  - YAML, CMake, Meson, Make, TOML, XML, HTML, CSS and Shell use indentation ranges
    (`Indentation`, the default): a line whose following non-blank lines are more indented starts
    a fold, and the range hides the whole indented body. A line matching the language's
    `lineCommentPrefix` does not start a fold: YAML and Shell set `#`, while CMake, Meson, Make,
    TOML, XML, HTML and CSS have no prefix in their language descriptor, so comment lines can
    start approximate folds there. This is deliberately approximate and has no comment-only
    ranges, so Fold All Comments stays unavailable there.
  The tree-sitter folds query is still the precise engine whenever a tree exists. The fallback
  captures the document text once on the GUI thread and runs the scan on a worker; the revision
  check discards stale results and the markers appear when the scan finishes, so opening the file
  does not wait for the fold pass.
- A scroll or placeholder pass acts on the visible block range and marker set, not on every
  hidden block: after folding a huge top-level range the viewport can span hundreds of thousands
  of hidden blocks by block number. `updateFoldPlaceholders()` only inspects markers in that
  range, and `SuHighlighter::refreshVisibleBlocks()` skips hidden blocks, so subsequent scrolling
  does not re-highlight the entire folded document.
- Text highlighting above the cap is language-specific: C/C++, JSON, YAML and SQL have
  viewport-driven lexical fallbacks; the other language editors render plain text.
- A construct whose `{` is on its own line keeps that brace line visible and folds from the line
  after it.
- Multi-line block comments fold. Consecutive line comments fold as a paragraph at three or
  more lines; one- and two-line comments do not. The inline box of a folded comment paragraph
  sits at the end of its first line and previews the lines below.
- The inline anchor is the end of the first line, not the first `{` on it. A `{` inside a
  construct such as shell `${variable}` no longer pulls the box into the middle of the line.
- A `SuTextViewer::setFont()` switch clears the preview cache and re-places the boxes, because
  the `<pre>` wrapper and the line height both follow the font.
- The gutter markers are drawn in the existing line-number area; there is no separate folding
  gutter.
- Fold state survives edits after the fold start only; an edit before it unfolds that range.
- The folds query scans the whole tree and runs on the GUI thread. The 100 ms coalescing above
  absorbs a burst of edits and keeps it off the per-keystroke path, but each rebuild is one
  whole-tree pass on top of the highlighter's changed-range pass. A structural-change filter
  that skips the rebuild when an edit cannot change folds does not exist.
- The deferral means a fold's markers and visible ranges can lag a fast edit by up to 100 ms; any
  fold command or state read flushes synchronously, so this is a display delay only.

## 6. Tests

| Test | Covers |
|---|---|
| `gusu_folding_test` | the curated `folds.scm` ranges for a function and a nested `if`, fold/unfold visibility with both brace lines kept, innermost `rangeAt`, nested reveal unfolding every ancestor, collapsed state across an edit after the start, fold all/unfold all, a language without the folds query, the deferred rebuild (an edit schedules it, a read flushes it, the timer runs it after a pause), a gutter click and the inline `...` box reaching `foldMarkerClicked`, plus the hover preview on the box; the inline box on a collapsed block comment (anchored at the end of its first line, previewing and clicking), on a namespace (anchored after its opening brace, previewing the body) and on a shell condition with `${...}` (anchored after `then`, not after the expansion's brace); a size-capped session's brace/comment fallback (function/if ranges keep closing braces, line-comment and block-comment folds, `#if`/`#endif`) |
| `gusu_text_viewer_test` | the inline box with an injected preview highlighter: HTML tooltip on the tooltip event, source indentation kept (tabs expanded), role colours, bold role weight and the viewer font family in the `<pre>` style, a height-based line budget instead of a fixed 12, the highlighter runs only on hover, the cache is reused and invalidated by an edit or a font switch, a fold that hides its last line previews that line, and a viewport refresh skips hidden blocks |
| `gusu_cpp_editor_plugin_test` | the real `gscppeditor` plugin opens a small C++ file, reports an available folding controller, folds the class body and restores it, and its fold tooltip is syntax-coloured; the large size-capped file reports the brace folding fallback |

## 7. Files

| File | Role |
|---|---|
| `core/editor/SuFoldingController.h/.cpp` | fold ranges, collapsed state, block visibility |
| `core/editor/SuTextViewer.h` | `setFoldMarkers()` + `foldMarkerClicked()` seam, `setFoldPreviewHighlighter()` |
| `plugins/languages/cpp/cppeditor/SuCppSnapshotHighlighter.h/.cpp` | `suCppHighlightSnapshot()`: the editor's engine on a text snapshot, shared by the fold preview and the diff provider |
| `core/editor/SuPlainTextViewer.cpp` | fold column painting/hit testing, the inline `...` widget, the gutter tint |
| `core/editor/SuTextEditor.cpp` | controller ownership, shortcuts, reveal and cursor unfolding |
| `plugins/languages/cpp/cppeditor/treesitter/cpp/folds.scm` | the C/C++ fold query |
| `plugins/languages/cpp/cppeditor/SuCppTreeSitter.cpp` | registers the `"folds"` query |
