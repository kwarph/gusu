# gusu Diff Design

This document is the design contract for the generic diff capability, its view and its seams.
Audience: gusu core, app and plugin developers.

Related documents: [`editor-design.md`](editor-design.md) (document/viewer/editor layers),
[`ide-feature-isolation.md`](ide-feature-isolation.md) (plugin ownership) and `AGENTS.md` (current
tree).

## 1. Scope and ownership

The diff text view is **editor infrastructure**, not a VCS feature. VCS is its first consumer,
not its home:

- comparing two arbitrary files (`File > Compare Files...`);
- comparing an editor buffer with its file on disk or with another buffer;
- VCS working tree / index / commit views (the VCS module supplies the two texts);

The following stay outside this design:

- merge editing, conflict resolution policy and merge-base selection (VCS);
- blame/annotate and rename detection (VCS);
- image/binary diff rendering (a binary side is not compared);
- patch generation/application;
- editing either side: every diff pane is read-only.

Rule: `core/editor` contains the engine, the model and the view; no git/mercurial/SVN type or
command appears there. A VCS plugin may subclass the view to add scenario actions, but the
rendering and alignment never move into the VCS module.

## 2. Why this belongs to the editor

The existing layering is:

```text
SuDocument (text/file semantics, owns QTextDocument)
  -> SuTextViewer / SuPlainTextViewer (presentation, borrows a QTextDocument)
    -> SuEditor / SuTextEditor (composition, QcwView, tabs, dirty state)
```

A diff is a different composition of the same presentation layer: two read-only text surfaces
aligned row by row, plus diff semantics (hunk navigation, added/removed decoration). It has no
file lifecycle, no dirty state, no save and no language service. Putting it in `core/editor`
lets both the generic Compare command and the VCS module share it without either depending on
the other; putting it in a VCS plugin would force a second, divergent implementation.

## 3. Layers and classes

| Layer | Class | Location | Responsibility |
|---|---|---|---|
| Algorithm | `SuDiffEngine` | `core/editor` | Pure, synchronous line diff: two texts + options -> aligned rows, hunks and statistics. No Qt widgets, no files, no VCS. |
| Model | `SuDiffModel` | `core/editor` | Holds text snapshots, labels and options; runs the engine synchronously; exposes rows/hunks/stats, `isTooLarge()`, `isCoarse()` and `changed()`. |
| View | `SuDiffView` | `core/editor` | Generic `QcwView`: owns the two panes/header/toolbar/status, side-by-side and unified layouts, hunk navigation, read-only and copy. Virtual hooks for scenario actions. |
| Contract | `SuDiffService` / `SuDiffSide` | `core/contracts` | Host-facing entry point for “show a diff” (the generic Compare command). Provided by a provider plugin. |
| Provider | `gsdiffview` | `plugins/diffview` | Registers `SuDiffService` and the `SuDiffView` creator; loads plain files, detects binary/oversized inputs and opens the view. |
| VCS consumer | `SuVcsDiffView : SuDiffView` | `core/vcs` (`plugins/vcs/diffview` creator) | Supplies blob/worktree texts asynchronously and adds stage/unstage (file and hunk), conflict and open-file actions. No rendering code. |

The view is deliberately a `QcwView` so it can live in a tab like an editor or console. The two
text surfaces inside it are still `SuPlainTextViewer` instances; no new editor/document class is
introduced for diff.

## 4. Data model and engine

### 4.1 Inputs

```cpp
struct SuDiffOptions
{
    int contextLines { 3 };          // hunk grouping; the view may show all rows
    bool ignoreWhitespace { false }; // collapse runs of spaces/tabs when comparing
    bool ignoreCase { false };
};

struct SuDiffSide
{
    QString label; // "HEAD", "working tree", "a.cpp", "left", ...
    QString path;  // optional; display/navigation only
    QString text;  // snapshot; an explicit text wins over path
    bool binary { false };
};
```

`SuDiffModel` takes **text snapshots**, not `SuDocument*`. This keeps the engine independent of
files and lets the caller diff a modified editor buffer, a git blob or a file on disk with the
same API. Labels are display-only. The model compares the snapshots as given; the generic file
reader (`readSuDiffFile`) normalizes CRLF to `\n` before setting the model's texts. A `\r` at the
end of a line is otherwise part of the line and counts as a difference.

### 4.2 Rows and hunks

```cpp
enum class SuDiffRowKind
{
    Context,
    Added,    // left pane empty, right pane has the line
    Removed,  // left pane has the line, right pane empty
    Changed   // both sides have a line; shown as one replaced line
};

struct SuDiffRow
{
    SuDiffRowKind kind { SuDiffRowKind::Context };
    int leftLine { -1 };   // 0-based source line, -1 when the pane is empty
    int rightLine { -1 };
    QString leftText;
    QString rightText;
};

struct SuDiffHunk
{
    int firstRow { 0 };
    int rowCount { 0 };
    int leftLine { -1 };
    int rightLine { -1 };
};

struct SuDiffStats
{
    int added { 0 };
    int removed { 0 };
    int changed { 0 };
};

struct SuDiffResult
{
    QList<SuDiffRow> rows;
    QList<SuDiffHunk> hunks;
    SuDiffStats stats;
    bool coarse { false };
    bool tooLarge { false };
    QString error;
};
```

Coordinates are 0-based like every other gusu text coordinate (`SuTextPosition`); the view
displays 1-based numbers. Added/removed lines count toward the side that owns the text; `changed`
is a pairing of one removed and one added line and is reported separately in the statistics.

### 4.3 Algorithm

- Line-based diff using Myers with a common prefix/suffix trim. Equal lines produce
  `Context`; a contiguous replacement produces `Changed` pairs first, then `Added`/`Removed`
  rows for leftovers; a pure insertion/deletion produces `Added`/`Removed`.
- Deterministic tie-breaking: equal inputs always produce identical rows; the choice of which
  side a replacement is anchored to is documented and tested.
- Hunk grouping: each changed run plus `contextLines` unchanged rows on both sides. Hunk row
  ranges are contiguous and non-overlapping.
- The engine is pure and thread-safe: it takes copies/views of the input strings and returns a
  value. No Qt signals, no document access.
- The engine falls back to a coarse pairing when the edit distance exceeds 2 000 or the work
  budget exceeds 20 000 000 steps; the model exposes `isCoarse()` and the view marks the status
  `(approximate)`.
- The model calls the engine synchronously in `setTexts()`/`setOptions()` and emits `changed()`
  when the rows are ready.
- Caps are enforced by the model before calling the engine: at most **8 MiB per side** and
  **200 000 lines**. Above the cap `tooLarge` is set, the rows are empty, the view shows a
  readable message instead of the panes, and the engine is not called. Caps are constants in the
  model (there is no preference page).
- Binary inputs are marked by the caller (`SuDiffSide::binary`); binary content is never passed
  to the engine. The generic Compare service refuses a binary side with a warning and does not
  open the view; the VCS consumer shows “Binary files cannot be compared as text.” instead of
  the panes.

## 5. Presentation

### 5.1 Side-by-side

- Two `SuPlainTextViewer` panes in a horizontal splitter, both read-only, both using the editor
  font and tab width from `SuEditorSettings`, word wrap **off** (alignment requires one display
  row per source row).
- The view builds **display texts with padding**: for every `SuDiffRow`, the left pane gets
  `leftText` (or an empty line for `Added`) and the right pane gets `rightText` (or an empty line
  for `Removed`). Both panes therefore have exactly `rows.size()` blocks and their line heights
  match.
- Vertical scrolling is synchronized from one pane to the other by scrollbar pixel value; with
  equal block counts and no wrapping the two scroll ranges match. The sync is guarded against
  feedback loops.
- The gutter must show **original** source line numbers, not the padded display line numbers:
  `SuTextViewer` provides a small generic seam, `setLineNumberLabelProvider(std::function<QString(int block)>)`
  (empty string draws no number). The diff view supplies the `leftLine`/`rightLine` + 1 for real
  rows and an empty label for padding. A custom two-lane renderer would have to reimplement
  selection/copy/find, so the padded-pane approach is used.
- Row decoration uses the existing owner-keyed `SuTextDecoration` with `fullWidth`:
  added background on the right pane, removed background on the left, changed background on
  both. A `Changed` row also carries word-level emphasis over the differing middle of its two
  lines (the shared prefix and suffix stay unhighlighted), drawn with the same decoration seam.
- Each pane gets the standard text context menu (`createContextMenu()`), so Copy/Select All work
  on the visible side. Diff-specific actions come from the view (§6).
- The panes carry the side labels (`HEAD`, `working tree`, ...) in a thin header above them.

### 5.2 Unified

The unified layout uses one read-only viewer (the right pane is hidden) whose display text
carries the prefix marker (` `, `+`, `-`); a `Changed` row is expanded into a removed and an
added display row. Its gutter shows two line-number columns (old/new) in the same line-number
label. Word-level emphasis and collapsed unchanged runs work here too. Because only one pane is
visible, unified follows the Word Wrap setting; side-by-side keeps wrapping off so its rows stay
aligned.

### 5.3 Large files

Above the caps the model reports `tooLarge`, the view shows a centered message instead of the
panes and no partial diff is attempted. Below the caps the full file is shown; `Collapse
Unchanged` hides long unchanged runs behind `... N unchanged lines ...` markers, and clicking a
marker expands that run. The generic Compare service reports an unreadable or binary file side
as a warning and does not open a view; an oversized side that reaches the model shows the
too-large message. The VCS consumer shows its own scenario message for those states.

## 6. View behavior and commands

`SuDiffView` (base) provides:

| Behavior | Detail |
|---|---|
| Header | Two side labels and optional scenario text; updated by `setSideLabels()` / subclass hooks. |
| Toolbar | Previous hunk, next hunk, refresh (emits `refreshRequested()`), Unified Diff, Collapse Unchanged and Word Wrap toggles. Word Wrap is enabled in unified layout and disabled in side-by-side; it mirrors `gusu/editor/wordWrap`. Built with a plain `QToolBar`; no dependency on `core/views`. |
| Shortcuts | `F7` next hunk, `Shift+F7` previous hunk, scoped to the view (`WidgetWithChildrenShortcut`); they do not collide with Problems (F8). |
| Status | `statusBarWidget()` shows `Hunk n/m · +A -R ~C`, with `(approximate)` for a coarse comparison and a click/F7 hint when no hunk is selected. |
| Navigation | `nextHunk()` / `previousHunk()` wrap around; the target row is centered and selected in the visible pane(s) without taking focus from the window. |
| Read-only | Both panes are read-only; no editing commands, no dirty tab, no close prompt. |
| Refresh | The base only emits `refreshRequested()`; the creator or VCS subclass decides what to reload and calls `model->setTexts()` again. |

Virtual hooks:

```cpp
class SuDiffView : public QcwView
{
public:
    explicit SuDiffView(QWidget* parent = nullptr);

    void setModel(SuDiffModel* model);      // borrowed; the caller keeps ownership
    SuDiffModel* model() const;
    void setSideLabels(const QString& left, const QString& right);
    void setLayout(Layout layout);          // persists the app-wide choice
    void setCompactMode(bool compact);      // persists the app-wide choice
    void setPresentation(Layout layout, bool compact); // view-local, does not persist
    void setScenarioMessage(const QString& message);   // replaces the panes with a message
    void setSourceHighlights(const SuTextHighlightSpans& left,
                             const SuTextHighlightSpans& right);
    void nextHunk();
    void previousHunk();
    int currentHunk() const;
    void refresh();

signals:
    void refreshRequested();

protected:
    /// Appended after the base actions; a VCS subclass adds stage/unstage/open-file here.
    virtual void populateToolBar(QToolBar* toolbar);
    /// Appended after Copy/Select All; scenario actions go here.
    virtual void extendContextMenu(QMenu* menu);
    /// Called after a new model result is installed; update banners/labels here.
    virtual void updateScenarioState();
};
```

The VCS subclass adds its scenario actions and labels through those hooks. It never
re-implements alignment, scrolling or decoration.

## 7. Hosting, commands and lifecycle

- The view type `gusu.SuDiffView` is declared in `plugins/contracts/SuDiffViewTypes.h` (header-
  only, like the other view type constants); the command id `gusu/File/compareWith` is declared
  in `core/contracts/SuWindowActionIds.h`.
- `SuDiffViewCreator` (provider `gsdiffview`) creates `gusu.SuDiffView`, **not** a per-window
  singleton, so several comparisons can be open. Its creation arguments are the two paths and
  labels; session restore saves those arguments and the creator re-reads both files from disk.
  Snapshot text is not persisted, so a missing side restores empty rather than stale.
- `SuDiffService` is the host-facing entry point. It takes the same `SuDiffSide` snapshots as
  the model (§4.1): when `text` is empty the provider reads `path`; an explicit `text` wins over
  the path. A minimal contract:

```cpp
class SuDiffService
{
public:
    virtual ~SuDiffService() = default;
    /// Shows a diff for two snapshots/files in the window that owns @p origin.
    /// Returns false when no window can be resolved, a side cannot be read, or the view cannot
    /// be created.
    virtual bool showDiff(QWidget* origin, const SuDiffSide& left, const SuDiffSide& right,
                          const QString& title = {}) = 0;
};
```

- The provider plugin reads missing sides from disk (binary/size checks), builds the model, asks
  the view creator for a view and puts it in the window's shared folder. Diagnose failures with
  the existing notification mechanism.
- `SuWindow` registers `gusu/File/compareWith` (no default shortcut, generic command id in
  `core/contracts`). The handler:
  1. uses the two selected Project files when exactly two are selected;
  2. otherwise opens file dialogs for the two paths (initial directory from `lastOpenDirectory`);
  3. prefers the open editor buffer for a path over the disk text, like Find in Files does;
  4. calls `SuDiffService::showDiff()`.
- VCS does not use `SuDiffService`; it builds its own model and its `SuVcsDiffView`, from the
  texts it already has. This keeps VCS authentication/revision logic out of the generic service.
- Diff views are read-only and close without confirmation. There is no “save” and no session
  state beyond the creation arguments used to restore the two paths.

## 8. VCS consumption

- `SuVcsDiffView` (`core/vcs`, created by `gsvcsdiffview`) is the only VCS-aware class: it labels
  the sides (`HEAD`, `Index`, `Working Tree`, `Base`, `Ours`, `Theirs`, `Commit` and revision
  ids), owns its model, reads the two snapshots asynchronously through `SuVcsService`, and adds
  Stage/Unstage File, Stage/Unstage Hunk, Open File and the conflict actions (Accept Ours, Accept
  Theirs, Mark Resolved).
- VCS decides which two texts to compare (working tree vs index, index vs HEAD, commit vs
  parent, two commits, blame revision vs working tree). It reads blobs, marks binary sides and
  passes snapshots; it never asks `core/editor` to run a git command.
- Hunk-level staging is part of the view: after F7/Shift+F7 selects a hunk, Stage Hunk and
  Unstage Hunk turn the model rows of that hunk into a one-hunk unified diff and apply it through
  `SuVcsService`. Whole-file staging and hunk staging follow the same status snapshot.
- The generic Compare command and VCS diff share the same rendering, decoration and navigation
  code; only the scenario actions and labels differ.

## 9. Limits and performance

- Caps: 8 MiB and 200 000 lines per side (model constants). Above the caps: placeholder, no
  engine call.
- The engine comparison is synchronous on the calling thread; there is no worker thread.
- Side-by-side builds synthetic padded texts, which roughly doubles text memory while a diff tab
  is open; the cap bounds it. The padding is not persisted and is released with the view.
- Refresh recomputes the whole diff; there is no incremental update.
- Painting is proportional to visible rows; no full-document decoration list is built for
  unchanged rows beyond the colored runs the view actually needs.

## 10. Theme and accessibility

- Added, removed, changed and word-changed row backgrounds are fixed RGBA colors. The view does
  not derive them from the `QPalette` or a separate diff theme page. Syntax colors come from the
  editor theme resolved with `SuEditorTheme::fromPalette(pane palette())`. Font/tab width come
  from `SuEditorSettings`.
- Added/removed/changed are not color-only: an added or removed row has an empty line number on
  the opposite side in side-by-side, the unified layout carries `+`/`-` prefixes, and status text
  uses `+A -R ~C`.
- Both panes apply the editor settings font and tab width through
  `SuEditorSettings::applyTo()` and follow `app/gusu/editor/settingsChanged`, so a live font
  change reaches an open diff. Word wrap stays off in side-by-side; the unified layout follows
  the setting in its visible pane.
- Hunk actions have text, tooltips and status tips even when the toolbar shows icons only.

## 11. Tests

- `gusu_diff_engine_test`: equal files; pure insert/delete; replacements (`Changed` pairing);
  multiple hunks with context; empty sides; no trailing newline; CRLF input; Unicode and
  non-ASCII; `ignoreWhitespace`/`ignoreCase`; deterministic output on repeated runs; hunk
  grouping at the boundaries; the coarse fallback.
- `gusu_diff_view_test`: side-by-side block counts match; padding rows have empty line-number
  labels; original numbers on real rows; scroll sync (both panes end at the same row); added/
  removed/changed full-width decorations per row; hunk navigation wraps and centers; read-only
  (typing does nothing); Copy still works; model replacement and empty/too-large placeholders;
  labels/status; `refreshRequested` on the action; the Word Wrap toolbar action is enabled in
  unified layout and disabled in side-by-side.
- `gusu_diffview_plugin_test`: the service starts, opens snapshot and real-file comparisons,
  normalizes CRLF, creates multi-instance views in the shared folder, re-reads file sides on
  Refresh, refuses a missing file, colours a `.cpp` comparison through the editor provider, and
  the Compare command is registered; no network and no VCS.
- VCS diff tests cover only the subclass actions, scenario messages and text selection; they
  reuse the engine/view fixtures rather than re-testing rendering.

## 12. Implementation map

| Component | Files |
|---|---|
| Engine and model | `core/editor/SuDiffEngine.h/.cpp`, `core/editor/SuDiffModel.h/.cpp` |
| View | `core/editor/SuDiffView.h/.cpp` |
| Contracts | `core/contracts/SuDiffService.h`, `core/contracts/SuWindowActionIds.h`, `plugins/contracts/SuDiffViewTypes.h`, `plugins/contracts/SuSyntaxHighlightProvider.h`, `core/editor/SuTextHighlight.h` |
| Generic provider | `plugins/diffview` (`gsdiffview`): `SuDiffServiceImpl`, `SuDiffViewCreator`, `SuDiffFiles.h` |
| VCS consumer | `core/vcs/SuVcsDiffView.h/.cpp`, creator `plugins/vcs/diffview`, History inline diff in `plugins/vcs/historyview` |
| Tests | `gusu_diff_engine_test`, `gusu_diff_view_test`, `gusu_diffview_plugin_test`, `gusu_vcs_diff_view_test` |

## 13. Design decisions

1. **Padded panes vs a custom two-lane renderer.** The view uses padded `SuPlainTextViewer`
   panes because selection, copy and find come from the existing widgets. A custom two-lane
   renderer would have to reimplement those; the engine/model contract stays line rows and hunks
   either way.
2. **Line-number provider seam.** `setLineNumberLabelProvider(std::function<QString(int)>)`
   keeps the gutter generic: the diff view supplies original source numbers and an empty label
   for padding rows without a diff-specific viewer subclass.
3. **Restoring Compare tabs.** Compare tabs store the two paths and labels; restoring re-reads
   them from disk and never restores snapshot text. VCS diff tabs restore their target arguments
   and ask the service for current content.
4. **Layout default.** Side-by-side is the default; the unified layout is available from the
   toolbar. The layout and `Collapse Unchanged` choices are remembered in `QcwSettings`
   (`gusu/diff/layout`, `gusu/diff/compact`).
5. **Word-level emphasis and unchanged collapsing** are view features over the line model; the
   model contract remains rows, hunks and statistics.
6. **Engine algorithm.** `SuDiffEngine` uses a deterministic Myers diff with a coarse pairing
   fallback.

## 14. Snapshot syntax highlighting

The panes show **aligned display rows**, not the source files: the right side is padded with
blank rows where the left added or removed lines, collapsed unchanged runs become a single
`... N unchanged lines ...` row, and the unified layout mixes both sides behind `+ ` / `- ` /
`  ` prefixes. An editor highlighter therefore cannot be attached to the pane documents
directly: a tree-sitter parse of that text is wrong, and even a block-state lexer loses the
state of the collapsed lines.

The seam highlights the **source snapshots** and maps the result:

1. `SuHighlighter::highlightPass()` runs one full pass and returns `SuTextHighlightSpan`s
   (document offsets + `SuHighlightRole`) instead of leaving the caller to read
   `QTextCharFormat` ranges back. Recording is enabled only for that call.
2. `plugins/contracts/SuSyntaxHighlightProvider.h` is the plugin SPI: an editor plugin
   implements `supportsPath()` + `highlight(path, text)`. The consumer resolves the provider
   through `SuFileTypeRegistry::editorForPath()` and `QcwPluginManager::getPluginT`, so the
   editor that would open the file supplies its own engine. `gscppeditor` implements it by
   reusing `SuCppEditor`'s engine choice (tree-sitter while the session accepts the text, the
   lexical fallback otherwise) through `suCppHighlightSnapshot()`; the same helper colours the
   editor's own fold-preview tooltip. The generic editor implements nothing, so unclaimed files
   stay plain.
3. `SuDiffView::setSourceHighlights(left, right)` takes spans in the model's source-text
   offsets, splits spans that cross a line break, maps each source line to its display block
   (`leftLine`/`rightLine`, offset 0 in side-by-side and +2 for the unified marker) and replays
   the mapped ranges through an internal `QSyntaxHighlighter` per pane. Roles are coloured with
   `SuEditorTheme::fromPalette(pane palette())`, so a palette change re-colours without
   re-parsing. A text-hash guard drops spans that belong to a previous comparison.
4. Producers (`gsdiffview`, `gsvcsdiffview` and the History inline diff) compute the spans once
   per side after reading and call `setSourceHighlights`; `SuVcsDiffView` asks its injected
   highlight function on every successful read, so a save or a stage refreshes the colours with
   the text.

Performance and limits: one parse/lex pass per side per read, bounded by the same caps as the
editor (tree-sitter 128 KiB, lexical fallback above it) and by `SuDiffModel`'s 8 MiB/200 000
line input cap. The provider runs on the GUI thread. LSP semantic highlighting is explicitly
out of scope: it needs an open document and a language service, while the diff only has
snapshots.
