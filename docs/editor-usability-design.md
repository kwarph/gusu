# gusu Editor Usability Design

Audience: gusu core and plugin developers.

Related documents: `docs/editor-design.md` (editor seams), `docs/editor-problems-design.md`
(diagnostic presentation), `docs/outline-design.md` (Outline behavior),
`docs/search-design.md` (Find in Files), `docs/vim-mode-design.md` (Vim mode), and `AGENTS.md`
(current tree).

## 1. Goal

The editor is sufficient for daily C/C++ work inside gusu. This document covers the in-editor
find/replace and the editing operations used while typing, navigation aids, LSP rename, format
and code actions, editor settings, the context menu, and occurrences.

## 2. In-editor find and replace

`SuTextEditor` owns one `SuFindBar` above its viewer and one `SuFindController`. The controller
is shared with `SuConsole`; it stays UI-independent and keeps the match list.

| Shortcut | Action |
|---|---|
| Ctrl+F | Show the find strip and seed it from the selection. |
| Ctrl+H | Show the find strip with the replace row. |
| F3 / Shift+F3 | Next / previous match. |
| Enter / Shift+Enter (in either field) | Next / previous match. |
| Escape | Close the strip and return focus to the viewer. |

Matching is literal by default; the Regex option treats the pattern as a single-line
`QRegularExpression`. Match-case and whole-word apply in both modes. An invalid pattern reports
`Invalid regular expression` and matches nothing. Replace Current replaces the selected match
and advances; Replace All replaces from the end of the list in one `QTextEdit` edit block, so
one undo restores every replacement. With Regex on, a replacement expands `$0`/`$1`/`${n}`/`\1`
like Find in Files. Preserve Case adapts the replacement to the matched text: all-upper becomes
upper, all-lower becomes lower, and a capitalized match capitalizes the replacement's first
letter. A read-only viewer falls back to find mode and never shows the replace row.

The strip is hidden by default and does not take layout space while hidden. It is owned by the
editor and destroyed before the viewer.

### Occurrences

When the caret is on an identifier, or a single identifier is selected, the editor paints its
occurrences with the `Occurrence` semantic color at alpha 110. Moving the caret out of a word,
or selecting anything that is not an identifier, clears the ranges.

The source of the ranges depends on the editor:

- **Semantic** (`SuOccurrenceMode::Semantic`): a C++ or Rust editor whose document is
  synchronized with a language service asks for `textDocument/documentHighlight` after a
  150 ms debounce and draws exactly the returned file-local ranges. The language server may
  distinguish Text/Read/Write; write occurrences use a stronger alpha (170). Comments, strings
  and same-named symbols in other scopes are therefore not highlighted. The request carries
  the identifier start; a selection uses its start. A stale token, path or text generation is
  ignored, and an edit, a new symbol or leaving the word clears the old ranges. The answer is
  asynchronous; the editor does not fall back to a text scan when a semantic answer is empty.
- **Lexical** (`SuOccurrenceMode::Lexical`): generic editors, and C++ or Rust documents
  without a synchronized language service (read-only or over the 2 MiB synchronization cap),
  scan the document for whole-word, case-sensitive matches. This path is capped at 1,000
  ranges and runs after the current cursor/selection/edit event, so a double click and the
  edit that follows it cost one pass. Above 512 KiB of document text the scan is skipped:
  walking every block on each caret move is too expensive, and semantic occurrences still work
  where the language service provides them. It is language-agnostic; comments and strings are
  included and keywords are not filtered.

In both modes the ranges use the viewer's `"occurrences"` decoration owner, so find hits,
diagnostics and the current-line highlight stay independent, and they publish marks to the
overview ruler.

Search matches are the other kind of find decoration: **Find References / Search matches** are
published by the Search Results panel through the `win/gusu/search/matches` window topic (path
plus one-based ranges). The editor paints them under its own `"search/results"` owner with the
configured Search Match color at alpha 70, capped at 2,000 ranges, and also publishes overview
marks. The editor selects only the navigated match. The two colors are deliberately different.
See [`search-design.md`](search-design.md) for the panel and session behavior.

## 3. Editing operations

Input handling lives in `SuTextEditor::eventFilter()` on the viewer's input widget. It only
intercepts the editor's shortcuts; all other keys go to the QPlainTextEdit.

| Shortcut | Action |
|---|---|
| Ctrl+D | Delete the current line (or the selected lines). |
| Ctrl+Shift+D | Duplicate the current line (or the selected lines). |
| Alt+Up / Alt+Down | Move the current line up/down. |
| Ctrl+/ | Toggle the line comment on the selected/current lines. The token is the editor's: `//` by default, `#` in the CMake, Meson, Make, TOML, YAML and Shell editors, and `--` in the SQL editor (`SuTextEditor::toggleLineComment()` is virtual and each language overrides it, reusing `toggleSelectedLines()`). JSON and Markdown have no line-comment action. |
| Ctrl+Shift+/ | Add Block Comment: wrap the selected text, or the current line's content, in `/* ... */`. One undo step; an already block-commented range is left alone. |
| Ctrl+Shift+\ | Remove Block Comment: remove the `/*` and `*/` delimiters of the block comment containing the selection or caret. One undo step; outside a block comment it is a no-op. |
| Ctrl++ / Ctrl+= | Zoom In by 10% (range 50-300%). The status-bar percentage follows the zoom; clicking it resets to 100%. |
| Ctrl+- | Zoom Out by 10%. |
| Ctrl+0 | Reset the editor zoom to 100%. |
| Ctrl+wheel | Zoom In/Out from the text area, one step per wheel event. |
| Tab / Shift+Tab | Indent/outdent selected lines by one indentation unit; with no selection, insert/remove indentation at the cursor. |
| Right-click | The text surface's standard context menu uses codicon icons (undo/redo, cut/copy/paste, delete, select all) and adds the editor's own entries: **Toggle Comment**, **Toggle End-of-Line Comment**, **Add Block Comment** and **Remove Block Comment** (plus the find/problem commands). The block entries are omitted when `supportsBlockComments()` is false: the `#`-comment editors (CMake, Meson, Make, TOML, YAML, Shell) and the JSON and Markdown editors. XML and HTML use `<!-- -->`; CSS uses `/* */`. Editors add their own entries through `SuTextEditor::populateContextMenu()`; plain viewers announce theirs through `SuTextViewer::contextMenuAboutToShow()`. |
| (automatic) | The bracket or quote at/just before the caret and its partner are highlighted through the viewer's owner-keyed `pairMatch` decoration; an unmatched symbol is tinted with the shared error color. The matched fill keeps the theme's selection hue but pulls it away from the editor background (darker in the light theme, lighter in the dark theme) and uses a high alpha, so a two-character marker is visible in both themes instead of disappearing into the selection wash. Strings and character literals match within their line, and a selection clears the highlight. |
| Home | Go to the line's first non-whitespace character; a second press goes to column 0. Shift+Home, Ctrl+Home and Home with a selection keep the standard behavior. |
| Enter | Insert a newline preserving indentation; add one level after `{` or a label `:` (`public:`, `case ...:`); between an auto-paired `{` and `}` split into three lines with the brace on its own line, and keep the brace's indentation on repeated Enters; reduce one level when text precedes the caret and the next text starts with `}`. Inside a block comment, insert a line whose `*` aligns with the `*` of the previous line, and move an auto-inserted closing `*/` to its own aligned line. Inside a double-quoted string literal, split into two adjacent literals aligned with the opening quote in C/C++, or insert a backslash-newline continuation in Rust. Python splits single/double-quoted (including prefixed) literals into two adjacent literals with a backslash line continuation, but leaves triple-quoted strings, f-string interpolations and `#` comments alone. C++ raw strings and `#`-comment editors keep the normal newline behavior. |
| `(`, `[`, `{`, `"`, `'` | Insert the matching pair with the cursor inside, or wrap the selection. Typing the closing character over an existing auto-inserted one moves past it. |
| `/*` | Complete the block comment to `/**/` with the caret between the delimiters; subsequent Enters continue the `*` alignment. |

The zoom shortcuts and Ctrl+wheel act on the source editor by default. The Markdown and HTML
previews have an independent zoom: when the preview has focus, the same gestures and the
preview's context-menu Zoom actions change only the preview. The status-bar percentage always
describes the source editor's zoom.

The comment toggle has two forms behind the same seam. `toggleLineComment()` (Ctrl+/) puts the
token at the first non-blank column of every selected line; `toggleEndOfLineComment()` (context
menu) appends it after the line's code, skipping blank lines and lines that are already whole
comments, and removes it again when the code ends with the token, so both forms are reversible. Neither
form rewrites the rest of the line. A language overrides the operation itself: the base uses
`//`, the `#`-comment editors use `#`, and SQL uses `--`, all reusing the shared
`toggleSelectedLines()` / `toggleSelectedLineEnds()` helpers.

Block comments use separate explicit actions instead of a toggle: `addBlockComment()`
(Ctrl+Shift+/) wraps the exact selection, or the current line's non-whitespace content when
there is no selection, with `/*` and `*/`; `removeBlockComment()` (Ctrl+Shift+\) removes the
delimiters of the comment enclosing the selection/caret, or the exact pair when the selection
already starts and ends with them. Both are one undo group and leave the commented content
selected. Languages whose comment syntax has no block form override
`supportsBlockComments()` to false.

Typing `*` right after `/` (outside an existing block comment and outside a `//` comment)
completes the pair to `/**/` and leaves the caret inside. Pressing Enter inside a block comment
adds a newline indented to the previous line's first `*` (from `/*` on the opening line or the
leading `*` on a continuation line) and appends `* `; when the rest of the caret line is just
the auto-inserted `*/`, that delimiter moves to its own line aligned with the same star column.
The lexical block-comment probe ignores strings and `//` comments outside the block comment, so
the input helpers also work in the generic editor and on files whose syntax session is
unavailable.

Enter inside a normal double-quoted string literal uses `stringLineBreakMode()`: the C/C++
default closes the first literal, starts the second on the next line at the opening quote's
column, and therefore keeps the concatenated value unchanged; Rust uses a backslash-newline
continuation because adjacent string literals are not concatenated there. Python overrides
`stringLineBreakInsertion()` with a tree-aware check (and a lexical fallback above the syntax
cap): single/double quotes are split with their quote and prefix preserved and a backslash line
continuation, while triple-quoted strings, f-string interpolation expressions and `#` comments
use the normal indentation path.
Raw C++ string literals (the quote preceded by `r`/`R`/`#`) and the `#`-comment editors use the
normal indentation path.

All multi-line operations use one edit block opened at the caret, so one undo restores the
whole operation and returns the caret to the edited line instead of the start of the file. The
line operations are plain-text edits and do not depend on the C++ highlighter or language
service.

Known defaults: four spaces per indentation unit; comments use the token of the current
language, with `//` and C-style `/* ... */` as the base. Indentation width and spaces-versus-tabs
are workspace-level `gusu/editor/*` settings; Makefile recipes always use a real tab. Comment
tokens remain properties of each editor and have no per-project override.

### Structural selection

`Shift+Alt+Right` expands the selection to the next tree-sitter node and `Shift+Alt+Left` undoes
one step. With no selection the first step selects the word (or the line when the caret is on
whitespace); the next steps use `ts_node_named_descendant_for_byte_range()` and walk parents, so
the ladder is word -> expression -> argument list -> statement -> block -> function. The current
selection stack is per editor and is cleared by any manual selection, edit or document change, so
Shrink never jumps back to a chain the user abandoned. Files without a syntax session (over the
128 KiB cap, or a missing grammar) use word -> line -> block -> document instead.

Double-clicking a `{`, `[`, `(` or a matching `"`/`'`/backtick selects the content between the
pair, including a closing delimiter. The lookup uses the delimiter's tree-sitter parent and its
direct children, so brackets inside comments/strings are ignored; Rust lifetimes and C++ digit
separators such as `1'000` are not treated as character literals. When no non-empty pair is
found, the normal Qt word selection applies. A double-click is a new selection chain, so a
following `Shift+Alt+Right` expands from the pair content.

There is no multi-cursor editing; this selection work is deliberately single-cursor.

### Automatic code completion

Completion is served by the language service and shown by the language-neutral
`SuCompletionPopup` (labels and details only). `SuLspEditorSupport` owns both the automatic
and the manual path:

- **Member/scope access**: typing `.`, `->` or `::` requests completion immediately, at the
  cursor after the operator. A `.` that belongs to a number (`1.`, `1.5.`) or `...` does not
  trigger, and a lone `-`/`:` does not trigger before its partner character arrives.
- **Word prefix**: after `completionMinChars` identifier characters (default 3) the support
  waits 150 ms for typing to pause, then requests completion. Only identifier prefixes that
  start with a letter or `_` qualify, so numbers and partial literals do not pop the list.
  The delay lets several keystrokes share one request instead of one request per character.
- **Typing only**: a printable `KeyPress` marks the next text change as typed. Pasting,
  undo/redo, programmatic edits, external reloads and the editor's own auto-pair insertion
  do not start an automatic request.
- **One request per prefix**: while a request is in flight or its popup is visible for the
  same prefix, further typing filters locally. A new operator (for example typing `->` after
  a word completion) starts a new request. Escape and any non-identifier character cancel a
  pending request as well as hiding the popup.
- **Manually on demand**: the Completion command (Ctrl+Shift+Space by default) requests
  completion at the cursor regardless of the automatic switch. A manual popup behaves exactly
  like an automatic one.
- **Fresh text**: the language service flushes its debounced `didChange` before the completion
  request, so the automatic popup never answers for the text before the last keystroke. The
  request is scheduled from the text-edit path after the document's edit generation advances,
  not from the viewer's earlier `textChanged` signal. The guard is that edit generation rather
  than `QTextDocument::revision()`: a syntax-highlighter repaint bumps the revision while the
  text is unchanged, and an earlier version discarded the pending request on that bump.
- **Popup keys and lifetime**: Up/Down and PageUp/PageDown move, Enter/Tab accept, Escape
  hides, a click accepts a row. Accepting replaces the prefix in one undo step. The popup
  hides on a selection, an edit that leaves the prefix, focus out, wheel/leave, path change,
  service detach and document close.

## 4. Navigation

| Shortcut | Action |
|---|---|
| Ctrl+L | Ask for a 1-based line number and reveal it. |
| Alt+Left / Alt+Right | Back/Forward through the window's navigation locations, across editors. |
| Ctrl+Alt+Left / Ctrl+Alt+Right | Previous/Next Edit Location in the window's edit history. |
| Ctrl+Tab | Open the C++ header/source counterpart of the current file. |

`revealPosition()`/`revealRange()`/`goToLine()` publish the takeoff and arrival locations as
window topics. `SuWindow` keeps one **position-based** history per window: up to 50 locations,
a file may appear several times, a new navigation drops the forward entries, and Back/Forward
restore the exact line/column (even in an editor that is still open). Previous/Next Edit Location
use a separate **append-only** edit history: 15 locations, nearby edits merged within 30
characters, and a new edit resets the anchor to the newest location. See
[`navigation-design.md`](navigation-design.md).

`SuCppFilePair` looks for the counterpart by extension in the current directory and in
`include/`/`src/` directories up to two levels above it. `.h/.hh/.hpp/.hxx` map to
`.cpp/.cc/.cxx/.c`; source suffixes map back to headers. The first existing candidate wins; no
file is created. `SuCppEditor` opens it through `SuEditorService::openFile()`, so the normal tab
deduplication applies and the switch stays within the current window. `SuEditorService` then
calls the editor's `focusEditor()` hook, and `SuTextEditor` focuses the viewer's input widget, so
the first keystroke after Ctrl+Tab goes into the counterpart text instead of the tab widget.

## 5. Rename and formatting

The C++ and Rust editors expose these rewrite commands through the existing command registry:

| Command | Shortcut | Handler |
|---|---|---|
| Rename Symbol | F2 | `SuCppEditor`/`SuRustEditor` -> `SuLspEditorSupport::renameSymbol()` |
| Format | Ctrl+Shift+I | `SuLspEditorSupport::formatSelection()` when text is selected, otherwise `SuLspEditorSupport::formatDocument()` |

Rename is Find References plus an explicit rewrite, not a separate `textDocument/rename`
request. F2 asks the language service for the references at the cursor; the panel shows the
exact locations with a **Rename to:** field pre-filled with the current symbol (the producer
also supplies the language's identifier pattern). The user reviews the list, types the new name
and presses Enter/Apply. The panel emits the value; `SuSearchResultApplier` validates every
file and every occurrence first and only then applies the edits — a stale occurrence (the file
changed after the search), an unreadable file or a read-only file aborts the whole rename with
nothing written. Open buffers are edited as one undo step and stay unsaved; closed files go
through `SuDocument` and keep their BOM/newline convention. Because the result list is the
edit set, the operation is WYSIWYG and cannot silently rename half of a header/source pair.

For C/C++, the reference request opens the header/source companion for the duration of the
query when it is not already open, and waits for its parse before asking, so a rename in a
header includes the source even when clangd's background index has not reached it yet. The
companion is closed afterwards; a file opened in an editor is never replaced by the disk copy.

`textDocument/rename` remains part of `SuLanguageService` (and is exercised by the real-clangd
integration test), but the editor's rename command is reference-based: references are the
operation's basis. Known limit: constructor/destructor names and override chains are not
rewritten specially by a reference-based rename, and `prepareRename` is not used.

Formatting sends `textDocument/formatting` or `textDocument/rangeFormatting` with the current
editor tab width and insert-spaces setting as its options and applies the returned `TextEdit[]`
through the same expected-text path. Zero-length
insertion edits are supported by `SuDocument::applyTextEdits()`. Formatting flushes the debounced
`didChange` before sending the request; otherwise the server would answer against the previous
text and the expected-text check would reject a valid answer. The support also records the text
generation at request time: if it is unchanged when the answer arrives, a formatting
answer whose expected-text mapping still fails is applied by range (`applyTextEdits(edits,
false)`) instead of being rejected. A real text change is reported separately.

Quick fixes/code actions are covered in §8; Find in Files Replace uses the same
`SuSearchResultApplier` from the results panel (see `docs/search-design.md`).

## 6. Editor settings

Workspace-level editor settings live under `gusu/editor/*`:

| Key | Default | Effect |
|---|---|---|
| `font` | empty (system fixed font) | Serialized `QFont` (`QFont::toString()`) chosen with **Select Font...**; empty uses the platform's fixed-pitch font. The line edit shows the family and point size, and **System Default** clears the custom choice. |
| `onlyMonospacedFonts` | true | The Select Font dialog lists fixed-pitch families only (it uses `QFontDialog::MonospacedFonts`, which needs the non-native dialog). |
| `tabWidth` | 4 | Tab stop and indentation-unit width. |
| `insertSpaces` | true | Tab/indent inserts spaces instead of `\t`. |
| `vim` | false | Modal Vim editing: the editor starts in NORMAL, `Esc` returns from INSERT, and the status bar shows the mode. Also toggled by the checkable Edit > Vim Mode action and its main-tool-bar button. Off by default. See [`vim-mode-design.md`](vim-mode-design.md). |
| `wordWrap` | false | Viewer wraps long lines at the viewport width; continuation rows show the `word-wrap` glyph in the line-number gutter. Also toggled by Edit > Word Wrap, the main-tool-bar button, and each `SuTextViewer` view's top-right Word Wrap button; followed by consoles and the unified diff pane (side-by-side diff stays unwrapped for row alignment). |
| `showWhitespace` | false | Paint spaces and tabs as visible glyphs in the editor viewer. The glyphs use the theme's faded Comment colour, so they stay quieter than normal text. Also toggled by Edit > Show Whitespace and the main-tool-bar button. |
| `lineNumbers` | true | Line-number gutter. |
| `overviewRuler` | true | Right-side overview rail with Problems, search-match and occurrence marks. |
| `completion/auto` | true | Show completion automatically on member access and after the word threshold. Manual Completion always works. |
| `completion/minChars` | 3 | Identifier characters before the automatic word completion request (1-10). Member/scope operators fire immediately. |
| `problems/inline` | true | Inline diagnostic underlines and line tints (Problems projection). |
| `problems/gutter` | true | Severity column and marks in the gutter. |
| `problems/errorLine` | false | Full-line background on every error line, even when the range is precise. |
| `problems/information` | false | Wave underlines for information/note diagnostics (gutter/tooltip-only by default). |
| `encoding/default` | UTF-8 | Workspace default text encoding for files without a project override. The editor detects a BOM first; a matching project path rule or the project encoding overrides this value for plain ASCII/empty files and as the non-UTF-8 fallback. |
| `encoding/newFileBom` | false | Write a BOM when creating a new UTF-8 file. UTF-16 and UTF-32 new files always get a BOM. |
| `encoding/newFileLineEnding` | LF | Newline convention for new files: `LF` or `CRLF`. |
| `encoding/rules` | empty | Project INI only: JSON array of ordered path rules (`pattern`, `encoding`), relative to the project root. The first match wins; BOM detection and an explicit Reopen with Encoding still take precedence. Edited on the project File Encodings page. |
| `cpp/formatOnSave` | false | C/C++ editor: after a successful save, ask the language server for formatting and save again when edits were applied. Edited on the C/C++ page. |

`SuEditorPreferencesPage` (contributed by `gseditorservice` under **Editor**) edits the keys
above except `cpp/formatOnSave`, which the C/C++ page edits, and the project encoding override
and path rules, which the project **File Encodings** page edits. That page keeps the project
encoding combo and adds an ordered **Path encoding overrides** table with Add/Remove/Move Up/
Move Down; the first matching glob wins. The page groups the controls as
Font / Insertion / Completion / Vim / Display / File encodings; the font row is a read-only
summary plus Select Font... / System Default, so the editor font is one workspace-level choice
applied to every editor kind. An invalid or empty stored font falls back to the system fixed
font instead of failing to load. The editor context menu's **Encoding** submenu reopens, saves
or converts the current document with another encoding; the status bar shows the active
encoding and newline. Rule changes apply when a document is opened or reloaded, not to
already-open documents.
Every `SuTextEditor` loads the values and subscribes to
`app/gusu/editor/settingsChanged`, so open editors update immediately. The font and tab width
also reach the other code surfaces: `SuConsole` (Build/Run/Debugger consoles) and both
`SuDiffView` panes call `SuEditorSettings::applyTo()` and subscribe to the same topic, while
the editor-only switches (whitespace, line numbers, ruler, Problems display) stay with the
editors; word wrap also reaches consoles and the visible pane of a unified diff, while
side-by-side diff keeps it off for alignment. Zoom is per editor and not persisted: it starts
at 100%, is clamped to 50-300%, and
only the editor's own status widget shows the percentage (a console or diff pane, which
contributes no status widget, has no zoom label and keeps the normal font).
Formatting style remains the project's `.clang-format`; these settings do not override
clang-format. When clang-format finds no `.clang-format`, clangd uses the fallback preset
selected on the clangd language-service page (`LLVM` by default).

**Format on save** lives in `SuCppEditor` and is controlled by the C/C++ page's
`gusu/editor/cpp/formatOnSave` switch. A normal save writes the buffer, then asks the language
service for formatting; `formattingFinished(applied, changed)` drives a second save only when
edits were applied. The guard flags prevent the second save from starting another format
request. Errors and cancellation leave the first save in place. This is a post-save handshake:
the file ends formatted, but a close-triggered save does not wait for it.

## 7. Context menu

Right-clicking the text area opens a menu built by `SuTextEditor::populateContextMenu()`:

- Save, Save As...
- Undo, Redo
- Cut, Copy, Paste, Delete
- Select All
- Find..., Replace..., Find Next, Find Previous

Language editors append their own actions; the C++ and Rust editors add Go to Definition,
Complete Symbol, Find References, Rename Symbol..., Code Actions..., Open Type Hierarchy and
Format where their language support provides them. Format uses the current selection when there
is one and the whole document otherwise. The menu uses the same enabled state as the command
handlers; editing, rename and formatting are disabled for read-only documents. The shortcut
shown beside each language action is read from the owning window's command action
(`QcwWindow::commandAction()`), so a Keys page override such as rebinding Format appears here
too; a standalone editor without a window falls back to the command's declared default.
Right-clicking outside the current selection moves the cursor to the clicked position first, so
the language actions apply to the symbol under the pointer.

## 8. Code actions

`Ctrl+.` (or **Code Actions...** in the editor context menu) requests
`textDocument/codeAction` for the cursor/selection. The language session sends the diagnostics
it last published for the document as the request context, so the server can offer the matching
quick fix. `SuLspEditorSupport` shows the actions in a popup menu; the server's preferred action
is bold. Choosing an action applies its workspace edit through the same current/open/closed-file
path as rename. clangd's command-form actions (`clangd.applyFix`, `clangd.applyTweak`) are
unfolded into their workspace edit before the menu is built; arbitrary command-only actions are
not shown.

clangd only offers a fix when its diagnostic carries a suggestion. Once the header resolves, a
typo such as `MyClas` produces `unknown_typename_suggest` and an action titled
`Apply fix: change 'MyClas' to 'MyClass'`. Missing semicolons and unknown-type suggestions are
covered by the real-clangd test.

If the caret does not overlap any published diagnostic (for example after clicking a Problems
row), the request sends the document's diagnostics as context instead of returning an empty
menu. The empty-menu notification reports how many actions the server returned and how many
carried edits. The request is cancelled by an edit, close or path change, like the other
language requests. The C++ and Rust editors contribute a **Code Actions...** command
(`gusu/Edit/codeActions`, Ctrl+.) and the context-menu entry.

## 9. Shortcut summary

```
Ctrl+F / Ctrl+H        find / replace
F3 / Shift+F3          next / previous match
Ctrl+D                 delete line
Ctrl+Shift+D           duplicate line
Alt+Up / Alt+Down      move line
Shift+Alt+Right        expand selection to the next syntax node
Shift+Alt+Left         shrink selection one step
Ctrl+/                 toggle comment
Tab / Shift+Tab        indent / outdent
Ctrl+L                 go to line
Alt+Left / Alt+Right   Back / Forward (window navigation history)
Ctrl+Alt+Left/Right    Previous / Next Edit Location
Ctrl+Tab               header/source counterpart
F2                     rename symbol
Ctrl+Shift+I           format selection, or the whole document without one
Ctrl+Shift+Space       completion (also opens on . -> :: and after 3 identifier characters)
Ctrl+.                 code actions
F8 / Shift+F8          next / previous problem
```

## 10. Tests

- `gusu_editor_test`: the find bar is installed and hidden, match counts, Replace All and its
  single undo step, literal/regex switching, invalid patterns, capture replacement, zero-length
  regex matches, Preserve Case, and the toolbar buttons' focus policy.
- `gusu_completion_test`: manual trigger, local filtering, Enter with one undo, Escape; the
  word threshold and its debounce, `.`/`->`/`::` member triggers, suppression of numeric
  dots, no popup for programmatic edits, the `completion/auto` switch, and the automatic path
  with a syntax highlighter whose repaint bumps `QTextDocument::revision()` without editing
  the text.
- `gusu_editor_editing_test`: Ctrl+D, Ctrl+Shift+D, comment toggle, line move, Tab/Shift+Tab,
  Enter auto-indent, pair insertion/wrapping, Alt+Left/Right history, and the base context menu.
- `gusu_cpp_file_pair_test`: same-directory and `include/`/`src/` counterpart lookup.
- `gusu_cpp_editor_plugin_test`: Ctrl+Tab opens the counterpart tab in the same window, the C++
  editor exposes the rename/format command handlers, the C/C++ context menu contains its
  language actions, the support plugin registers the editor preferences page, and the
  syntax-selection checks cover the word/expression/argument/call ladder, Shrink, the pair
  helper for braces and strings, comments/strings/digit separators, and double-clicking a brace.
- `gusu_lsp_editor_support_test`: F2 asks for references and shows the panel a Rename intent
  with the current symbol and the identifier pattern; no rename request is sent; formatting
  applies a zero-length insertion; a higher-priority tooltip handler suppresses the hover
  request; and the code-action popup applies the selected workspace edit.
- `gusu_search_result_applier_test`: the shared validate-then-apply applier (atomic abort, stale skip,
  closed-file BOM/CRLF, captures, deletion).
- `gusu_window_new_menu_test`: rename/format command metadata and shortcuts.
- `gusu_vim_test`: the Vim setting (default off), Normal/Insert transitions, insert entry,
  basic motions and counts, Normal-mode key swallowing, read-only snapshots and the live switch.
- `gusu_editor_settings_test`: settings save/restore, font/tab/wrap/line-number application, Tab
  behavior, C/C++ page load/edit/restore defaults, and the clangd formatting-fallback selector.
- `gusu_format_on_save_test`: a C++ editor saves, receives a formatting answer from a fake
  language service and writes the formatted buffer to disk.
- `gusu_occurrences_test`: lexical caret/selection occurrences, word boundaries (`mDocument`
  vs `mDocumentation`), case sensitivity, clearing outside a word, partial selections and an
  edit that adds an occurrence; semantic mode applies language-service ranges, distinguishes
  read/write strength and does not add a lexical pass.
- `gusu_lsp_conversions_test`: code-action conversion keeps only actions with edits, and
  clangd command actions convert into their workspace edits.
- `gusu_clangd_integration_test`: real clangd answers code-action, rename and formatting
  requests; formatting follows the fallback preset and a project `.clang-format` and survives a
  settings restart; its `clangd.applyFix` command becomes an applicable edit for a missing
  semicolon and for an unknown-type spelling suggestion.
- `gusu_rust_editor_plugin_test`: the Rust editor covers the field/initializer/struct ladder,
  the struct-body and format-string pairs, and a Rust lifetime apostrophe.

## 11. Non-goals and known limits

- Regex matching is single-line; multi-line regex is not supported in the in-editor strip (Find
  in Files has the project-wide regex option). Regex evaluation runs synchronously on the GUI
  thread; the match list is capped at 20,000, but a pathological pattern can still be slow.
- No multi-cursor or column selection; Extend Selection and double-click pair selection are
  deliberately single-cursor. Code folding is a separate structural feature
  ([`folding-design.md`](folding-design.md)).
- Semantic occurrences depend on a language service that supports
  `textDocument/documentHighlight` and on a synchronized document; otherwise the lexical
  fallback applies. Occurrences are file-local, not project-wide; the search-match decoration
  from Search Results is a separate kind.
- Navigation history is per window; a definition that opens another editor does not add an
  entry to the previous editor's history, and the histories are not persisted across sessions.
- Auto-close is shallow: it does not parse strings/comments to decide whether a pair is safe.
- Completion is server-filtered by prefix only; local filtering is case-insensitive prefix
  matching, capped at 200 rows. There is no fuzzy matching, snippet expansion, signature help or
  include-path completion beyond what the language server returns. Callable items insert
  `name()` with the caret inside the parentheses rather than a server snippet. Automatic
  completion fires only for typed text, so deleting back into a word or moving the caret does not
  reopen the popup.
- Header/source lookup uses filename conventions only (CMake source groups, generated headers and
  files outside the searched directories are not followed).
- Format-on-save is post-save (the unformatted save is followed by a formatted save); a save
  triggered by closing may finish before the formatting answer arrives. Settings are
  workspace-level, not per project.
- Code actions are edit-only after known clangd commands are unfolded; arbitrary command-only
  actions are not offered, and there is no persistent lightbulb indicator.
- Rename/format have no preview or diff step; open-buffer edits are undoable, but a rename that
  also writes closed headers is a disk write. There is no conflict detection beyond the expected
  text check.
- Semantic tokens are not produced, and rename does not use `prepareRename`. Formatting uses
  the editor's configured tab width and insert-spaces setting.
