# gusu Editor Problems Projection Design

Audience: gusu core/editor, `gscppeditor`/`gscppclangd` and test developers.

Related documents: `docs/editor-design.md` (document/viewer seams), `docs/lsp-design.md`
(clangd diagnostics and the Problems store), `docs/services-design.md` (store vs. service,
connectors, view-model ownership), `docs/syntax-highlighting-design.md` (viewer decorations,
gutter, theme), `docs/outline-design.md` and `docs/search-design.md` (Selection topic and
navigation surfaces), and `AGENTS.md` (current tree).

## 1. Goal

The Problems store collects **build** (`build/<project>/<buildId>`), **language-server**
(`clangd/<absolute path>`, `rust-analyzer/<absolute path>`) and **build-file-sync**
(`cmake-sync/<project>`) diagnostics, and the Problems panel lists them for the whole
workspace. The editor projects the same store into the editor tab that displays the same file:

- a wavy underline (squiggle) on the diagnostic range;
- a severity marker in the gutter;
- a diagnostic tooltip that takes precedence over the language hover on covered text;
- a per-file count in the editor status bar;
- correct behavior across windows, tabs, close/reopen, Save As, external reload and unsaved
  buffers, without inventing a second diagnostic store.

The projection is a **consumer of the existing store**: it reads `SuProblemManager`, never writes
it, and adds no service, no RPC and no topic. Producer ownership stays intact: only the
build/language-service/build-sync connectors clear their records.

### 1.1 Non-goals

- No text-offset correction for diagnostics produced for an older buffer (no marker drift
  repair; §4.4 and §10 describe the stale styling that is shown instead).
- No diagnostics for files that are not open in an editor; the Problems panel remains the
  cross-file surface.
- No new Problems record identity and no change to `SuProblem`/`SuProblemManager` or
  `SuLanguageService`.
- No quick-fix source change: `Ctrl+.` uses the language session's own published diagnostics.
- No gutter "problem list popup" and no hover card with actions.

## 2. The seams this design builds on

| Component | Current role | Consequence for the projection |
|---|---|---|
| `SuProblemManager` (`core/common`) | Process store: owner → records, `snapshot()` + revisioned `changed()`, `replaceProblems/addProblems/removeProblems`, `removeBuildProblems`, `clearProject/clearFile/clearAll`, `problemsForFile()` | The editor filters by path and applies the same revisioned batches the panel model applies. No protocol change. |
| Build provider (`plugins/buildservice`) | One `addProblems(owner,{record})` per parsed diagnostic; `removeBuildProblems(project)` when a build enters `Preparing`; `clearProject` on project removal. Owner includes `buildId`. | Build records change one by one and are cleared at build start. A build refresh never clears language-server records and vice versa. |
| Language connectors (`gscppclangd`, `gsrustanalyzer`) | The language session publishes `diagnosticsPublished(path, diagnostics, version)`; the connector calls `replaceProblems(<provider>/<path>, …)` with `source = "clangd"` or `"rust-analyzer"` and `category = "lsp"`. The session emits an empty set on every sent didChange and on close/stop/crash (except providers that keep diagnostics for closed files under the session root). | Language-server records describe the last text sent to the server. The editor still needs its own freshness marker after a local edit. |
| CMake project sync (`gscmakeeditor`) | Writes per-project `cmake-sync/<project>` warning records for build-file edits or removals it refused, with `source = "CMake sync"`. | Build-file-sync records are displayed like any other owner's records. |
| `SuTextViewer` / `SuPlainTextViewer` | Owner-keyed `setDecorations()` extra selections (background/foreground/underline, wave and full-width), line-number + fold gutter, severity column, current-line highlight, `foldMarkerClicked`, prioritized tooltip chain | The projection adds the severity column and tooltip arbitration through these viewer APIs. |
| `SuLspEditorSupport` | Installs a language hover handler in the viewer tooltip chain at priority 0; token + document-revision checks | Diagnostics win over hover on covered text without depending on event-filter order. |
| `SuTextEditor` | Owns `SuDocument` + `SuTextViewer`; status widget with position/format/state; document hooks; session state; publishes Selection/CurrentEditor topics | The projection attaches here (not in a plugin), so generic editors also show build problems and no plugin-to-plugin wiring is needed. |
| `SuEditorService` | One open tab per path process-wide; `openFileAt()`; `openFileRange()` for a selectable range | One projection per document; navigation can use the range when the producer supplied one (§6.1). |

`SuProblem` positions are **1-based** line/column; `endLine`/`endColumn` are 1-based and the end
column is just past the last character (the conversion adds 1 to the zero-based LSP end). Build
diagnostics commonly leave `endLine`/`endColumn` at `0`; the projection tolerates that.

Paths are absolute and clean on all sides (`SuDocument`, `SuBuildOutputParser`,
`SuLspConversions`, `SuClangdProblemsConnector`), but **not canonicalized**. The projection
matches with exact string equality, like `problemsForFile()`; a file reached through a symlink
can therefore miss its records (store limitation, documented in §10).

### 2.1 tree-sitter is syntax infrastructure, not a Problems producer

The class is named `SuSyntaxTree` ("the tree-sitter parser") and `SuDocumentSyntax` is the
per-document syntax session, but neither produces Problems:

- `SuDocumentSyntax` owns the tree, applies every document edit and emits
  `changed(generation)`; its surface is `tree()`, `query(purpose)`, `generation()`,
  `isAvailable()` and `isSizeCapped()`. It has no `SuProblemManager` include, no store write and
  no diagnostics mapping.
- The language descriptors install `highlights` and `folds` queries; there is no
  `diagnostics`/`errors` query.
- The consumers are the language highlighters, `SuFoldingController` and the Outline models.
  None walks `ERROR`/`MISSING` nodes to report them.
- The record producers are the build provider, the language-service connectors and the CMake
  project sync; their owners are `build/<project>/<buildId>`, `clangd/<path>`,
  `rust-analyzer/<path>` and `cmake-sync/<project>`.
- `isAvailable() == false` and `isSizeCapped()` are availability outcomes (grammar missing,
  query failure, over 128 KiB cap), not diagnostics; they are not written to the store.

So build, language-server and build-file-sync diagnostics are the complete set of producers, and
this projection needs no tree-sitter-specific code. The product has no tree-sitter Problems
producer. Adding one would be a separate product decision: error recovery is noisy for
preprocessor/Qt-style macros, it would overlap clangd on the same ranges with different
messages, and a syntax session exists only at or below the 128 KiB cap. The store's per-owner
model would display another producer through its own owner/category without changes to the
projection.

## 3. Display design

The editor uses four signals for the same fact, each with a different job. A single mechanism is
not enough: squiggles are spatial, the gutter survives folded/visible-line constraints, hover
carries the full text, and the status bar is the only always-visible count.

### 3.1 Defaults by severity

| Severity | Squiggle (trusted) | Squiggle (stale) | Gutter mark | Status bar | Tooltip |
|---|---|---|---|---|---|
| Error | wave underline, red | wave underline, red at ~60 % alpha | `error-compact` icon, red | counted | yes |
| Warning | wave underline, golden amber | wave underline, amber at ~60 % alpha | `warning-compact` icon, amber | counted | yes |
| Info | wave when enabled, else none | wave when enabled, at ~60 % alpha | `info` icon, blue | counted in the tooltip, not the label | yes |
| Note | wave when enabled, else none | wave when enabled, at ~60 % alpha | `note` icon, gray | counted in the tooltip, not the label | yes |

Rationale: errors/warnings deserve a mark in the text; info/note are usually "hint-level" and
would add noise (and long ranges) to every file. They remain reachable through the gutter and
the Problems panel, and the `information` setting turns their underlines on. Colors do **not** set
`foreground`: syntax highlighting owns text color; diagnostics only add an underline and (for
the line fallback) a background. Every diagnostic uses the same wave shape, trusted or stale,
in both themes; staleness changes only the alpha, never the underline style.

### 3.2 Squiggles

- `SuTextDecoration` has `SuUnderlineStyle { None, Single, Wave, Dotted }`, `underlineColor`
  and `fullWidth`; the viewer maps `Wave` to `QTextCharFormat::WaveUnderline`, `Dotted` to
  `DotLine`, and sets `QTextCharFormat::setUnderlineColor`. The Problems projection always uses
  `Wave` (including stale diagnostics and info/note); `Single`/`Dotted` remain available to
  other decoration owners.
- One decoration per merged range (see §4.3). Overlapping ranges are merged for drawing with
  the highest severity; adjacent but disjoint ranges stay separate (merging them would underline
  text no diagnostic covers). Tooltips still list every record.
- Decorations are painted as owner `"problems"` extra selections. Painting order is fixed:
  current-line highlight first, owner decorations after, so a squiggle is always on top of the
  line tint.
- A `length == 0` range is normalised before drawing (§4.6); it never produces a zero-length
  extra selection.

### 3.3 Whole-line fallback

A diagnostic is drawn on the line instead of a token when the producer gave no usable range
(build `endLine/endColumn == 0`) and the position does not sit on a word:

- if the start character is a letter/digit/underscore, underline that word (language-neutral
  UTF-16 scan, bounded to the line);
- otherwise underline one character at the start;
- if the line is empty or the start is at/after the line end, draw a **full-width background
  tint** of that block (`fullWidth` decoration, alpha 26 for error, 20 for warning, 16 for
  info/note) plus the gutter marker.

The optional `gusu/editor/problems/errorLine` setting (default off) additionally tints every
error line. It is off by default because the current-line highlight and the selection already
tint lines, and a permanent error wash makes dense files unreadable.

### 3.4 Gutter

Layout inside the single gutter widget (left → right):

```
[ severity 20 px ][ line numbers ][ fold 18 px ]
```

- The severity column is **always reserved** while the projection is attached and
  `gusu/editor/problems/gutter` is on (default). Reserving it only when marks exist would shift
  every line number left/right each time clangd clears and republishes while typing; a stable
  column is worth the 20 px. The 12 px glyph is centred with 4 px of breathing room on each
  side, so it never touches the window/splitter edge. Reserving it also keeps the gutter visible
  when line numbers are turned off; the console never enables it.
- One mark per line: the highest severity on that line (Error > Warning > Info > Note). The
  mark is a 12 px codicon tinted with the severity color (`error-compact`, `warning-compact`,
  `info`, `note`); the viewer falls back to the legacy dot when a mark has no icon. Stale marks
  keep the same icon at ~55 % opacity (`hollow` fades the icon; it still draws a ring for a
  legacy icon-less mark). Hidden (folded) blocks are skipped by the
  `block.isVisible()` paint loop.
- Fold clicks keep using the rightmost 18 px; severity/number clicks are ignored by folding.
  `foldMarkerClickedAt()` accounts for the severity column in its x-math.
- Hovering a mark shows the same tooltip as hovering the text. Clicking a mark selects the
  first diagnostic on that line; a click never silently changes the file.
- Painting uses the same font/palette as the line numbers; the severity color comes from the
  fixed palette (§3.7).

### 3.5 Hover

- The projection registers a tooltip handler at priority **100** in the viewer tooltip chain;
  the language hover registers at priority **0**. `SuPlainTextViewer` installs one viewport
  `ToolTip` filter and asks the handlers in descending priority until one returns `true`.
- On a covered position (or a line whose only diagnostic has no usable range), the projection
  shows an HTML tooltip and consumes the event; otherwise it returns `false` and the hover is
  requested unchanged.
- Tooltip content, per record: severity, HTML-escaped message, `source` and `code` when present,
  and a stale note. Several records at the position are separated by a horizontal rule; at most
  five are shown, then `+N more`.
- `QToolTip::showText()` is anchored at the help event's global position and parented to the
  viewport. An in-flight hover from the previous position can arrive while a diagnostic tooltip
  is visible; the hover move tolerance and token checks bound that race; see §10.
- Gutter tooltips use the same content, anchored at the gutter position.

### 3.6 Status bar

`SuTextEditor`'s status widget has one label after `stateLabel`:

- text `2 errors, 1 warning` (singular/plural), hidden when the file has no errors or warnings;
  info/note counts alone do not show the label;
- when any record for the file is stale, append `(1 out of date)`; info/note are not in the
  label but are in the tooltip;
- tooltip: per-severity counts, per-source counts (`clangd`, `compiler`, `cmake`, …), the stale
  explanation, unmapped and hidden counts, and the F8/Shift+F8 hint;
- the label reports **this file**, not the workspace; the Problems panel remains the global
  count. The label is not clickable; the editor has no view/service coupling for it.

### 3.7 Theme

`SuProblemVisuals` (`core/common`) is the single fixed diagnostic palette and codicon table;
`SuEditorTheme::diagnosticColor()` delegates to it:

| Role | Color | Gutter icon |
|---|---|---|
| Error | `#e5484d` | `error-compact` |
| Warning | `#b8860b` | `warning-compact` |
| Info | `#3794ff` | `info` |
| Note | `#8a8a8a` | `note` |

The values are deliberately independent of the light/dark syntax table: error stays red and
warning stays golden amber (chosen so the two do not read as the same warm color), and a theme
switch never recolors a squiggle or a gutter icon. `SuIcons::pixmap(name, color, size, dpr)` and
`SuIcons::icon(name, color)` render the codicon with that explicit color. The projection still
rebuilds on `PaletteChange`/`ApplicationPaletteChange` (a `paletteChanged()` signal on
`SuTextViewer`) for layout and repaint; the diagnostic colors themselves do not change.

The **Problems panel** uses the same table in `SuProblemsModel`: the Severity cell returns a
16 px severity icon as `DecorationRole` and the fixed color as `ForegroundRole`; every other
column returns no foreground role, so File/Line/Message keep the normal theme text color. A
small `SeverityItemDelegate` in `SuProblemsView` paints that one column and reserves a 4 px gap
between the icon and the word. The panel therefore matches the editor gutter in both themes. The
File cell shows the path inside its project when the record carries a project name (the Project
column already names it); the tooltip keeps the full path used for navigation.

## 4. Merge, dedup and revision invalidation

### 4.1 Data flow

```text
build / language-server / CMake-sync connectors
        └─> SuProblemManager (owners, revision, changed) ──> Problems panel model (all files)
                                      │
                                      └──> SuEditorProblems (one per open editor)
                                               ├─ decorations ("problems" owner)
                                               ├─ gutter marks ("problems" owner)
                                               ├─ overview marks ("problems" owner)
                                               ├─ tooltip handler (priority 100)
                                               └─ status label
```

There is one merge point, the store. The editor does not consume `SuLanguageService` and does
not know which producer a record came from beyond its `source`/`ownerId`/`category` fields.
Consequently another producer (linter, spell checker, external analyzer) appears in the editor
without touching `core/editor`.

### 4.2 Per-file subscription

`SuEditorProblems` follows the `SuProblemsModel` pattern:

1. At construction (and on a path change) it reads `problemsForFile(path)` once and records
   the store revision.
2. It subscribes to `SuProblemManager::changed` once.
3. For each batch it applies only what touches the current path:
   - a removed id that is in the projection's map is dropped;
   - an added/updated record whose `path` matches is inserted/replaced;
   - anything else is ignored.
4. If `change.revision != recordedRevision + 1`, events were missed (nested event loop, test
   injection): discard the batch, call `problemsForFile(path)` again, keep the current
   stale-owner set, and continue.

The projection keys records by `SuProblem::id` (which the store prefixes with the owner), so
different owners never overwrite each other. `problemsForFile()` stays a linear scan; it is used
only for the initial read and revision gaps, not per batch. The batch carries the full records
needed for the path test, so no store index is required.

### 4.3 Identity, merge and dedup

Two records are **the same visual problem** when all of the following match:

```
path, startLine, startColumn, endLine, endColumn, severity, code, message
```

`ownerId`, `source`, `timestamp`, `projectName` and `category` are deliberately excluded, so a
build error and the same clangd error at the same place collapse into one underline. Within the
group the projection keeps:

- the **highest severity** for color/underline (`Error > Warning > Info > Note`);
- all matching records for the tooltip, with `source` and `code`;
- a source list such as `clangd, compiler`.

Rules for non-identical records:

- same position, different message (different wording from gcc/clang, or a note and an error):
  both stay; drawing merges overlapping ranges and uses the highest severity, the tooltip lists
  both;
- overlapping but not identical ranges: interval-merge for drawing only (disjoint stays
  disjoint); tooltips remain per record;
- `Note`/`Info` never win the color over a warning/error on the same line;
- ordering is deterministic: start position, then severity descending, then source, then
  message.

The store's own id policy still collapses identical records *inside one owner*: the default
local id is `path:line:column:code:message`, prefixed by the owner
(`owner|path:line:column:code:message`). Cross-owner collapse in the editor projection uses
the fields above. The Problems panel groups identical cross-owner records by default as well
(`gusu/problems/mergeDuplicates`); the panel and the projection each read the store and group
independently, so turning the panel toggle off does not change the editor's merge.

### 4.4 Trust: what revision invalidation means per source

The store cannot tell the editor whether a record still describes the current buffer. The
projection adds a small, provider-neutral freshness model on top:

- **Trusted** — the record was published by its owner after the last buffer edit, or the buffer
  has not been edited since it was loaded. Drawn normally.
- **Stale** — the buffer was edited after the record was published, and the owner has not
  published again. The wave stays; its color is reduced to ~60 % alpha and the gutter icon is
  faded. Counted as "out of date".

A per-owner untrusted set records which owners' records are stale. The projection connects both
`SuTextViewer::textChanged` and `SuDocument::modifiedChanged(true)`, because the exact order of
`textChanged` and `modifiedChanged` during a key press is not guaranteed; either signal on a
modified document is enough to untrust the current owners. Owners are pruned from the set
whenever they no longer have records on the path.

| Event | Effect |
|---|---|
| buffer content changes while `document->isModified()`, or `SuDocument::modifiedChanged(true)` | every owner on this path is inserted into the untrusted set; presentation is refreshed immediately with stale styling; positions are remapped after a 150 ms debounce |
| buffer content changes while the document is **clean** (initial load, clean reload) | no trust change; remap immediately |
| store batch touches this path, from owner X | X is removed from the untrusted set; the batch is applied and painted immediately |
| path change / new document | records, decorations and the untrusted set are cleared, then reseeded from the store for the new path |
| save | no trust change: build records stay stale until the next build republishes them; a language server may republish after didSave, which retrusts it through the store batch |

How the producers interact with this model:

- **Language servers**: the session emits an empty diagnostics set before every sent didChange
  and on didClose/stop/crash, then republishes version-gated diagnostics. The empty set arrives
  as a removal batch, the republish as an add/update batch, so the editor never keeps a
  language-server mark across an edit. A provider that keeps diagnostics for closed files under
  its session root republishes them through the same owner/path model.
- **Build and build-file sync**: records describe disk content. After a local edit they are
  stale until the next build or sync clears and republishes them. A build that runs while the
  buffer is dirty is an explicit user action; its records are accepted as trusted (the IDE does
  not snapshot dirty buffers for the compiler). This is the one documented approximation;
  closing it would need a "produced from buffer" flag on the record (§10).

Three revisions are kept separate:

1. **Store revision** — ordering/gap detection only (§4.2).
2. **LSP document version** — enforced by the language-service session; the store never carries
   it, and this design does not add it.
3. **`QTextDocument::revision()`** — a best-effort stale marker for the Selection topic and
   hover/rename checks; the projection does **not** use it as a diagnostic key (it resets on
   load). Trust uses the document's modified state plus producer events instead.

### 4.5 Clear/refresh matrix

| Cause | Store effect | Editor effect |
|---|---|---|
| language didChange sent | document's diagnostics cleared (empty, version -1) | marks removed, then republished |
| language didClose / session stop / crash | document's records cleared (or all session docs) | marks removed |
| build enters `Preparing` | every `build/<project>/*` owner removed | build marks removed for that project |
| build diagnostics stream in | one transaction per record | each matching editor rebuilds |
| project removed (with deletion) | `clearProject` | tabs are closed after the prompt; projection destroyed |
| project closed (tabs stay) | unchanged | unchanged |
| editor closes | none (the editor never writes the store) | projection destroyed; the language session clear arrives through its own close |
| path change / Save As | language didClose(old)+didOpen(new); build records for the old path stay until the next build | old decorations cleared immediately; new path projected |

The editor must **never** call `clearFile`/`clearProject`; that would let a consumer delete a
producer's data. Orphan build records for a path that no longer exists remain visible in the
Problems panel until the next build; that is a store/producer policy, not something this feature
changes.

### 4.6 Position mapping and remap

For a record with 1-based `line`,`column`,`endLine`,`endColumn`:

```text
block     = document->findBlockByNumber(line - 1)
start     = block.position() + clamp(column - 1, 0, block.length() - 1)
end       = endLine > line ? mapped(endLine, endColumn) : start + (endColumn - column)
```

- `endLine <= line && endColumn <= column`, or end fields `0`: apply the word/line fallback of
  §3.3;
- a line beyond the document (stale build record after lines were deleted): the record is
  dropped from drawing and counted as unmapped in the status tooltip; it is not clamped to the
  last line (that would point at unrelated code);
- positions are never allowed to exceed `document->characterCount() - 1`; a zero-length result
  becomes a one-character or full-line decoration;
- remapping happens on every store batch, on a clean load, and 150 ms after an edit (one
  resettable timer, coalescing typing bursts). An edit also discards the timer when a store
  batch arrives first.

### 4.7 Why the store and the language contract do not change

The projection needs (a) a per-path filter, (b) end positions and (c) owner identity. All three
already exist. No path index or per-record version is required for the current batch sizes; the
editor is one subscriber among a handful. Keeping `SuProblem`/`SuProblemManager` untouched also
means the Problems panel, build provider and language connectors do not change, and the
projection lives in `core/editor` alone.

## 5. Lifecycle

The process has **one editor per path** (`SuEditorService::openFile()` activates an existing tab,
even in another window), so there is at most one projection per document. The projection is
per-viewer, not per-window: two different files in two windows have independent projections that
read the same store.

| Scenario | Behavior |
|---|---|
| Same file opened from another window | the existing tab is activated; its existing projection and decorations are reused; no second subscription |
| Two windows, two files | one projection each; a batch for file A rebuilds only A; status labels are per editor and visible only while that editor is the window's current view |
| Tab closed | projection destroyed before the viewer/document; decorations and connections die with it; no store write |
| Tab reopened | new projection reads `problemsForFile()` (build records reappear immediately, trusted because a new projection starts with an empty untrusted set); the language session reopens the document and republishes |
| Switch tabs / hide window | projection stays alive and current; no rebuild on activation (the store is unchanged); redraw happens through Qt |
| Unsaved buffer (dirty) | language marks track the buffer via version-gated publishes; build marks are stale-styled until the next build; status appends "out of date" |
| Save | language didSave (and may republish afterwards); build marks stay stale until the next build; the tab's dirty marker clears as usual |
| Save As / rename / project move | `SuDocument::pathChanged` clears the old projection and reseeds the new path; the language session does didClose(old)+didOpen(new); old build records are not cleared by the editor (see §4.5) |
| Clean external reload | `setPlainText` emits a text change while the document is clean → remap without untrusting; the language session syncs and republishes; build marks keep their previous trust (metadata limitation, §10) |
| Deleted on disk, dirty buffer | same as dirty; the close prompt/Save As flow is unchanged; unmappable records are dropped with a count |
| Read-only (undecodable encoding, >32 MB) | no language sync; build marks are shown and cannot become stale through editing |
| File >2 MiB | the language server is not synchronized (no language-server marks); build marks still project |
| Session restore | tabs are rebuilt clean from disk; the store starts empty in a new process, so only producers active in this session contribute; a subsequent build or language publication fills the projection |
| Application shutdown | services stop before windows/tabs; the language session clears its owners; projections may outlive the service but only read the store, which is process-level and alive; destruction order is projection → viewer → document |

The last row is important: `SuLspEditorSupport` holds its service through a `QPointer`; the
projection never touches the service at all, so it is immune to that ordering.

## 6. Boundaries with existing features

### 6.1 Selection, Problems navigation and current editor

- The projection **publishes nothing**. It does not touch `win/gusu/selection/text` or
  `win/gusu/editor/current`; adding diagnostics to the selection payload would make every
  cursor move carry a record list and would replay stale data to late subscribers.
- It **consumes nothing** either; diagnostics are keyed by the document path, so no selection
  revision is needed.
- Moving the caret or selecting text never rebuilds diagnostics (no dependency on selection
  revision). Cursor moves only affect the current-line highlight, which is drawn separately.
- Problems-panel activation uses `openFileAt()`; the panel does not pass a selectable range
  because a diagnostic location carries none. Search results use `openFileRange()`.
- The editor's own next/previous problem navigation calls `revealPosition()` (or
  `revealRange()` for a precise range); the ordinary selection topics are then published by
  `SuTextEditor`, exactly as for any other navigation.

### 6.2 Outline

- Outline keeps its model (`SuEditor::outlineModel()`) and subscribes to Selection; the
  projection is not involved.
- They share the gutter: the severity column is leftmost, folding stays rightmost. Fold
  clicking and reveal-on-navigation are unaffected.
- Diagnostic navigation unfolds a hidden target before revealing it; `SuTextEditor` does this
  in `revealPosition()`/`revealRange()`, so reusing those paths inherits the behavior.
- A diagnostic whose line is hidden by a fold has no painted squiggle or gutter mark while it is
  hidden, because the paint loop skips invisible blocks; the status count and the Problems panel
  still include it. Unfolding shows it. A fold's first line does not show an aggregate
  "problems inside folded range" marker.

### 6.3 Folding

- The projection only reads block visibility through the paint loop; it never calls
  `setVisible()`, never edits the document and never touches `SuFoldingController`.
- A full-line background for a hidden block is not painted by Qt; this is consistent with the
  behavior of extra selections on hidden blocks.

### 6.4 Search Results, Find bar and the in-editor search

- Search Results navigation selects a range (`revealRange`), so the selection highlight paints
  over the squiggle. The two use different mechanisms: search uses the real `QTextCursor`
  selection, diagnostics use owner-keyed extra selections.
- Search Results also publishes every match to the current editor under owner `search/results`
  through `win/gusu/search/matches`; diagnostics use owner `problems`. The two owners stay
  independent.
- The Find bar also uses the cursor selection for the current match; diagnostics remain
  underneath. Replace/Replace All do not interact with decorations; they edit the document and
  the projection reacts like any other edit.
- The `"problems"` decoration owner is reserved for this feature; search hits use
  `"search/results"` and occurrences use `"occurrences"`.

### 6.5 Problems panel

- The panel model (`SuProblemsModel`) is process-shared and lists every file. The projection is
  per-editor presentation derived from the same store; there is no shared model and no second
  subscription layer.
- The panel model keeps every raw record but, by default, shows one row per identical
  `(path, range, severity, code, message)` group across owners. The first reporting owner
  supplies the visible source; removing that owner moves the row to the next owner in the group,
  and removing the last owner removes the row. `gusu/problems/mergeDuplicates` (default true)
  controls this; the **Merge Duplicates** toolbar action edits the setting. Turning it off shows
  every record; the model never changes the store or record identity. The **Clear** toolbar
  action calls `SuProblemManager::clearAll()` (a store transaction), so every Problems view and
  editor projection empties. Clear does not ask a producer to republish: the list stays empty
  until the next build or language-server diagnostics arrive, then that owner's records
  reappear.
- The editor status count is per file; the panel count is workspace-wide. Both are correct
  because they answer different questions.

### 6.6 Current-line highlight, syntax highlighting and theme

- The current line is a `FullWidthSelection` extra selection built first; diagnostics are
  appended after it, so squiggles are not hidden by the line tint.
- Syntax highlighting writes `QTextLayout` formats, not extra selections; the two never fight.
  Diagnostics must not set `foreground` (it would override syntax colors) and must not trigger
  a rehighlight.
- Colors come from `SuEditorTheme`/`SuProblemVisuals`, and the diagnostic palette is fixed
  across light and dark; a palette change still rebuilds decorations for layout/repaint without
  recoloring them. The Problems panel consumes the same table (§3.7), so the panel and the
  editor cannot drift apart.

### 6.7 Hover, completion and code actions

- Hover: diagnostics priority 100, hover priority 0 (see §3.5). On a covered position the hover
  request is not sent; elsewhere hover is unchanged. An already-visible hover tooltip is
  replaced by the diagnostic tooltip through `QToolTip::showText`.
- Completion and definition are keyboard/mouse paths that do not use tooltips; unaffected.
- `Ctrl+.` code actions use the language session's published diagnostics (not the store) and
  remain language-service-based. Build and build-file-sync diagnostics are not quick-fixable by
  design.

### 6.8 Settings and topics

- The projection publishes no topic. Display settings live under `gusu/editor/problems/*` and
  reuse `app/gusu/editor/settingsChanged`; no diagnostics-specific topic is introduced.
- There is no `SuProblemManager` signal from the editor side; the store remains the only
  channel.

## 7. API summary

The projection adds no field or method to the Problems contracts: `SuProblem`,
`SuProblemManager`, `SuLanguageService`, `SuBuildProblems`, `SuClangdProblemsConnector`, and
`plugins/contracts/*` keep their shape. The Problems panel owns its own model/view grouping,
merge toggle, toolbar and accessibility; the store is unchanged.

| File | Role |
|---|---|
| `core/editor/SuTextViewer.h` | `SuUnderlineStyle`; `SuTextDecoration{underlineStyle,underlineColor,fullWidth}`; `SuGutterMark{block,color,hollow,toolTip,icon}`; `setGutterMarks/clearGutterMarks`, `setDiagnosticsColumnVisible`, `addToolTipHandler(owner,priority,handler)/removeToolTipHandler`, `paletteChanged()` signal, `SuOverviewMark.position` |
| `core/editor/SuPlainTextViewer.cpp` | wave/dotted/full-width extra selections; severity gutter column (width/icon-or-dot paint/click regions/hover); one viewport ToolTip filter with a prioritized handler chain; palette signal |
| `core/editor/SuEditorProblems.h/.cpp` | store subscription, per-file records, merge/dedup, trust, mapping, decorations/gutter/overview marks, tooltip HTML, counts, next/previous query |
| `core/editor/SuTextEditor.h/.cpp` | owns the projection; status label; navigation commands/handlers; destruction order; no topic changes |
| `core/editor/SuEditorTheme.h/.cpp` | fixed theme-independent diagnostic colors and background; delegates the color table to `SuProblemVisuals` |
| `core/common/SuProblemVisuals.h` | shared fixed severity colors and codicon names for the editor and Problems panel |
| `core/common/SuIcons.h/.cpp` | `pixmap(name,color,size,dpr)` and `icon(name,color)` for palette-independent severity glyphs |
| `plugins/problemsview/SuProblemsModel.cpp` | Severity `DecorationRole` and severity-only `ForegroundRole`; other columns stay normal |
| `plugins/problemsview/SuProblemsView.cpp` | `SeverityItemDelegate` with a 4 px icon/text gap for the severity column |
| `core/contracts/SuEditorActionIds.h` | `NextProblem`/`PreviousProblem` ids |
| `core/workbench/SuWindow.cpp` | command registration + Edit menu contributions (F8 / Shift+F8) |
| `core/lsp/SuLspEditorSupport.cpp` | registers the hover tooltip through the viewer chain at priority 0 |
| `core/CMakeLists.txt` | includes `SuEditorProblems.*` in the `gusucore` file set |
| `tests/` | projection and panel tests (§9) |

The projection's public surface:

```cpp
// core/editor/SuEditorProblems.h (pimpl, GUSU_EXPORT)
class SuEditorProblems : public QObject
{
    Q_OBJECT
public:
    // Subscribes to the process store when @c store is null; a test may pass the singleton.
    // The projection follows SuDocument::pathChanged itself, so the editor does not have to
    // forward path events.
    explicit SuEditorProblems(SuDocument* document, SuTextViewer* viewer,
                              SuProblemManager* store = nullptr, QObject* parent = nullptr);
    ~SuEditorProblems() override;

    QString path() const;
    bool hasProblems() const;          // at least one mapped record
    int problemCount() const;          // every record for the path, including unmapped
    int staleCount() const;            // records whose owner is untrusted
    int unmappedCount() const;         // records that point outside the current text
    int hiddenCount() const;           // records omitted by the 2,000-range rendering cap
    QPair<int, int> counts() const;    // errors, warnings
    int infoCount() const;
    int noteCount() const;
    QHash<QString, int> sourceCounts() const;
    QList<SuProblem> problems() const; // records for the path in document order
    QString toolTipHtmlAt(int position) const; // empty when nothing covers the position

    // Next/previous mapped problem from a UTF-16 position, wrapping; false when none.
    bool nextProblem(int position, bool forward, int* start, int* end) const;
    // First mapped diagnostic on a block; used by a gutter-mark click.
    bool problemAtBlock(int block, int* start, int* end) const;

    // Full resync from problemsForFile(); used after a revision gap and by tests.
    void refreshFromStore();
    // Reloads the display settings and reapplies them.
    void applyDisplaySettings();

signals:
    void problemsChanged();            // counts/records changed; status label listens

private:
    SuEditorProblemsPrivate* impl;
};
```

`SuTextEditor` exposes it only through a concrete accessor (`SuEditorProblems*
problemsProjection() const`) for the status label, the navigation handlers and tests; the
abstract `SuEditor` interface and the editor service stay unchanged. `SuTextEditorPrivate`
deletes the projection **before** the viewer and the document. The projection removes its
tooltip handler and clears its decorations, gutter and overview marks in its destructor; its Qt
connections to the document and viewer die with it.

Status/key/shortcut contracts:

- Decoration/gutter/overview owner: `"problems"` (per viewer; the viewer is one document).
- Tooltip owners/priorities: `"problems"` = 100, `"hover"` = 0.
- Status label: `2 errors, 1 warning` / `(1 out of date)`, tooltip breakdown by severity/source.
- Commands: `gusu/Edit/nextProblem` (F8), `gusu/Edit/previousProblem` (Shift+F8), enabled by the
  projection's `hasProblems()`.
- Editor keys: `gusu/editor/problems/{inline,gutter,errorLine,information}` (defaults
  `true,true,false,false`).

## 8. Settings and Problems panel

The display keys are loaded by `SuEditorSettings`, applied by `SuTextEditor::applySettings()`
through `SuEditorProblems::applyDisplaySettings()`, and edited on the workspace-level **Editor**
page (`SuEditorPreferencesPage`). The keys apply to every editor kind; the Editor page is not
C++-specific. Inline off leaves the gutter, tooltip and status counts; gutter off hides the
severity column; `errorLine` adds a full-width error tint; `information` enables wave underlines
for info/note diagnostics.

The Problems panel model keeps raw records by id and groups identical cross-owner diagnostics
(path/range/severity/code/message) by default; the representative follows the first owner and
moves to the next owner when one disappears. The **Merge Duplicates** action in the top-right
toolbar toggles and persists `gusu/problems/mergeDuplicates` (default true); the same toolbar
carries Copy, Export to CSV, Adjust Columns and Clear. Clear empties the shared store without
asking a producer to republish; the list stays empty until the next build or language-server
diagnostics. Clear is enabled only while the list has rows. The panel, list and toolbar have
accessible names and descriptions.

## 9. Test coverage

### 9.1 Projection tests

`gusu_problems_projection_test` links `gusucore` and runs offscreen with a `QTemporaryDir`,
`SuDocument::load()`, `SuPlainTextViewer` and `SuEditorProblems`, driving
`SuProblemManager::replaceProblems/addProblems/removeProblems` directly. It covers:

1. snapshot → decorations, gutter marks and counts (error + warning);
2. a record without end fields → word underline; an empty line → full-width fallback;
3. a language-server duplicate of a build record → one decoration, two sources in the tooltip;
4. same range with a different message → one painted range, two tooltip entries;
5. error + warning on one range → error color;
6. a record beyond the last line → not painted, counted as unmapped;
7. edit → stale styling for existing owners, remap after the debounce; a language-server
   clear+republish → fresh again; `refreshFromStore()` after a simulated gap;
8. a stale group becomes trusted again when one of its records is republished;
9. path change → old decorations gone, new-path records projected;
10. tooltip HTML escaping (`<b>` in a message must not become markup), multi-record
    formatting and the stale note;
11. navigation: next/previous from before/inside/after a diagnostic, wrap and block lookup;
12. clearing records empties decorations and gutter marks;
13. display settings: inline off, gutter off, error-line tint, the information setting's info/note
    wave underlines, and their defaults;
14. a theme switch keeps records, fixed colors/icons and the reserved severity column.

### 9.2 Viewer and editor tests

- `gusu_text_viewer_test`: wave underline rendering and color, dotted underline primitive,
  full-width decoration, gutter mark and the reserved diagnostics column, tooltip handler
  priority/fallthrough/removal, and the palette signal.
- `gusu_icons_test`: the fixed-color severity pixmap ignores the palette.
- `gusu_editor_test`: a `SuTextEditor` with a build problem shows the decoration, gutter mark
  and status label; an edit marks the record stale and appends "out of date"; saving does not
  retrust it; clearing the store removes them; the editor handles Next/Previous Problem.
- `gusu_cpp_editor_plugin_test`: the real `gscppeditor` editor loads and its gutter is present;
  the plugin does not need a language service for that check.

### 9.3 Panel tests

- `gusu_problems_model_test`: fixed columns and severity roles, project-relative file display,
  cross-owner grouping and representative hand-off, and the merge toggle.
- `gusu_problems_view_test`: the real plugin, the toolbar actions and codicons, accessible
  names, the merge toggle through the view, and Clear emptying the shared store without
  immediately refilling the list.
- `gusu_window_new_menu_test`: F8/Shift+F8 command registration and shortcuts.

### 9.4 Boundary tests

- `gusu_lsp_editor_support_test`: a higher-priority tooltip handler consumes the event so the
  language hover is not requested; ordinary text still requests hover.
- `gusu_problems_navigation_test`: Problems activation opens the file at the one-based
  line/column through `openFileAt()`.
- `gusu_selection_topic_test` covers the Selection/CurrentEditor topics that the projection
  neither publishes nor consumes.

## 10. Limitations and approximations

- **Extra-selection cost.** The projection renders at most 2,000 merged decorations, highest
  severity first; records beyond the cap are counted as hidden and reported in the status
  tooltip. Rendering is not virtualized beyond that cap.
- **Gutter width.** The severity column reserves 20 px in every editor whose projection is
  attached; `gusu/editor/problems/gutter` turns it off. The trade-off is a stable column while
  diagnostics clear and republish.
- **Stale position drift.** Stale build and build-sync marks are remapped by line/column, not
  by text edits; the reduced-alpha wave, the faded gutter icon and the tooltip note are the
  honesty mechanism.
- **Build while the buffer is dirty.** The build reads disk and its records are accepted as
  trusted after the build batch. The IDE does not snapshot dirty buffers for the compiler; a
  `producedFromBuffer` flag on `SuProblem` would be needed to close this approximation.
- **Path identity.** No canonicalization, so a symlinked path can miss records. This is the
  store's path contract.
- **Hover race.** A hover response requested just before moving onto a diagnostic can replace
  the diagnostic tooltip; the existing move tolerance and token checks bound it.
- **Panel/editor divergence.** The Problems panel's Merge Duplicates toggle is independent of
  the editor projection's merge; with the toggle off, the panel shows every record while the
  editor still merges for drawing.
- **Accessibility.** The panel, list and toolbar expose accessible names and descriptions; no
  further screen-reader-specific behavior is provided.
