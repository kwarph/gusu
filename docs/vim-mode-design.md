# gusu Vim Mode

Audience: gusu editor core developers.

Related documents: [`editor-design.md`](editor-design.md) (editor layers), [`editor-usability-design.md`](editor-usability-design.md)
(shortcuts/settings), [`folding-design.md`](folding-design.md), [`search-design.md`](search-design.md),
[`services-design.md`](services-design.md), and `AGENTS.md`.

## 1. Scope

gusu has a **Vim-like modal editing layer**, not an embedded Vim:

- **Default off.** `gusu/editor/vim` is false by default. Turning it on enables the modal layer;
  turning it off restores the ordinary editor behavior.
- **One implementation in `core/editor`**, shared by `SuTextEditor` and `SuCppEditor`. It is not a
  plugin: the editor's key handling is core, and per-editor mode state must live with the editor.
- **Curated subset.** gusu implements a daily-use subset: motions, operators, text objects, visual
  modes, literal `/` and `?` search, `:` commands, repeat, macros, registers and folds. It is not a
  complete Vim reimplementation; unsupported Vim features are listed in §7.
- **No embedded editor `--embed`/RPC.** The editing model stays inside `SuDocument`/`SuTextEditor`, so LSP,
  selection topics, folding, Problems and VCS decorations keep working through their existing seams.
- **Reuse editor primitives.** Commands call `SuTextEditor`/`SuTextViewer`/`SuFoldingController`/
  `SuFindController` and `QTextCursor`; the Vim layer only adds mode state, registers, counts,
  ranges and command parsing.

## 2. Layering and key dispatch

```text
SuTextEditor::eventFilter(inputWidget)         existing editor key handling, completion, context menu
  ├─ SuLspEditorSupport eventFilter           completion popup (runs first)
  └─ SuVimMode::handleKey(QKeyEvent*)         only when gusu/editor/vim is on
       ├─ SuVimModePrivate                     Normal/Insert/Replace/Visual/Block/OperatorPending/CommandLine
       ├─ motions, operators, ranges, counts, registers, macros, ex commands
       └─ editor primitives                    QTextCursor, applyTextEdits(), findController(),
                                               foldingController(), saveDocument(), reloadDocument()
```

- `SuVimMode` is owned by `SuTextEditorPrivate`, one instance per editor, created when the setting
  is on and destroyed with the editor.
- Hook point: at the beginning of `SuTextEditorPrivate::handleEditorKeyPress()` (the completion
  filter already runs before it). Normal, Replace, Visual, VisualBlock and OperatorPending consume
  their keys; Insert is handled by the editor, except that `Esc`/`Ctrl+[` leave it.
- Global shortcuts are not intercepted: `Ctrl+S`, `Ctrl+H`, `Ctrl+Shift+…`, `Alt+…` and window
  commands still reach their QAction. Vim's `Ctrl` bindings (`Ctrl+D/U/F/B/E/Y`, `Ctrl+R`,
  `Ctrl+V` block visual, `Ctrl+O/I`) are handled per mode as documented in §4.
- Completion popup first: while it is visible, Enter/Tab/Up/Down/Esc belong to the popup. `Esc`
  closes the popup; a second `Esc` leaves Insert. Normal-mode keys never open the completion popup.
- Per-editor state: switching tabs/windows does not share mode, register or pending state.
  `openPath()` resets to Normal and clears pending commands; registers, marks and the last change
  are in-memory session state, not persisted.

## 3. State model

| State | Entered by | Leaves to | Notes |
|---|---|---|---|
| Normal | start, `Esc`, command completion | Insert/Replace/Visual/OperatorPending/CommandLine | cursor is "on" a character |
| Insert | `i a I A o O`, `c C s S` | Normal on `Esc`/`Ctrl+[` | normal typing, auto-pair, auto-indent and completion |
| Replace | `R` | Normal on `Esc`/`Ctrl+[` | overwrite mode; the caret moves right after each typed character |
| Visual (char) | `v` | Normal/OperatorPending | charwise range, `o` swaps ends |
| Visual line | `V` | Normal/OperatorPending | linewise range |
| Visual block | `Ctrl+V` | Normal/OperatorPending | rectangular range painted by the host |
| Operator pending | `d c y` | Normal | waits for a motion or text object; a count applies to the operator |
| Command line | `:`, `/`, `?` | Normal | one-line prompt, history, `Esc` cancels |

- **Cursor semantics.** Qt cursors sit between characters; Vim normal mode sits on a character.
  `SuVimModePrivate` keeps a desired column (`wantedColumn`); `h/l` clamp to the line's content,
  `$` goes to the last character (not the newline), `j/k` preserve the column across shorter
  lines, and `gg`/`G`/`$` keep it. Normal, Visual, VisualLine, VisualBlock and OperatorPending
  paint an **inverted block** over the character under the caret; Insert, Replace and CommandLine
  keep the native thin caret. `SuTextEditor` maps the mode to `SuTextViewer::SuCursorStyle`;
  `SuPlainTextViewer` hides the native caret and paints the cell with
  `CompositionMode_Difference`, so the glyph and its syntax colour invert without copying the
  colour. The cell width comes from the next character's caret (tabs and wide CJK glyphs included);
  at the end of a line it falls back to one space. The block is only painted while the editor has
  focus.
- **Counts.** A numeric prefix is collected in Normal/Visual/OperatorPending; it multiplies the
  following motion or operator. `0` is a motion unless a count has already started. Counts are
  bounded at 100 000.
- **Ranges.** Motions produce a cursor plus a motion kind (`char`, `line`, `block`); operators
  consume the range and perform one `beginEditBlock()` so a delete/change/yank is one undo step.
  `yy/dd/cc` are linewise; `cw` follows Vim's special case (change the word, not the trailing
  space).
- **Insert-session undo.** `beginInsertUndoSession()` records `QTextDocument::availableUndoSteps()`
  and a text snapshot; the matching end records the step count and ending text. On `u`, if no later
  edit changed the undo depth, the editor calls undo repeatedly until the text snapshot is restored;
  `Ctrl+R` redoes until the ending text is back. Change operators start the session before
  deleting, so `cw`/`s`/`C` delete+insert undo together; `o/O` start before opening the line, and
  visual-block `I/A/c` include the block edit and the replicated text. This deliberately does not
  keep a `QTextCursor` edit block open across events (Qt's paint/layout path is not safe with a
  long-lived open block). A later edit increases the undo depth, so `u` falls back to the normal
  single undo. `u` also restores the caret to the start of the change.
- **Registers.** The unnamed register mirrors the system clipboard. `"a`-`"z` are named, `"A`-`"Z`
  append (linewise appends join with a newline), `"0` is the last yank, `"1`-`"9` are the delete
  ring (newest first), `"_` is the black hole and `"+`/`"*` read or write the system clipboard. A
  register prefix applies to the next yank/delete/put and is then cleared. Macro registers
  (`q{a-z}`) are separate from text registers.
- **Repeat `.`.** The last change is recorded as a list of key strokes (the initiating operator/edit
  key, its motion or text object, and, for changes that enter INSERT or REPLACE, the typed keys
  until `Esc`). `.` replays those events through the normal editor path, with a count, so
  auto-pair/auto-indent behave like the original. Visual-mode changes are not recorded.
- **Macros.** `q{a-z}` starts recording, `q` in Normal stops it, `@{a-z}` replays it, `@@` repeats
  the last macro and a count before `@` repeats the macro. The recorder keeps key events in memory
  (per editor, not persisted) and replays them through the normal editor path, so nested `@` and
  mode changes work. Command-line input (`:`/`/`/`?`) is not recorded. The status label shows
  `REC @a` while recording.
- **Marks/jumps.** `m{a-z}` sets a per-editor mark, `'{a-z}` jumps linewise, `` `{a-z} `` jumps to
  the exact position, `''`/``` `` ``` go to the previous jump, and `Ctrl+O`/`Ctrl+I` walk the jump
  list. Marks are in-memory integer offsets (they do not follow edits) and are not persisted. The
  jump list records mark/search/`goToLine` jumps; plain motions do not add entries.

## 4. Key map and conflicts

### 4.1 Normal, Visual and operator-pending keys

| Area | Keys | Mapping in gusu |
|---|---|---|
| Insert entry | `i a I A o O` | place caret / insert line; `o/O` inherit auto-indent |
| Basic motion | `h j k l space 0 ^ $ w b e gg G` | logical lines; `j/k` skip folded (hidden) blocks |
| Char search | `f t F T ; ,` | line-scoped; `;`/`,` repeat/flip the last search; operator-pending `df,`/`dt,` |
| Counts | `3j`, `2dd`, `3w` | numeric prefix |
| Delete/change | `x s dd cc yy D C S Y X` | one undo step; `r` replaces, `R` overwrites |
| Paste | `p P` | selected or unnamed register, char/linewise, system clipboard |
| Operators + motions | `d c y` + any motion | charwise/linewise; `dw/de/d$/d0/dj/dk/dgg/dG` |
| Text objects | `iw aw i( a( i[ a[ i{ a{ i" a" i' a'` | word runs and balanced brackets/quotes; no string/comment-awareness |
| Visual | `v V`, `o`, motions/text objects, `d c y x`, `gv` | char/line; `gv` reselects the last visual area |
| Visual block | `Ctrl+V`, motions, `o`, `d c y x`, `I A`, `> <` | rectangular selection painted by the host; short lines are clipped |
| Undo/redo | `u`, `Ctrl+R` | `viewer->undo()/redo()`; sessions are grouped as described in §3 |
| Search | `/ ? n N * # g* g#` | literal search through `SuFindController`; `*`/`#` whole words, `g*`/`g#` partial words |
| Folds | `za zR zM` | `SuFoldingController` toggle/foldAll/unfoldAll |
| Bracket/indent | `% >> << J` | `()`/`[]`/`{}` scan; linewise indent; `J` joins with one space |
| Scroll/cursor | `Ctrl+D/U/F/B/E/Y`, `zz/zt/zb`, `H/M/L` | half/page/line scroll and cursor placement; `H/M/L` use visible top/middle/bottom |
| Repeat | `.` | records the last change as key strokes and replays them through the editor |
| Replace | `r`, `R` | `r` replaces the character(s); `R` overwrites until `Esc` |
| Macros | `q{a-z}`, `@{a-z}`, `@@`, counts | record key events (not text) in memory; see §3 |
| Registers | `"a`-`"z`, `"A`-`"Z`, `"0`, `"1`-`"9`, `"_`, `"+`/`"*` | named/append, yank/delete numbering, black hole, clipboard, macro registers |
| Marks/jumps | `m{a-z}`, `'{a-z}`, `` `{a-z} ``, `''`, `Ctrl+O/I` | per-editor marks, in-memory offsets; jump list records mark/search/line jumps |

`Ctrl+F` is also gusu's Find shortcut, so the window action may win in Normal mode. `Ctrl+Shift+D`
is gusu's duplicate-line command and is not a Vim binding.

### 4.2 Conflict rules

| Existing binding | Existing behavior | Vim behavior | Decision |
|---|---|---|---|
| `Ctrl+D` | delete current line | half-page down (normal) / indent left (insert) | normal: Vim motion; insert: keep existing |
| `Ctrl+U` | none | half-page up | Vim in normal |
| `Ctrl+/` | toggle line comment | none | keep gusu; Vim comment via `gcc` is not supported |
| `Home`/`End` | first non-space / line end | `0`/`$` are explicit | keep existing in insert mode; normal mode uses Vim keys |
| `Tab`/`Shift+Tab` | indent | `>>`/`<<` are explicit | keep existing in insert mode |
| `Ctrl+S/F/H/P` | save/find/replace/print | not Vim | `Ctrl+S` and `Ctrl+H` remain global; `Ctrl+F`/`Ctrl+P` follow the global binding when it reaches the window |
| `Ctrl+[` | none | Esc | map to Esc (but `Ctrl+Shift+[` still folds) |
| `Ctrl+V` | paste | visual block | Vim in normal/visual; insert keeps paste |

## 5. `:` command scope

The command line is a horizontal separator plus a single `QLineEdit` at the bottom of the editor,
the same pattern `SuTreeView` uses for its filter bar. `Esc` or focus leaving the field cancels;
Enter submits. Up/Down walk separate ex and search histories; both are persisted in QSettings
(`gusu/vim/exHistory`, `gusu/vim/searchHistory`). Tab completes the path argument of
`:e`/`:edit`/`:saveas`/`:sav`/`:w` against the current file's directory (common prefix, trailing
slash for directories, `~/` kept). Commands run against the current editor; errors are reported in
the same line (Vim `E`-style), not a modal dialog.

| Command | Vim semantics | gusu mapping | Notes |
|---|---|---|---|
| `:{n}`, `:$`, `:{n},{m}` | jump | `revealPosition` on line n | used by `:s/:d/:t/:m` |
| `:w` | write current file | `SuEditor::saveDocument()` | no dialog; read-only/snapshot shows an error line |
| `:w {file}` / `:saveas` | write as | resolve the path like `:e`, then `SuDocument::saveAs` and the editor's path-change hooks | no dialog, overwrites silently; path completion |
| `:q` | quit | emit the owning tab folder's `tabCloseRequested(index)` | gusu's `canClose` prompt (save/discard/cancel) replaces Vim's refusal |
| `:q!` | quit and discard | the same close prompt as `:q` | the close protocol stays intact; there is no programmatic force-close seam |
| `:wq` / `:x` | write then quit | save, then close | stop if save fails |
| `:e`, `:e!` | reload | `reloadDocument()`; dirty buffer is refused unless `!` is given | save/reload goes through the editor |
| `:e {file}` / `:edit` | edit file | resolve against the current file's directory, refuse a dirty buffer unless `!`, then `openPath` | path completion; `:e! {file}` and `:edit! {file}` force |
| `:s/{pat}/{rep}/[gi]` | substitute | `QRegularExpression` line scan, one document edit block | Qt regex (not Vim magic); `&`, `\1`-`\9`, `\n`, `i`/`g` flags |
| `:%s/...` | whole file | same, range 1..lineCount | one undo step; trailing newline preserved |
| `:{range}s/...` | range | `.`/`$`/`%`/numbers/relative offsets/`'<,'>` | named marks and `/pat/` addresses are not supported |
| `:noh`/`:nohlsearch` | clear search highlight | close find bar / collapse selection | |
| `:d` / `:{range}d` | delete lines | linewise delete into the unnamed register | |
| `:t` / `:copy` | copy lines | insert the line range after the target | target `{n}`, `0`, `.`, `$`, relative |
| `:m` / `:move` | move lines | remove then insert at target | destination inside the range is rejected |
| `:g/{pat}/{cmd}` / `:v/{pat}/{cmd}` | global command | run `d`/`delete` or `s` on matching lines | regex pattern; default range is the whole file; `d`/`s` only |
| `:normal[!] {keys}` | run Normal commands line-wise | `A`, `I`, `dd`, `x`, `>>`, `<<` on each range line | a fixed subset, not arbitrary keystrokes |
| `:set` | options | not supported | settings live on the Editor page |
| `:help`, `:terminal`, `:!` | — | not supported | no shell/terminal in the editor |
| `:normal` replay beyond the subset, Vimscript | — | not supported | |

Ranges: `%`, `.`, `$`, `{n}`, `{n},{m}`, `{n}` with `+N`/`-N` offsets, and `'<,'>` for the last
visual area. Named marks and `/pat/` addresses are not supported. For `:s`, matches are computed
with `QRegularExpression` over the target lines; replacements support `&`, `\1`-`\9`, `\n` and
`\\`. Flags are `i` and `g`. The editor's find bar keeps its own literal/regex semantics; `:` uses
the Vim-flavored subset documented here so the two do not silently diverge.

## 6. Integration points

- **Completion**: insert mode only; the popup filter keeps priority. `Esc` closes the popup, the
  next `Esc` leaves Insert. Normal mode never triggers auto-completion; `Ctrl+Shift+Space` stays manual.
- **Auto-pair/auto-indent**: insert mode keeps the editor's behavior. Normal-mode keys are consumed
  before those paths, so `d`/`i` never insert text.
- **IME**: insert mode is unchanged. Normal/visual modes ignore `QInputMethodEvent` composition and
  do not intercept the candidate window.
- **Folding**: `j/k`, `gg/G`, `Ctrl+D/U` move over visible blocks; `za/zR/zM` call the folding
  controller. A fold command does not leave the caret in a hidden block (the editor unfolds on
  cursor moves).
- **Find/search**: `/` and `?` drive `SuFindBar`/`SuFindController` (`setFindText`, `updateMatches`,
  `findNext/findPrevious`) so match highlighting, `n/N` and the find bar share one system.
- **Problems/occurrences/current line/pair match**: normal-mode cursor moves keep the existing
  occurrence update path.
- **Read-only/snapshots**: motions and visual selection are allowed; edit commands show an error
  line and never mutate; `:w` fails cleanly. `:q` uses the normal close flow.
- **Status bar**: a mode label (`NORMAL`, `INSERT`, `VISUAL`, `V-LINE`, `V-BLOCK`, `REPLACE`,
  `OPERATOR`, `COMMAND`) lives in `SuTextEditor`'s status widget; a pending command is shown as
  `2d…`. The `:`/`/` line is a one-row editor overlay.
- **Settings**: `gusu/editor/vim` (bool, default false) in `SuEditorSettings`; an Editor page
  checkbox "Enable Vim mode", plus a checkable Edit > Vim Mode action and the same action button in
  the main tool bar. All three write the one setting and publish `settingsChanged`, so open editors
  switch immediately; the action listens to the topic and stays in sync with the Preferences page.
- **Saving/closing**: `:w`/`:q`/`:e` go through `SuEditor` methods and the window's tab-close flow,
  not a separate file I/O path.

## 7. Not supported

- Vimscript, arbitrary `:normal` replay, `:terminal`, `:!` shell commands and the plugin ecosystem;
- `:set` and option emulation (`ignorecase`, `smartcase`, `expandtab`, …); the editor settings page
  remains authoritative;
- complete Vim regex/magic levels; `:` uses the documented subset;
- multi-cursor, block-wise paste/insert, `g` commands beyond `gg`/`g*`/`g#`/`gv`, text-object
  extensions (function/class/tag), surround and Vim omnifunc;
- embedded editor RPC, Vim's undo tree, persistent registers/marks and per-editor configuration overrides;
- a configurable keymap UI; the Vim defaults are fixed;
- recording of visual-mode changes for `.` and of command-line input in macros.

## 8. Tests

`gusu_vim_test` (offscreen, no services) covers the setting, mode labels, insert entries, motions,
counts, operators, text objects, registers, search, the command line, visual char/line/block,
read-only documents and the live switch. It uses a key-sequence helper and checks:

- setting off: ordinary typing behavior;
- Normal/Insert/Visual transitions, `Esc`, `Ctrl+[`, counts and pending display; block cursor in
  Normal/Visual/OperatorPending, native caret in Insert/Replace, and ASCII/wide/tab/line-end cell
  geometry;
- motions incl. `w/b/e`, `0/^/$`, `gg/G`, `j/k` across short lines and folded blocks;
- `x/dd/cc/yy/p/P`, operators + motions, text objects, visual char/line, undo/redo grouping;
- `:` commands, ranges, errors and history; `:w`, `:q`, `:e`, `:s`, `:t/:m/:d`;
- `/`/`n/N` with the find controller, `:noh`, `*`/`#`/`g*`/`g#`;
- macros, `.`, `R`, marks and jumps;
- completion popup interaction and read-only edits.

The rest of the editor test suite continues to run unchanged while Vim mode is off.
