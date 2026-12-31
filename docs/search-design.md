# gusu Search Design

This document specifies the Search Results contract and panel, Find References, the clangd
background-index policy and Find in Files. Syntax highlighting and VCS are covered by their
own documents.

Related documents: [`docs/services-design.md`](services-design.md) (service protocol, D13/D15),
[`docs/editor-design.md`](editor-design.md) (editor seams and navigation), [`docs/lsp-design.md`](lsp-design.md)
(language service and clangd sessions), [`docs/language-features-design.md`](language-features-design.md)
(reference requests and navigation), [`docs/outline-design.md`](outline-design.md),
[`docs/console-design.md`](console-design.md), [`docs/view-reveal-design.md`](view-reveal-design.md).

## 1. Components

| Piece | Where |
|---|---|
| `SuTextPosition` / `SuRange` | `core/contracts/SuTextTypes.h` |
| `SuSearchMatch`, `SuSearchResult`, `SuSearchEnd`, `SuSearchOptions`, `SuSearchTransform` | `core/common/SuSearchTypes.h` |
| `SuSearchResultsService` (snapshot and streaming API, `SuSearchSession`, `SuSearchSessionState`) | `core/common/SuSearchResultsService.h/.cpp`; provider in `plugins/searchservice/SuSearchResultsServiceImpl.*` |
| `SuSearchResultsModel` | `plugins/searchresultsview/SuSearchResultsModel.h/.cpp` |
| `SuSearchResultsView` | `plugins/searchresultsview/SuSearchResultsView.h/.cpp` |
| view type `gusu.SuSearchResultsView` | `plugins/contracts/SuSearchResultsTypes.h` |
| creator | `plugins/searchresultsview` (`gssearchresultsview`) |
| service provider | `plugins/searchservice` (`gssearchservice`) |
| bottom-folder anchor | `SuPerspective::folderOfViewType()` (`core/workbench`) |
| panel pre-created in the main and debug perspectives | `plugins/ide/cpp/{perspective,debugperspective}`, `plugins/ide/rust/{perspective,debugperspective}` |
| references request | `SuLanguageService::requestReferences()` / `referencesReady()`; `SuLspEditorSupport::findReferences()`; clangd provider in `plugins/languages/cpp/clangd` |
| Find References command | `SuEditorActionIds::FindReferences` = `gusu/Edit/references` (Shift+F12), handlers in `SuCppEditor` and `SuRustEditor` |
| background index | `gusu/lsp/clangd/backgroundIndex` (default on), `--background-index=1` |
| streaming session entry | `beginSearch` / `appendSearchMatches` / `endSearch` / `cancelSearch` on `SuSearchResultsService`; implementation in `plugins/searchservice/SuSearchResultsServiceImpl.*` |
| incremental model (`clearMatches`, `appendMatches`) | `plugins/searchresultsview/SuSearchResultsModel.*` |
| streaming view state, status line, Cancel | `plugins/searchresultsview/SuSearchResultsView.*` |
| language-neutral scanner/worker | `plugins/searchservice/SuFindInFilesEngine.h/.cpp` |
| per-window dialog/controller | `plugins/searchservice/SuFindInFilesDialog.*`, `SuFindInFilesController.*` |
| entry service | `core/contracts/SuFindInFilesService.h`; provider in `gssearchservice` |
| Find in Files command | `SuWindowActionIds::FindInFiles` = `gusu/Edit/findInFiles` (Ctrl+Shift+F), window-level handler in `SuWindow` |
| display path rule | `SuProjectManager::displayPathFor()` (used by Find References and Find in Files) |
| shared whole-word rule | `core/common/SuTextSearch.h` |
| rewrite engine | `SuSearchResultApplier` (`core/editor`), `SuTextEdit` / `applyTextEdits()` |
| reference filter | `SuReferenceFilter` (`core/lsp`) |

## 2. Scope and limitations

Search has two producers over one results surface: Find References from a language service and
Find in Files from a language-neutral scanner. Both render in the Search Results panel through
`SuSearchResultsService`.

- **One results surface.** Find References and Find in Files share the Search Results panel; no
  second results surface is offered. The panel does not publish the window selection topic.
- **Snapshot semantics.** A shown result is a point-in-time snapshot. Edits, renames and
  deletes do not refresh or prune its rows; re-running Find References or Search produces a
  fresh result. Results are not persisted: a restored layout starts with an empty panel.
- **Rewrite scope.** A rewrite edits only the matches of the shown result. There is no per-file
  selection, no preview beyond the result list and no cross-file undo. Rename is
  reference-based and does not special-case constructor/destructor names or override chains;
  the editor does not use `textDocument/rename`.
- **Find References.** The declaration is always included; there is no declaration toggle. Each
  editor support allows one references request in flight and sends no `$/cancelRequest`. A
  references answer is the server's snapshot: a background index that is building can
  make it partial, and no progress or caveat UI is shown.
- **Find in Files.** The dialog offers four scopes (Open projects, Enclosing project, Selected
  resources, Files opened in editors). It has no working set, per-project picker, closed-project
  scope, current-file/folder scope or editor-selection scope. It does not follow symbolic links and offers
  no hidden-file switch. Globs are gitignore-lite without negation, matching is single-line,
  files are decoded with the project path encoding rules (BOM first; undecodable and binary
  files are skipped), Replace has no per-file preview or cross-file undo, results do not
  refresh live, and there is no total-file
  progress. A pathological single regex match cannot be interrupted. Build output comes from the
  active build-service configuration; a project whose build service cannot answer relies on the
  editable exclude globs.
- **Background index.** The index lives under the project (`.cache/clangd/index`); gusu does
  not manage or relocate it. `gusu/lsp/clangd/backgroundIndex` is read when the clangd service
  starts, so a change (through the C/C++ clangd preferences page or the workspace INI) applies
  after the application restarts; there is no live restart action.

## 3. Search Results contract and ownership

### 3.1 Data

`core/common/SuSearchTypes.h`:

```cpp
/// One hit of a search, in the target document's coordinates.
struct SuSearchMatch
{
    QString path;        // absolute and clean, like SuLocation and SuProblem
    SuRange range;       // zero-based line/UTF-16 character, the language-server coordinates
    QString displayPath; // project-qualified path the panel shows; empty = show `path`
    QString lineText;    // the complete text of the hit's first line; empty = unknown
    QStringList captures; // regex captures, index 0 = the whole match; empty for a literal
};

/// One point-in-time result. Find References is one kind of search.
struct SuSearchResult
{
    QString title;   // the result title, e.g. "Found references: alpha" (translated by the producer)
    QList<SuSearchMatch> matches;
    SuSearchOptions options; // presentation/rewrite instructions
};
```

- **Coordinates.** `SuTextPosition`/`SuRange` live in the neutral
  `core/contracts/SuTextTypes.h`; `core/lsp/SuLanguageTypes.h` re-includes the header, so
  language consumers keep the same names. `SuSearchTypes.h` depends on `core/contracts` only,
  and Find in Files shares the same coordinate types. Coordinates are zero-based here;
  one-based only in navigation and row/tab labels.
- **Display path.** `displayPath` is a presentation hint, filled by the producer because only
  it knows the search scope: `<projectName>/<path inside the project>` for a file inside a
  project (for example `gusu/plugins/searchresultsview/SuSearchResultsModel.h`), the absolute
  path otherwise.
  The producer finds the project through the factual `SuProjectManager::containingProject()`
  query. An empty value means the panel shows the absolute path; the tooltip is always the
  absolute path.
- **Line text.** `lineText` is the complete text of the hit's first line, again producer
  supplied: Find References takes it from the open editor buffer first (so unsaved text is
  shown) and reads the file otherwise, bounded per line/file; Find in Files gets it from the
  scanned text. Empty means the row shows only `line:column`.
- **Snapshot and stream.** A snapshot result is immutable and has no revision: a new call
  replaces the previous content of that window. A streaming session has an opaque
  `SuSearchSession` id and a final `SuSearchEnd` (completed/cancelled/failed, skipped files,
  truncated). The match records are the same, so both producers share the panel.
- **No icon/kind/severity.** The producer puts everything it wants a reader to see into `title`;
  the panel does not interpret the search.

### 3.2 Service protocol

`core/common/SuSearchResultsService.h`:

```cpp
using SuSearchSession = quint64;                 // 0 = "no session"
using SuSearchCancelHandler = std::function<void()>;

/// Everything the panel of one window needs to render the shown result.
struct SuSearchSessionState
{
    SuSearchSession session;     // 0 = empty panel
    QString title;
    SuSearchOptions options;
    QList<SuSearchMatch> matches;
    bool searching;
    bool cancelling;
    SuSearchEnd end;
};

class GUSU_EXPORT SuSearchResultsService : public QObject, public SuService
{
    Q_OBJECT
public:
    // producer half
    virtual void showSearchResults(QWidget* origin, const SuSearchResult& result) = 0;
    virtual SuSearchSession beginSearch(QWidget* origin, const QString& title,
                                        const SuSearchOptions& options,
                                        SuSearchCancelHandler cancel) = 0;
    virtual void appendSearchMatches(SuSearchSession session,
                                     const QList<SuSearchMatch>& matches) = 0;
    virtual void endSearch(SuSearchSession session, const SuSearchEnd& end) = 0;
    virtual void cancelSearch(QWidget* origin) = 0;

    // consumer half
    virtual SuSearchSessionState sessionState(const QString& windowId) const = 0;
    virtual void clearResults(QWidget* origin) = 0;

signals:
    void searchResultsShown(const QString& windowId, SuSearchSession session);
    void searchingStarted(const QString& windowId, SuSearchSession session);
    void searchMatchesAppended(SuSearchSession session, const QList<SuSearchMatch>& matches);
    void searchCancelling(SuSearchSession session);
    void searchingEnded(SuSearchSession session, const SuSearchEnd& end);
    void searchCleared(const QString& windowId);
};
```

The contract is a QObject because it owns the shown session and notifies consumers.
The implementation derives it — therefore also `QObject` and `SuService` — and
`SuServices::add<SuSearchResultsService>()` registers it under the contract type. Producers call
the imperative half; `SuSearchResultsView` is a consumer that subscribes to the signals, pulls
`sessionState()` after a reset and appends subsequent batches. The implementation never calls a method
on the concrete view type: it keeps only a `QPointer<QcwView>` to reveal the panel and notice its
destruction (the documented D12 exception). The window key is `suSearchWindowId(window)`, which
is the window id and falls back to a stable per-window address key when the id is empty.

| Element | Decision |
|---|---|
| Data | `SuSearchResult` (snapshot: title + matches + rewrite options), `SuSearchMatch` (one hit), `SuSearchEnd` (final stream status: reason, skipped files, truncated, message), `SuSearchSessionState` (one window's shown session). `SuSearchSession` identifies one session |
| Inputs | `showSearchResults(origin, result)` replaces the window's content in one call; `result.options` carries the Rename/Replace rewrite intent and its field hints. `beginSearch(origin, title, options, cancel)` clears the panel, binds a session and returns its id (0 when no panel can be shown). `appendSearchMatches(session, batch)` applies one batch in order. `endSearch(session, end)` finishes it. `cancelSearch(origin)` asks the active producer to stop. `clearResults(origin)` forgets a finished result |
| Queries | `sessionState(windowId)` returns the whole shown session (title, options, matches, searching/cancelling, final status); a consumer re-reads it after `searchResultsShown()`/`searchingStarted()` and when a view is (re)attached. `SuSearchResultsView` also exposes `title()`, `matchCount()`, `fileCount()` and `isSearching()` for tests |
| Events | `searchResultsShown`/`searchingStarted` announce a new session (consumers re-read the state); `searchMatchesAppended` streams batches; `searchCancelling` and `searchingEnded` track a running stream; `searchCleared` drops a window's result. Every call and signal is synchronous on the GUI thread |
| Guarantees | GUI thread; one current session per window; batches apply in call order; no persistence; no automatic refresh. A stale session's append/end is ignored. A new session replaces the whole previous state, so no row of an older result survives |
| Identity | Snapshot and stream both get a `SuSearchSession` id, unique per process; a window has at most one current session. A new `beginSearch` or `showSearchResults` cancels the old producer first (last writer wins) |
| Scope | The service is process/workspace level; the shown content belongs to the requesting window (services-design §10: "search results: results are shown in the requesting window") |
| Discovery | `SuServices::get<SuSearchResultsService>()`; registered **Eager** by `gssearchservice` in `doRegisterContributions()`, like Build/Editor/Language. Eager because the producer reaches it synchronously from a command handler, `start()` is trivial and cannot fail, and a lazy registration would force `ensure<>()` into every caller |
| Errors | Origin without a window → `qWarning` and a no-op/0; view creator missing (broken deployment) → the service posts a warning notification; service absent → the caller notifies (§5.3); empty/invalid matches and unknown/stale sessions are ignored, never crash |

Registration follows the provider rule (D15): the provider plugin (`gssearchservice`) builds
`std::make_unique<SuSearchResultsServiceImpl>()` and calls
`SuServices::add<SuSearchResultsService>(...)`; nothing in core names the implementation.

**Plugin shape.** The search feature is two plugins: `gssearchservice`
(`SuSearchServiceProvider : QcwPlugin`) registers `SuSearchResultsService` and
`SuFindInFilesService` Eager and owns the Find in Files engine/dialog/controller;
`gssearchresultsview` (`SuSearchResultsViewCreator : QcwViewCreator`) owns the view type, the
view/model and the navigation/cancel wiring. The service implementation resolves the view
creator through `pluginManager` on each call (it never stores it) and manipulates only the
generic `QcwView`, so either plugin can be replaced independently.

### 3.3 Where each piece lives

| Piece | Location | Owner |
|---|---|---|
| `SuTextPosition`, `SuRange` | `core/contracts/SuTextTypes.h` | contract (header-only) |
| `SuSearchMatch`, `SuSearchResult` | `core/common/SuSearchTypes.h` | contract (header-only) |
| `SuSearchEnd`, `SuSearchSession` | `core/common/SuSearchTypes.h` / `SuSearchResultsService.h` | contract |
| `SuSearchResultsService` | `core/common/SuSearchResultsService.h` | QObject service contract |
| `SuFindInFilesService` | `core/contracts/SuFindInFilesService.h` | contract (pure interface, §8) |
| `SuSearchResultsModel` | `plugins/searchresultsview` | plugin-private; the view (one per window view) |
| `SuSearchResultsView : SuTreeView` | `plugins/searchresultsview` | plugin-private; created per window; owns its model and proxy |
| `SuSearchResultsServiceImpl` | `plugins/searchservice` (`gssearchservice`) | provider plugin, registered Eager |
| `SuSearchResultsViewCreator` | `plugins/searchresultsview` (`gssearchresultsview`) | view creator plugin (`QcwViewCreator`), single instance per window |
| view type `gusu.SuSearchResultsView` | `plugins/contracts/SuSearchResultsTypes.h` | persisted contract |
| command id `gusu/Edit/references` | `core/contracts/SuEditorActionIds.h` | contract |
| command id `gusu/Edit/findInFiles` | `core/contracts/SuWindowActionIds.h` | contract |
| `SuPerspective::folderOfViewType()` | `core/workbench` | helper for recovery placement, §3.4 |

**The panel is plugin-private.** `SuSearchResultsView` and `SuSearchResultsModel` live in
`plugins/searchresultsview` and are not part of the core public headers. Producers reach the
panel only through `SuSearchResultsService`, so no producer includes the view. Tests compile the
plugin sources directly, like the other view plugins.

**The service owns the session, the view owns only its model.** The view's model is per window,
an explicit exception to "the view creator owns the model" (AGENTS.md, `SuProblemsModel`): a
`QcwViewCreator` is one instance per process, while search results are per window. The service
keeps one `SuSearchSessionState` per window plus a `QPointer<QcwView>` and the producer's cancel
handler; that map is the documented D12 exception and is cleared by replacement, panel
destruction and `stop()`. The view is stateless with respect to the result: it subscribes to the
service in `postSetupUi()`, filters by `suSearchWindowId()`, re-reads `sessionState()` after a
reset and appends batches. Closing the panel destroys the view and clears the window's session,
so the next result starts from a clean state.

### 3.4 Panel lifecycle

- **Pre-created in the bottom folder.** The main and debug perspectives of both IDE products
  (`SuCppPerspective`, `SuCppDebugPerspective`, `SuRustPerspective`, `SuRustDebugPerspective`)
  create the view in `createInitialLayout()` next to Problems and Console
  (`SuNamedFolders::Bottom`), exactly like Problems. This is the placement decision: QCW
  restores views by type into the folders saved in the layout, but `SuPerspective::getFolder()`
  only knows the folders `createInitialLayout()` built, because the saved folder state carries
  no folder name (and `QcwPerspective::restoreState()` is not virtual). A service that inserted
  into a "named bottom folder" after a restart would not find one. Pre-creating makes placement
  and restore deterministic with no additional framework API. The cost is one empty
  `Search Results` tab in the bottom folder until the first search. The layout code tolerates a
  missing creator (it skips the `getOrCreateView()` result when it is null), so a deployment
  without `gssearchresultsview` builds its perspectives.
- **Recovery creation.** If the window has no results view (the user closed the tab, or a
  perspective that does not pre-create it), the first `showSearchResults`/`beginSearch` creates
  one through the creator and inserts it into, in order: the current `SuPerspective`'s named
  `Bottom` folder, the folder that shows the Problems view, the folder showing the Build
  Console, or `QcwWindow::sharedFolder()` as a logged last resort. The Problems and Build Console
  lookups use the `SuPerspective::folderOfViewType(QLatin1String)` helper, which walks
  `QcwWindow::allViews()` (floating and fast-view-parked folders included) and answers the
  `QcwTabFolder` whose parent chain holds a view of that type; `core/workbench` therefore needs
  no plugin-contract include and the plugin owns the view-type knowledge. A per-window search
  panel never silently disappears because its tab was closed.
- **Reuse and activation.** If the window already has an `SuSearchResultsView` (created earlier,
  restored or moved), the service reuses it and replaces its content; a window never gets a
  second results view. The service brings it forward through `QcwWindow::revealView()`, which
  switches to the owning perspective only when needed, restores a minimized/hidden folder,
  activates the folder and selects the tab. A search from any perspective therefore shows the
  existing panel instead of updating a hidden one.
- **Per-window singleton.** The creator declares `singleInstancePerWindow()`. The service uses
  `QcwWindow::viewOfType()` to find an existing panel and creates one only when there is none,
  so a window never gets a second results view. Closing the last tab deletes the view (QCW
  deletes a pane whose last holder removes it); the next result creates a fresh one through the
  recovery path.
- **Session restore.** The view type is a stable persisted contract, so a restored layout
  recreates the view through the creator (empty model). Results are not persisted; the panel
  shows the empty state until the next search. A view created while the service already holds a
  session for the window renders that session. `creatingArguments()` stays empty (no path, no
  query).
- **Plugin absent.** `SuServices::get<SuSearchResultsService>()` is null; the editor
  performs the language request but shows a warning notification instead of a panel (§5.3).
  No fallback widget is invented.

Window resolution follows D13: the origin widget (the editor view) is asked for
`QcwView::owningWindow()`; a non-view origin uses `origin->window()`; the active window is the
last resort. The origin is never cached, and no service call stores a `QWidget*`.

### 3.5 What the panel must not do

- It does not publish the window selection topic, so it cannot make the Outline or an editor
  chase a result row.
- It does not ask a language service or a clangd session; it only shows what a producer pushed.
- It does not know editor classes. Navigation is one signal, wired to
  `SuEditorService::openFileRange()` in `SuSearchResultsViewCreator::doCreate()` (the Problems
  pattern), so the panel class stays free of `SuEditorService`.
- It does not edit files. A Rename/Replace result only shows the rewrite row and emits
  `applyRequested(text)`; the creator applies it through `SuSearchResultApplier`, which owns the
  buffer/disk transaction. The panel stays free of `SuDocument` and `SuEditor`.
- It does not refresh itself when documents change: results are a snapshot; re-running the
  command is the refresh.

## 4. Results view behavior

`SuSearchResultsView : SuTreeView` with `SuSearchResultsModel : QcwTreeModel` and a plain
`QcwTreeProxyModel` (the inherited literal filter bar). The creator calls
`setupUi(source, proxy, false, true, false)`: the filter bar starts hidden, the tree is not
sortable and the header is hidden, so the model order is presented as-is.

| Aspect | Decision |
|---|---|
| Grouping | `SuSearchResultsModel` keeps one parent row per file, in the order the file's first match appears in `matches` |
| Ordering | `SuSearchResultsModel` sorts within a file by `(line, character)`; the producer's order is preserved across files in the model |
| Deduplication | Matches with the same `(path, line, character)` collapse to the first one (a template declaration/definition pair can produce two identical locations) |
| Parent label | `<displayPath> (N)`, N = matches of that file after dedupe; the producer's project-qualified path, or the absolute path when it supplied none. Tooltip is always the absolute path, so the shortened label loses nothing. |
| Child label | `line:col` (1-based) followed by the complete source line; the hit is painted with the theme highlight by `SuSearchResultsItemDelegate`. Without line text the row shows only `line:col`. Tooltip is the full line (or the path when there is none). Long lines keep the match visible: the head is elided from the left and the tail from the right; selected rows underline the match instead of painting a background over the selection. |
| Columns | One column and a hidden header. The filter bar matches the combined location + line text. |
| Counts | `matchCount()` = distinct matches; the parent number is per file; the file count comes from the group rows |
| Tab/window title | Always "Search Results", before and after every result. The title is persisted in the saved layout, so it must not describe a result the restored (empty) panel does not hold; the result's own title lives in the status line. |
| Status line | One line above the filter bar. A snapshot shows `<title>, N result(s) in M file(s)` (for example `Found references: alpha, 5 result(s) in 4 file(s)`), `<title>, no results` when empty, counts alone for a title-less result, and `No results.` before the first result. A stream shows `<title>, searching...`, `<title>, searching... N result(s) in M file(s)`, `<title>, cancelling...`, then a final `<title>, N result(s) in M file(s)` with optional `, K file(s) skipped` and `, stopped at the match limit`; cancelled and failed states name themselves. |
| Top-right toolbar | `QcwView::topRightToolBar()` carries Expand All and Collapse All (`SuTreeView` actions), Clear All Results (`searchResultsClear`, `clear-all` icon; enabled only when not searching and the tree has matches) and the Cancel action. Cancel is visible and enabled only while a stream is active, disabled after `searchCancelling` and hidden again by `searchingEnded` or a new result reset. |
| Expansion | Groups expand after each result. A user's collapse is not preserved across results (the same behavior as the Outline rebuild policy) |
| Sorting | Disabled. The proxy preserves the model order above instead of sorting groups and rows by display text; the hidden header offers no user sort control |
| Filter bar | Hidden at start; the Show Filter Bar action reveals it. The inherited substring filter narrows by group label/child text |
| Rewrite row | The summary and rewrite controls share `searchResultsSummaryLayout`. On a wide panel the `QLineEdit` + icon-only Apply button sit immediately after the summary on the same row, with a spacer filling the rest of the width (so the controls are discoverable, not pinned to the far right); when the available width is too small for the summary plus controls (plus 80 px of breathing room), the box stacks them. There is no text label: the field's placeholder carries the intent (`New name` / `Replacement text`). The button is icon-only (`rename` / `replace-all`) with a tooltip and accessible name. Shown only for a result whose `SuSearchOptions::transform` is Rename or Replace; the field starts with `subject`. The button is disabled while a stream runs, after a successful apply, without matches, or when the value is not actionable (Rename: empty/same as the subject/invalid for `valuePattern`; Replace: an untouched empty field — an explicitly cleared field is the delete case). Enter and Apply emit `applyRequested(text)`; the creator applies it and calls `setTransformResult(summary, applied)` to show the outcome and disable a successful row. The producer's pattern and the model's `allMatches()` are the only inputs; the panel does not read files. |
| Navigation | Double-click or Enter on a **child** row emits `matchActivated(path, startLine, startColumn, endLine, endColumn, matchedText)` with 1-based values (the Problems convention); group rows do nothing. `matchedText` is the hit text from the snapshot line. The creator calls `SuEditorService::openFileRange()`, which selects the hit, centers its line, and re-anchors on `matchedText` when the file was edited after the search (the recorded columns can point into the middle of the hit); a missing editor service makes the row inert |
| Empty state | No rows; status `<title>, no results` (or `No results.` for a title-less result) |
| Snapshot | Replacing the result rebuilds the tree; paths that moved or disappeared are shown as they were at request time |
| Reveal | The service brings the panel forward through `QcwWindow::revealView()` (QCW; see `docs/view-reveal-design.md` and `../thirdparty/qcw/docs/qcw-view-reveal-design.md`): it switches to the panel's perspective only when needed, restores a minimized/hidden folder, activates the folder and selects the tab. A panel the user closed is recreated by the service (not by reveal), then revealed. The reveal does not move keyboard focus; a rewrite result focuses its own field afterwards |

`SuSearchResultsModel` exposes `setMatches(const QList<SuSearchMatch>&)`, `matchCount()`,
`fileCount()`, `matchAt(index, SuSearchMatch*)`, `allMatches()` (the applied edit set) and
`isGroup(index)` (a group has children; a
match row does not). It answers `PathRole`, `LineRole`/`CharacterRole` (zero-based),
`LineTextRole`, and `MatchStartRole`/`MatchLengthRole` (the highlight offsets inside the line,
clamped) for the view's delegate. Grouping, sorting, dedupe and the fallback label live in the
model because they are presentation (services-design P4), not in the service.

**Chrome ownership.** `SuTreeView::setupUi()` builds the tree and the filter bar; the view's
`postSetupUi()` hides the header (`internalView()->setHeaderHidden(true)`) and inserts the
status label into the view's layout. The view applies the service's `SuSearchSessionState` after
`searchResultsShown()`/`searchingStarted()` and on a (re)show: it replaces the model, the status
line and the rewrite row, and `syncTitle()` keeps `windowTitle` and — because QCW does not make
tab text follow `windowTitle` — the tab text of every folder that shows the view
(`allPerspectives()` → `folderContainer()->folders()` / `floatingFolders()`, `indexOf(view) >= 0`,
then `setTabText()`) constant at "Search Results". Updating every tab rather than only the parent
widget's folder matters because the panel is pre-created in the main and debug perspectives of
both IDE products and can be shown by more than one folder. The service creates the tab before
it announces a session and reveals it immediately after, so the update lands on an existing
tab; a restored empty view keeps the creator's default title.

**Editor annotations.** The view creator republishes the shown matches of the current editor on
the window topic `win/gusu/search/matches` (absolute path plus 1-based ranges), so the editor
paints them under its own decoration owner; an empty result or Clear republishes an empty range
list. The panel never asks the editor to chase a row.

## 5. Find References

### 5.1 Language service contract

```cpp
/// Requests the references for @p position. Returns 0 when the request cannot be scheduled.
virtual quint64 requestReferences(const QString& path, const SuTextPosition& position,
                                  bool includeDeclaration) = 0;

/// The references answer for @p token; empty when nothing was found.
void referencesReady(quint64 token, const QList<SuLocation>& locations);
```

`includeDeclaration` travels as `context.includeDeclaration` in `textDocument/references`; the
answer reuses `SuLspConversions::locationsFromJson()`, which handles a `Location` array,
`LocationLink`, single objects and `null`.

**Declaration policy:** `true`, always. Users expect the declaration/definition in the list;
the panel's count includes it, and dedupe removes a declaration that is also a definition hit.
There is no include-declaration toggle.

### 5.2 Request path and clangd

`SuLspSessionService::requestReferences()` builds `textDocument` + `position` +
`context.includeDeclaration`, requires an open document (returns 0 otherwise), flushes pending
document changes and opens the file's header/source companion for the query when there is one:
a `textDocument/documentSymbol` request acts as a prewarm barrier so clangd has the companion's
AST before answering. The answer is routed through the same pending map, token counter and
`requestFailed` path as the other `textDocument/*` requests and emitted as `referencesReady()`
through `SuLspConversions::locationsFromJson()`. While closed-file refresh barriers after a
rewrite are in flight, a references request waits for them before it is sent.

`SuClangdService` overrides `refreshesClosedFilesOnDisk()` so the shared service reopens changed
closed files after a rewrite; see §8.7.

### 5.3 Editor flow

`SuLspEditorSupport` provides `findReferences()` (plus `findReferencesAt(int position)` for
tests):

1. Guard: synchronizing, service present, document path matches the synchronized path, viewer
   present. Otherwise no-op.
2. If a references request is already pending for this support, ignore the new invocation
   (one in flight; no `$/cancelRequest` is sent).
3. Read the label from the cursor: `QTextCursor::WordUnderCursor` selected text, trimmed; it may
   be empty (the request runs, the title is then `Found references`).
4. `token = service->requestReferences(path, textPosition(document, cursor), true)`.
5. `token == 0` (session not ready) → information notification "The language server is not ready
   yet."; the panel is left untouched.
6. `referencesReady(token, locations)` → drop unless the token matches and the path matches the
   support's path; drop every location whose file does not exist on disk and has no open
   editor (clangd's index can lag behind a rename/delete); drop every location inside an open
   project's build output (`SuReferenceFilter`, `core/lsp`): the index also answers with
   generated sources, and a Qt project has one `moc_*.cpp` per class in its build directory.
   Those directories are every configuration of every open project, derived from the build
   service instead of configured, and the dropped count is appended to the title
   ("Found references: x (3 in build output hidden)") so nothing disappears silently. Rename
   uses this same request path, so it does not rewrite generated files. Build
   `SuSearchResult { title, matches, options }` with `title = tr("Found references: %1")` (or
   `tr("Found references")`) using the identifier at the cursor. When
   `QTextCursor::WordUnderCursor` only selects punctuation (`(`, `)`, `*`, ...), step left over
   it to the nearest identifier so the title reads `Found references: sourceModel`, not
   `Found references: ()`; then one `SuSearchMatch` per location (`path`, `range`, the
   project-qualified `displayPath`, and the match line as `lineText`).
7. Find `SuServices::get<SuSearchResultsService>()`; null → warning notification "The search
   results view is not available."; otherwise
   `showSearchResults(origin, result)`, where `origin` is the support's parent widget (the
   editor view, as `navigateTo()` already does) or the viewer's input widget in a headless test.
8. `requestFailed`, `documentClosed()`, a path change or a service detach invalidate the
   references token with the existing `cancelRequests()` path.

Cases the flow must cover:

| Case | Behavior |
|---|---|
| Service absent (plugin missing) | warning notification, no panel, no crash |
| Token 0 (session not ready) | information notification, previous panel content unchanged |
| Request failed | token dropped; no result, no panel change |
| Empty answer | panel shows the empty state (`<title>, no results`) |
| Stale answer after close/rename/detach | dropped by token/path check |
| Cursor on whitespace | request runs with the bare title; the answer is usually empty |
| Second invocation while pending | ignored (single in flight) |

### 5.4 Command and UI

- `SuEditorActionIds::FindReferences = "gusu/Edit/references"` ("Find &References"),
  default shortcut **Shift+F12**, registered by `SuWindow::registerEditorCommands()` (same place
  as definition/completion). The contribution goes to the Edit menu in the same `navigation`
  group as Go to Definition and sets `after = gusu/Edit/definition`, so the two stay adjacent
  and no extra separator appears between them.
- The handler comes from the C++ and Rust editors' `commandHandlers()` and calls
  `mSupport->findReferences()`; enablement mirrors Go to Definition (service available and
  synchronizing).
- The command is also in the editor context menu, next to Go to Definition.
- The command is generic (metadata in `SuWindow`, handler in the current view); each language
  editor supplies its own handler.

## 6. Background index policy

Cross-file references need clangd's background index.

- **Default on.** `gusu/lsp/clangd/backgroundIndex` (QcwSettings, default `true`); the session
  arguments append `--background-index=1` when on and `--background-index=0` when off. The
  other fixed arguments stay (`--clang-tidy=0 --log=error --header-insertion=never`), as does
  `--compile-commands-dir` when discovery found a database, the fallback style and the extra
  arguments.
- **Why on by default:** with the index off, clangd answers references only from files it has
  parsed (open documents and the headers they include), so cross-file references look broken on
  the first try. The setting is documented as "cross-file Find References needs the background
  index"; a user who dislikes the index cost can turn the key off.
- **When the setting is read:** `SuClangdSettings::load()` runs once when the clangd service
  starts (`SuClangdService::prepare()`), and the session arguments read the cached value. A change therefore
  takes effect after the application restarts; no settings topic, `stopAll()`, or restart action
  is part of the language-service contract. This is the same rule
  `gusu/lsp/clangd/executable` and `extraArguments` follow.
- **Settings UI.** The C/C++ clangd preferences page edits the checkbox together with the
  executable, extra arguments and fallback style. The value is read when the clangd service
  starts, so a running application keeps the previous arguments until it restarts.
- **Index location:** clangd's default cache under the project (`<project>/.cache/clangd/index`).
  gusu does not manage or relocate it. Find in Files always ignores `.cache`, `.git`, `.gusu`
  and build output rather than searching the index.
- **Index building:** the first references query can therefore be partial. Results are a
  documented snapshot and are not refreshed automatically; re-running Find References after
  indexing finishes returns the complete list. No progress UI or caveat banner is shown;
  `SuLanguageService::statusText()` is the place for provider status.
- **Index off:** references cover open/parsed files only, and the panel presents exactly what
  the server answered (no synthetic warning). The setting description states the limitation.

## 7. Test coverage

| Test | What it pins |
|---|---|
| `gusu_search_results_model_test` (core) | grouping and first-seen file order, per-file sort, dedupe, counts, project-qualified labels with the absolute-path fallback, line text/display path, match offsets, one-column data, empty result; `clearMatches`/multi-batch `appendMatches`, group order, sorted insertion, cross-batch dedupe/enrichment, counts/labels, no reset on append |
| `gusu_search_results_view_test` (core) | constant window/tab title, result title and counts in the status line, hidden header, group/match rows, `matchActivated` start and end coordinates (1-based), replace semantics, empty result; searching/cancelling/final status strings, top-right toolbar (Expand All/Collapse All + Cancel action), Cancel signal/enabled/visible states, skipped/truncated suffix, new-group expansion and user-collapse preservation |
| `gusu_search_result_applier_test` | closed-file replacement via `SuDocument`, expected-text safety, BOM/CRLF preservation, deletion, missing-file counting, regex and backslash capture expansion, literal replacement, atomic abort on a stale or missing file |
| `gusu_search_plugin_test` (plugin) | `gssearchservice` registers a Ready `SuSearchResultsService`/`SuFindInFilesService` and `gssearchresultsview` registers `gusu.SuSearchResultsView`; the creator connects `matchActivated` to the editor service and republishes current-editor matches; two results into one window reuse a single view; a real `SuCppPerspective` layout (the other view plugins loaded through the test plugin directories) puts the panel in `Bottom`; streaming sessions, stale batch/end, cancel callback, snapshot replacing a stream, panel destruction cancel; one dialog per window; command enablement with a real project; end-to-end dialog search; scope radios and fallback to open editors; Replace enabled after a search and open-buffer replacement through the dialog; regex/caps/history controls; build-directory exclusion through a fake build service; a panel recreated while its session lives renders the service's state |
| `gusu_lsp_editor_support_test` | fake language service: one in-flight request, `includeDeclaration=true`, word label, `referencesReady` delivered to a registered fake results service with the editor widget as origin, stale answer and late failure dropped, build-output hits dropped and counted, punctuation caret names the identifier; Rename uses the references request with the Rename transform and sends no rename request |
| `gusu_lsp_client_integration_test` + fake server | `textDocument/references` params, `includeDeclaration`, Location array, `null`, empty array, error response, stale token after close |
| `gusu_clangd_integration_test` | real clangd: references for a symbol defined in `main.cpp` and used in `other.cpp`, both open (skip 77 without clangd) |
| `gusu_window_new_menu_test` | `gusu/Edit/references` and `gusu/Edit/findInFiles` commands and Edit-menu contributions, Shift+F12 and Ctrl+Shift+F, adjacency to Go to Definition, disabled without the service/project |
| `gusu_lsp_conversions_test` | `locationsFromJson` for a Location array, LocationLink, a single object and bare `null` |
| `gusu_contracts_test` | command id follows the naming convention |
| `gusu_find_in_files_engine_test` | scanner: literal/case/whole-word, include/exclude globs, fixed ignores, BOM/CRLF, binary/invalid-UTF-8/oversize skips, buffer overrides (including an unsaved file), deterministic root handling, batch/cap, cancellation, invalid pattern/glob; the literal byte prefilter does not hide ASCII matches in non-ASCII files (including Unicode case-fold matches); regex matching/captures/zero-length/invalid-pattern, excluded build directory, parallel roots |
| `gusu_project_manager_test` | `displayPathFor()` project-qualified/absolute fallback used by both producers; `selectedPaths()` multi-row selection |
| `gusu_document_test` / `gusu_editor_test` | `applyTextEdits()` expected-text refusal, one-undo grouping, dirty state, save |

## 8. Find in Files

Find in Files uses the same panel and service as Find References. A Find in Files search is a
streaming session; `showSearchResults()` is the one-call snapshot entry.

### 8.1 Entry and ownership

- **Command.** `SuWindowActionIds::FindInFiles` = `gusu/Edit/findInFiles`, default shortcut
  **Ctrl+Shift+F**, registered by `SuWindow` as a **window-level** command (not a view handler).
  It sits in the Edit menu's `navigation` group after Find References.
- **Enablement.** The command is enabled when `SuServices::get<SuFindInFilesService>()`
  exists and there is at least one open project **or at least one open editor**. `SuWindow`
  listens to `projectAdded`, `projectRemoved`, `projectOpened` and `projectClosed` and calls the
  handler's `notifyStateChanged()`. An open editor keeps the command available after its
  project is closed, because the "Files opened in editors" scope can search it.
- **Entry contract.** `core/contracts/SuFindInFilesService.h`:

  ```cpp
  class GUSU_EXPORT SuFindInFilesService
  {
  public:
      virtual ~SuFindInFilesService() = default;
      virtual void showFindInFilesDialog(QWidget* origin) = 0;
  };
  ```

  The provider (`SuFindInFilesServiceImpl`, in `gssearchservice`) resolves the origin's window, finds an
  existing `SuFindInFilesDialog` through `window->findChild<>()`, and creates one parented to the
  window when there is none. It caches no window and no dialog pointer. `gssearchservice` registers the
  service **Eager** next to `SuSearchResultsService`; `SuWindow` never includes the dialog.
- **Dialog.** One modeless dialog per window (`WA_DeleteOnClose`). It owns the query fields, the
  last-query persistence and one `SuFindInFilesController`. Fields: search text with a History
  menu, files to include/exclude, Match case, Whole words, Regular expression, max results, max
  file size, the four scope choices, a scope summary label, a status line, and Search /
  Replace / Cancel / Close. **Search** shows a plain result; **Replace** runs the same query
  with the panel's replacement row. Both are enabled while no search runs and the selected
  scope has files. Cancel asks the controller to stop; closing the dialog cancels its running
  search (the controller destructor joins the worker).
- **Persistence.** QcwSettings keys under `gusu/search/findInFiles/`: `query`,
  `caseSensitive`, `wholeWords`, `regex`, `include`, `exclude`, `scope`,
  `maxMatches`, `maxFileSizeMiB` and `history` (a JSON array of the last ten searches). They are
  workspace-level like the other editor/search settings; the next dialog open restores them.
- **No-scope defense.** The service refuses to open a dialog when there is neither an open
  project nor an open editor, and the dialog refuses to start a query when the selected scope
  has no files. A persisted scope that is unavailable falls back to the first available scope.

### 8.2 Scope

The dialog offers four classic IDE-style scopes and remembers the last one (`scope`):

- **Open projects** (the equivalent of the reference IDE's Workspace): every **opened** project root,
  deduplicated and with nested roots dropped. Closed projects and the workspace configuration
  directory are never searched. A root that disappeared since the snapshot is skipped.
- **Enclosing project**: the project of the file shown by the window's current editor, through
  `SuProjectManager::containingProject()`. If the current view is not an editor or the file is
  outside every project, the scope has no files and Search is disabled.
- **Selected resources**: the rows selected in the window's Project view
  (`SuProjectView::selectedPaths()`); selected directories become roots and selected files
  become exact `files` entries. The selection is snapshotted at Search time.
- **Files opened in editors**: every file open in an editor
  (`SuEditorService::openEditors()`), again as exact `files`. Modified buffers are searched from
  the controller's in-memory snapshot. A file with no path is not searchable.

Find in Files has no working-set selector: gusu has no working-set concept, and Selected
resources covers the per-project-tree case. A project removed or opened while a search runs does
not change that search; the next Search snapshots again.
- **Unsaved buffers.** The controller snapshots every modified open editor
  (`SuEditorService::openEditors()` + `SuEditor::isModified()/text()`) into
  `SuFindInFilesQuery::bufferOverrides` on the GUI thread before starting the worker. It covers
  all open editors because a scope may be an exact file list rather than project roots. An
  overridden path is searched from memory instead of the stale disk file; an unsaved file that
  has a path but no disk file is included too. A buffer without a path is not searchable. The
  text is a snapshot: subsequent edits do not re-run or refresh the result.
- **Fixed ignores.** `.git/`, `.cache/` and `.gusu/` directories are always skipped. The dialog
  prefills the editable exclude field with `build/, out/, cmake-build-*/, CMakeFiles/`. In
  addition, at Search time the dialog asks the build service for each open project's active
  `buildDirectory` (`SuBuildService::requestForProject(..., SuBuildAction::Build)`) and passes
  those absolute directories as `SuFindInFilesQuery::excludedDirectories`; the scanner prunes
  them and never scans an exact file inside one. A project whose build service cannot answer
  relies on the editable exclude globs.
- **Files.** Hidden files are not skipped wholesale; only the fixed/config globs decide. Symbolic
  links are not followed (neither directories nor files), which keeps the traversal loop-free.
- **Display paths.** The controller fills `SuSearchMatch::displayPath` on the GUI thread through
  `SuProjectManager::displayPathFor()` (`<projectName>/<relative path>`, absolute fallback), so
  the worker never touches the project manager. Find References uses the same helper.

### 8.3 Execution pipeline

```text
SuFindInFilesDialog
    │ query + title
    ▼
SuFindInFilesController (GUI thread)
    │ beginSearch() on SuSearchResultsService
    │ queue query to the worker
    ▼
SuFindInFilesEngine (dedicated QThread) ── SuFindInFilesScanner (pure)
    │ batchReady(QList<SuSearchMatch>) [queued]
    │ finished(SuFindInFilesFinish)   [queued]
    ▼
SuFindInFilesController
    │ fill displayPath, appendSearchMatches()/endSearch()
    ▼
SuSearchResultsService → SuSearchResultsView → SuSearchResultsModel
```

- The scanner is language-neutral: no `SuLanguageService`, clangd, editor or project access. It
  walks the roots with sorted directory entries, prunes fixed/excluded directories, applies
  include/exclude globs to files, and emits matches from the worker thread. The engine splits
  independent roots (and exact-file chunks outside the roots) across worker-pool tasks, using a
  worker count of at most four by default (or `workerThreads` when a caller sets it); a shared
  atomic budget enforces the match cap/skipped count and cancellation. Batches from parallel
  units arrive in completion order, so file-group order can vary between runs.
- `SuFindInFilesQuery` carries the pattern, options, `roots`, exact `files` (selected resources
  / open editors), globs, buffer overrides and the tuning fields (`maxFileBytes`, `maxMatches`,
  `batchSize`, `batchIntervalMs`). The scanner traverses the roots, then scans the exact files
  that were not visited already; exact files outside every root go through the same
  encoding/binary/size checks (their glob matching falls back to the basename).
- Batches flush at **200 matches or 100 ms**, whichever comes first, and at the end of the
  scan, before a cancellation is reported and before a truncated result. This keeps the GUI
  update count bounded while the result is visibly streaming.
- The match cap defaults to **20,000** and the per-file cap to **8 MiB**, both editable in the
  dialog and persisted (`maxMatches`, `maxFileSizeMiB`). Reaching the match cap stops the scan
  and sets `truncated`; a skipped file is counted in `SuSearchEnd::skippedFiles` (binary, too
  large, unreadable, or undecodable in its effective encoding).
- The controller fills `displayPath` for each batch and calls `appendSearchMatches()`; on
  `finished` it calls `endSearch()` and the dialog reports the final state.
- The worker thread is created once per dialog/controller and reused. The controller destructor
  requests cancel, quits and waits for the thread, then closes its session if it is open.

### 8.4 File rules and encoding

- **Traversal.** Sorted directory entries; files are processed before descending into
  subdirectories; visited directories/files are tracked so overlapping roots cannot duplicate a
  file. Symbolic links are skipped (`QDir::NoSymLinks`).
- **Reading.** A file larger than `maxFileBytes` is skipped without being read. The controller
  snapshots the workspace/project encoding rules and passes a pure resolver in the query
  (`encodingForPath`); scanner threads never read QSettings or the project manager. Files are
  decoded with `SuTextEncoding::decode()` using that resolver's fallback, so project path
  rules, the project encoding, the workspace default, BOMs and legacy codecs apply as in the
  editor. A NUL byte in the first 8 KiB marks the file binary unless its BOM or fallback
  declares UTF-16/UTF-32. A literal query is pre-checked against the raw UTF-8 bytes before
  decoding only when the effective encoding is UTF-8, so UTF-8 files that do not contain it
  skip the decode and line split; the raw-byte check is conservative for case-insensitive
  ASCII patterns (a file with bytes above `0x7F` takes the decoding path because a non-ASCII
  code point such as the Kelvin sign can case-fold to an ASCII letter). Regex queries and
  non-UTF-8 files always decode; a decode error skips and counts the file.
- **BOM/line endings.** A BOM (UTF-8, UTF-16 or UTF-32) is stripped before offsets are computed.
  Lines are split on `\n`; a trailing `\r` is removed from `lineText`. The line number and the
  UTF-16 character offsets are therefore the editor's zero-based coordinates.
- **Match range.** Single-line hits only: `range.end.line == range.start.line`,
  `range.end.character == start + pattern.size()`. `lineText` is the complete line without its
  terminator. The model/view add one for display and navigation.
- **Globs.** Include/exclude are comma- or newline-separated. Supported syntax is gitignore-lite:
  `*` (not across `/`), `?` (one non-`/` character), `**` (across `/`), a leading `/` anchors to
  the project root, a trailing `/` matches directories only, and a pattern without `/` matches
  the basename at any depth. There is no negation. A pattern that becomes empty after that
  normalization is rejected and the session ends `Failed` (the dialog reports it). The default
  include is empty (all files); the default exclude is described in §8.2.

### 8.5 Streaming, sessions and cancellation

- `beginSearch(origin, title, options, cancel)` returns a nonzero `SuSearchSession` and clears
  the panel into the searching state (`options` is None for a plain search and Replace for the
  panel's replacement row). If the panel cannot be created/found it returns 0; the controller
  does not start the worker and reports the failure instead. The service stores the session in
  `SuSearchSessionState` and emits `searchingStarted`; the panel pulls that state and renders it.
- A results view has **at most one active session**. `beginSearch` or `showSearchResults` cancels
  the view's previous session (the producer's cancel handler runs; its subsequent appends/end are
  ignored). This also means Find References can replace a running Find in Files and vice versa.
- The producer reports exactly one `endSearch` per session, including after a cancel
  (`Reason::Cancelled`). `appendSearchMatches`/`endSearch` for an unknown or ended session are
  no-ops, so a stale worker cannot corrupt a newer result.
- `cancelSearch(origin)` resolves the origin's window, looks up its active session, marks the
  session "cancelling" and invokes the producer callback once. The producer stops its engine and
  ends the session; when the producer registered no callback, the service ends the session as
  `Cancelled` itself.
- Cancellation is cooperative: the scanner checks the engine's atomic flag per file, every 64
  lines, every 64 matches and after each batch flush. A batch found before cancellation is
  flushed and shown.
- The panel's Cancel button emits `cancelRequested`, which the view creator forwards to
  `cancelSearch(view)`. Closing the results panel or its window destroys the view; the service's
  `destroyed` connection cancels the producer and clears the session. `stop()` cancels every
  active session. Closing the Find in Files dialog cancels the controller's search and joins the
  worker.
- Results are not persisted: a restored layout shows an empty Search Results panel until the
  next query. The service keeps the session only in memory; closing the panel clears it.

### 8.6 Matching options

- **Default:** literal substring, case-insensitive, whole-word off, regular expression off.
  This matches the console find bar.
- **Match case** maps to `Qt::CaseSensitive`/`Qt::CaseInsensitive` for a literal
  (`QString::indexOf`) and to `QRegularExpression::NoPatternOption`/`CaseInsensitiveOption` for
  a regex.
- **Whole words** uses `SuTextSearch::isWholeWord()`: a match must not be adjacent to a letter,
  digit or underscore; line edges are boundaries. `core/common/SuTextSearch.h` is shared by
  `SuFindController` and the scanner so the two cannot drift. For a regex it is applied to the
  captured range.
- **Regular expressions** are single-line by design: each `lineText` is matched with
  `QRegularExpression::match()` and `capturedStart()/capturedLength()`; a match cannot span the
  newline. The dialog validates the pattern before starting and reports
  `Invalid regular expression: <reason>` inline. The engine compiles it once per scan and
  returns `Failed` if an invalid pattern reaches it. **Zero-length matches are skipped** and the
  cursor advances one character, so `^`, `$` or `a*` cannot loop forever. `SuSearchMatch::captures`
  carries the captured texts for Replace; the full match is capture 0.
- A pathological regex can make one `QRegularExpression::match()` slow; cancellation is
  checked between matches, not inside a single match. The scan runs on a worker, so the window
  stays responsive even when one match is expensive.
- The result title is `Find in Files: <pattern>` (long patterns elided); the tab/window title
  stays the constant "Search Results".

### 8.7 Rename and Replace from the results panel

Rename and Find in Files Replace are the same operation over a result snapshot: every match
range is rewritten. The panel shows the rewrite row (§4) when the result's `SuSearchOptions`
carries Rename or Replace; `applyRequested(text)` goes to the view creator, which calls
`SuSearchResultApplier::apply(view->matches(), text, atomic)`.

- **Producers.** `SuLspEditorSupport::renameSymbol()` (F2) asks for references with
  `SuSearchOptions{transform=Rename, subject=<word under the cursor>, valuePattern=<identifier
  rule>}` and shows them in the panel; no `textDocument/rename` request is sent. The Find in
  Files dialog's **Search** starts a plain result; **Replace** starts the same query with
  `transform=Replace` and `regex=query.regex`.
- **Atomic vs best effort.** Rename is atomic: `SuSearchResultApplier` validates every file and
  every occurrence first, and a stale, unreadable or read-only file aborts the whole operation
  with nothing written. Replace is best effort: stale matches and unreadable files are skipped
  and reported.
- **Expected text and stale ranges.** `SuTextEdit` (`core/contracts/SuTextTypes.h`) carries a
  half-open `range`, the text the search saw (`expected`, taken from the complete `lineText`)
  and the replacement. A range whose current text differs is refused; the result is a snapshot
  and is not refreshed automatically.
- **Regex captures.** A regex match stores its captured texts in `SuSearchMatch::captures`.
  Replace expands `$0`/`$1`/`${12}` and `\1` in the replacement, `$$` as a literal dollar and
  `\\` as a literal backslash. A literal search has no captures, so its replacement is used
  verbatim (a `$1` stays `$1`).
- **Open editors.** `SuEditor::applyTextEdits()` delegates to `SuDocument::applyTextEdits()`;
  all edits for one editor are applied right-to-left in one `QTextCursor` edit block, so one
  undo restores them. The edited tab is then saved: the disk must match the new symbols before
  a language server parses closed files that include it. A failed save leaves the tab dirty
  and is reported.
- **Closed files.** Each one is loaded into a temporary `SuDocument`, edited and saved, which
  preserves the BOM and the LF/CRLF convention. In atomic mode the applier writes closed files
  first and keeps their original bytes: a failed write restores every file already written and
  aborts before any buffer changes.
- **Language-server index invalidation.** A closed file has no open editor, so no
  `didChange`/`didSave` reaches its language server. After the closed-file writes succeed,
  `SuSearchResultApplier` reports their paths to every ready `SuLanguageService`; the shared
  LSP service sends `workspace/didChangeWatchedFiles` (type 2), but clangd 23's
  `ClangdServer::onFileEvent` is a no-op. The clangd provider therefore opts into
  `refreshesClosedFilesOnDisk()`: the service reopens each changed closed file with its current
  text, uses a `documentSymbol` request as the parse barrier, closes it again, and delays a
  pending Find References answer until those barriers finish.
- **Aftermath.** The row is disabled after a successful apply (the snapshot's text is gone) and
  the outcome (`Changed N occurrence(s) in M file(s)` or the abort reason) is shown next to the
  field and, for failures, posted as a warning notification. The list is not re-run
  automatically; press Find References / Search again for a fresh snapshot.
- **Limits.** No per-file selection, no preview beyond the result list, no cross-file undo. The
  reference-based rename does not special-case constructor/destructor names or override chains;
  `textDocument/rename` is in the language-service contract but the editor does not use it.

### 8.8 Model and view behavior while streaming

- `SuSearchResultsModel::clearMatches()` empties the tree; `appendMatches()` merges a batch
  without `beginResetModel()`:
  - new files append as new group rows in first-seen order; existing groups keep their order;
  - within a group, rows stay sorted by `(line, character, endLine, endCharacter)`;
  - a duplicate start `(path, line, character)` is dropped; an empty `lineText`/`displayPath`
    on the kept row may be filled by the duplicate;
  - group labels/counts update once per affected group; only inserted row ranges and changed
    rows are announced.
- `SuSearchResultsView` consumes `searchResultsShown`/`searchingStarted` by re-reading the
  window's `SuSearchSessionState` (a stream start clears the tree and shows the Cancel action);
  `searchMatchesAppended` expands only groups this stream has not shown yet, so a group the
  reader collapses stays collapsed while subsequent batches arrive; `searchCancelling` disables
  Cancel; `searchingEnded` hides it and writes the final status. A snapshot reset keeps
  `expandAll()`.
- Navigation, filtering, the delegate highlight, the constant tab title and the no-selection-
  topic rule follow §4. A row can be activated while the stream is running; its snapshot
  path/range is valid.

### 8.9 History, limits and concurrency

- **Query history.** The last ten distinct searches are stored as JSON under
  `gusu/search/findInFiles/history`; the dialog's History menu restores query, include/exclude,
  case/whole-word/regex, caps and scope. An entry is added only when a Search actually starts
  (after pattern/scope validation), deduplicated and newest-first.
- **Limits.** The dialog exposes `Max results` (default 20,000) and `Max file size (MiB)`
  (default 8); both are persisted and copied into `SuFindInFilesQuery::maxMatches` /
  `maxFileBytes`. The engine's batch size/interval are implementation defaults.
- **Concurrency.** The engine splits independent roots and exact-file chunks outside the roots
  across worker-pool tasks, using a worker count of at most four by default (or `workerThreads`
  when a caller sets it). A shared `SuFindInFilesScanBudget` enforces one global match cap and
  one skipped-file count across the units; cancellation is the engine's atomic flag. Results
  from units arrive in completion order, so the first-seen group order may differ from a
  single-thread run. A single unit runs on the engine thread, preserving the synchronous
  scanner path used by tests.
- **Results are session-only.** No result snapshot is written to disk and a restored layout
  starts with an empty tree and status. The service keeps the window's current session in
  memory: a view created while that session exists renders it, and closing the panel destroys
  the view and clears the session, so the next result starts clean. The dialog options and query
  history are the persisted search state; result rows are not.

## 9. Guardrails

- Search does not own editor or project state; it reaches them through `SuEditorService` and
  `SuProjectManager`.
- No plugin-to-plugin links: producers reach the panel through `SuSearchResultsService`;
  navigation reaches editors through `SuEditorService`.
- `core/lsp` stays provider-neutral: clangd-specific settings and arguments live in
  `gscppclangd`, and clangd-specific behavior enters the shared service only through provider
  hooks (`refreshesClosedFilesOnDisk()`, `queryCompanion()`).
- Result views do not publish the selection topic.
- Reuse `SuLspConversions::locationsFromJson`, `SuEditorService::openFileRange`, the Problems
  navigation pattern and the existing command/contribution mechanism.
- The scanner is language-neutral and runs on its own worker thread; the dialog/controller live
  in `gssearchservice` and reach the panel only through `SuSearchResultsService`. The window
  reaches the dialog only through `SuFindInFilesService`.
- There is one results surface: the plugin-private view/model in `gssearchresultsview`, with the
  service owning the window's session. The streaming API is part of that same contract.
- Unsaved text enters the scan only as the controller's GUI-thread snapshot; the worker never
  reads a `QTextDocument`.

## 10. Design decisions

1. **Contract and types.** `SuTextTypes.h` lives in `core/contracts`; `SuSearchTypes.h` and
   `SuSearchResultsService.h` live in `core/common`. `SuSearchResultsService` is a QObject
   capability service whose implementation derives it and is registered Eager by
   `gssearchservice`.
2. **Ownership.** The service owns each window's shown session (`SuSearchSessionState`: title,
   options, matches, searching/cancelling flags, final status) and broadcasts the reset, batch,
   cancel and end signals; `sessionState(windowId)` is the consumer query and
   `clearResults(origin)` clears a finished result. The view is a pure consumer: it subscribes in
   `postSetupUi()`, filters by `suSearchWindowId()`, re-reads the state after a reset and appends
   batches. The implementation never calls a method on the concrete view; it keeps one
   `QPointer<QcwView>` and the producer's cancel handler per window (the documented D12
   exception), cleared by replacement, panel destruction and `stop()`.
3. **Plugin layout.** `SuSearchResultsView`/`SuSearchResultsModel` live in
   `plugins/searchresultsview` and are plugin-private. `SuSearchTypes.h` and the service contract
   live in `core/common` (the results contract is a service, not pure data).
   `SuFindInFilesService` is a contract in `core/contracts`; its provider and the
   dialog/controller live in `gssearchservice`.
4. **Panel lifecycle.** The panel is pre-created in the `Bottom` folder by the main and debug
   perspectives of both IDE products, is a per-window singleton (the service finds the existing
   view by type instead of creating a second), restores as an empty view by view type, and is
   recreated in the current Bottom, Problems, Build Console or shared folder when the user
   closed it. Its title is the constant "Search Results"; the result title and counts are in the
   status line.
5. **Snapshot and stream.** `showSearchResults` is a one-call snapshot; the streaming API
   (`beginSearch` with an opaque session, `appendSearchMatches`, `endSearch`, `cancelSearch`) is
   additive. A view has one active session; a snapshot or a new stream cancels the previous one.
   A snapshot result and a stream expose the same match records.
6. **Background index.** `backgroundIndex` defaults to on, is read when the clangd service
   starts (a restart applies a change), is edited on the C/C++ clangd preferences page, and
   references always include the declaration. No progress or caveat UI is shown, and the setting
   keeps `--clang-tidy=0`.
7. **Find in Files scanner.** Language-neutral, in `gssearchservice`, on a dedicated worker
   thread with 200-match/100 ms batches, 20,000 match cap, 8 MiB per-file cap, project path
   encoding rules with BOM detection, NUL binary detection (wide encodings excepted), fixed
   `.git/.cache/.gusu` ignores, editable build excludes and gitignore-lite globs.
8. **Scope.** Open projects (nested roots deduped), Enclosing project, Selected resources and
   Files opened in editors; the selection is snapshotted at Search time; the workspace
   configuration directory is never searched. "Workspace" maps to open projects; working sets
   are not a concept. Exact-file scopes use `SuFindInFilesQuery::files` in addition to roots.
9. **Unsaved buffers and paths.** Modified open editors are snapshotted into
   `bufferOverrides`, so unsaved text is searched; files without a path are not. Display paths
   come from `SuProjectManager::displayPathFor()` on the GUI thread.
10. **Rename/Replace edit primitive.** `SuTextEdit` +
    `SuDocument::applyTextEdits()`/`SuEditor::applyTextEdits()`: right-to-left, expected-text
    verification, one undo block, no overlap. Open editors are edited and saved; closed files are
    saved through `SuDocument` (BOM/newline preserved). Rename aborts atomically on any stale,
    unreadable or read-only file; Replace skips stale matches and reports them. A successful
    rewrite disables the row until the next search; the result is not re-run automatically.
11. **Regex.** Single-line; zero-length matches are skipped, `Match case` becomes a regex
    option, whole-word applies to the captured range, an invalid pattern is rejected inline (and
    the engine fails safely if one reaches it). `SuSearchMatch::captures` carries the groups.
12. **Regex replacement.** Expands `$0`/`$1`/`${n}`/`\n`, `$$` and `\\`; literal results use the
    replacement verbatim.
13. **History and caps.** The dialog keeps the last ten distinct searches as JSON in QcwSettings
    and exposes them in a History menu that restores every query option and the scope. Match and
    file-size caps are dialog settings (defaults 20,000 and 8 MiB), persisted and copied into the
    query; batch tuning stays internal.
14. **Concurrency.** Independent roots and outside-root file chunks are scanned by worker-pool
    tasks using a worker count of at most four by default, with a shared match cap and
    skipped-file count and the engine's atomic cancellation. Batch order is completion order, so
    file-group order can vary.
15. **Session-only results.** Results are not persisted across a restart. A restored Search
    Results panel starts empty; the service holds the current session in memory, a view created
    while it exists renders it, and closing the panel clears the window's session. The dialog
    options and query history are persisted; results are not.
16. **Stale references.** Find References drops locations whose file does not exist and has no
    open editor, and locations inside open-project build output (reported in the title count), so
    a stale index cannot leave dead paths or generated files in the panel.
