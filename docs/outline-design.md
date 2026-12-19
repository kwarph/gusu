# gusu Outline Design

Audience: gusu core and plugin developers.

Related documents: `docs/editor-design.md` (editor seams), `docs/services-design.md` (service
host), `docs/language-features-design.md` (language service contracts), and `AGENTS.md` (current tree
and conventions).

## 1. Shape

The Outline is a model/view pair instead of one widget per editor:

| Class | Where | Role |
|---|---|---|
| `SuOutlineView : SuTreeView` | `plugins/outline` (`gsoutline`) | The one Outline view per window: tree, filter bar, expand/collapse/filter actions, toolbar. Follows the window selection topic and installs the current editor's model. |
| `SuOutlineProxyModel : QcwTreeProxyModel` | `core/common` | The view-facing model: kind filters and document-offset mapping. A language subclasses it. |
| `SuOutlineModel : QcwTreeModel` | `core/common` | The source rows: `SuOutlineEntry` data and the `SuOutlineRoles`. A language subclasses it to fill the rows and drive the language service. |
| `SuOutlineFilterItem` | `core/common` | One toggleable Outline group (`icon`, `name`, `settingKey`); a row may belong to several groups. |
| `SuOutlineFilterDialog` | `plugins/outline` | The checkable list the Filter action pops up; every toggle is applied immediately. |

Ownership: the **editor** owns the proxy and the source model (`SuTextEditor` creates them
lazily through `createOutlineModel()` and deletes the proxy before the document, the source is
parented to the proxy). `SuEditor::outlineModel()` hands the proxy to the view, which never
takes ownership and never asks the editor for symbols.

The C++ implementation is `SuCppOutlineProxyModel` (filter list), `SuCppOutlineModel` (request
lifecycle and symbol conversion) and `SuCppOutlineFilters` (kinds, keys, icons). The filter
definition lives in `plugins/contracts/SuCppOutlineFilters.h` because both the C++ editor and the
C/C++ preferences page need it.

## 2. Rows and roles

A row is one `SuOutlineEntry` and answers `SuOutlineRoles`:

| Role | Value | Used for |
|---|---|---|
| `Qt::DisplayRole` | `display`, falling back to `name` | row text |
| `Qt::DecorationRole` | icon | row icon (may be null) |
| `Qt::ToolTipRole` | `display`, falling back to `name` | full row text when the panel elides it |
| `FilterKeyRole` | primary `settingKey`, empty = always visible | kind filtering / backward compatibility |
| `FilterKeysRole` | every key that controls the row (kind, access, macro) | hide a row when any group is disabled |
| `PositionRole` | document offset revealed when the row becomes current | navigation |
| `RangeStartRole` / `RangeEndRole` | covered document offsets | cursor → row mapping |

An unknown offset is answered with an invalid `QVariant`, so a language model can leave the
range unset and the row simply does not navigate or match a cursor. Offsets are zero-based
`QTextDocument` character offsets, like the selection topic's `position`.

The C++ model extends the covered range over a contiguous leading comment block (`//`,
`///`, `/** ... */`) so a cursor in a member's doc comment selects that member, not its class.
That rule stays in the language model; the core models only compare offsets.

The C++ row text is the declaration style: `name : type` for data and
`name(params) const : returnType` for callables (`width() const : int`, `setWidth(int) : void`,
`mListView : QListView *`). Types, namespaces and enum members show the bare name; the kind icon
carries the rest. The choice is deliberate: `->` already means member access in C++, so
"mListView -> QListView" would read as an expression, and an outline is a list of declarations,
not of expressions. `SuCppOutlineDisplay` turns clangd's `detail` — a function type such as
`int () const`, not a declaration — into that text, moving the parameters next to the name and
keeping the cv/ref qualifiers there. Parameter names are not part of clangd's detail and are not
shown. An elided row can still be read in full from its tooltip, which repeats the display
text; the raw clangd detail is kept in `SuOutlineEntry::detail` for language models, while the
tooltip uses the display text.

## 3. View lifecycle

`SuOutlineViewCreator` installs an empty `SuOutlineModel` + `SuOutlineProxyModel` pair at
creation; that pair is the "no outline" state and `SuOutlineView::postSetupUi()` remembers it.
The view hides the header, uses single selection, disables sorting (document order) and connects
the tree's selection model `currentChanged` signal to navigation: a single left click on a row and
keyboard arrow movement both change the current index and navigate immediately. The view's own
cursor-follow path marks its handler as programmatic while it selects the row for the editor
caret, so following the editor does not bounce back and steal the caret while QTreeView still
receives the signal and repaints its current row. `activated` is kept for Enter (and
platforms that activate on a single click themselves); clicking a branch indicator only
expands/collapses the row.

On every `win/gusu/selection/text` payload the view:

1. shows the empty state for an empty payload, a non-text kind, or a path without an editor;
2. resolves the editor through `SuEditorService::editorForFile()` and its
   `SuEditor::outlineModel()`;
3. when the model changes: detaches the previous one (`setActive(false)`), installs the new pair
   through `SuTreeView::setModel()`, connects `modelReset`/`rowsInserted`/`destroyed`, calls
   `setActive(true)` and `refresh()`;
4. maps `position` (with `anchor` as fallback) through `SuOutlineProxyModel::indexForPosition()`,
   expands the ancestors, selects and scrolls to the row; a position outside every range clears
   the selection.

Expansion and the cursor selection are restored through one coalesced `QTimer::singleShot(0)`
after a reset or an insertion batch, because a source rebuild is a run of insert/remove signals
and not a single reset.

Making a row current (click, keyboard arrows or `activated`) reveals the symbol in the editor:
the editor selects the symbol's own range (`PositionRole`..`HighlightEndRole`) and centers its
line, so selecting a row leaves the declaration selected instead of a bare caret. The language model fills `highlightEnd` from the
symbol's selection range; `RangeStartRole`/`RangeEndRole` are the wider hit range (leading
comment included) and are not used for the selection. The view never publishes the selection
topic. The top-right toolbar carries the `SuTreeView` Expand All / Collapse All /
Filter actions. `SuTreeView` makes its internal tree the view's focus proxy, so activating
the Outline tab focuses the tree and the tree-local `X` then `A` / `C` then `A` chords work.
`Ctrl+Shift+E` / `Ctrl+Shift+C` are additional tree-local alternatives. The actions are scoped
with `Qt::WidgetWithChildrenShortcut`, because every `SuTreeView` (Outline, Search Results)
registers the same keys; a window-level scope would be ambiguous and Qt would trigger neither.

## 4. Filters and settings

The filter list belongs to the language proxy; the enabled state does not. Each item's
`settingKey` is the complete settings key, by convention
`gusu/<language>/outline/<name>` (C++: `gusu/cpp/outline/{namespaces,classes,enums,functions,
variables,privateMembers,protectedMembers,macros}`). A missing value means enabled.

The C++ access and macro groups are filled from the tree-sitter syntax tree, because clangd's
`documentSymbol` carries neither:
- The current document borrows the tree its editor's `SuDocumentSyntax` already maintains, so an
  Outline refresh does not parse the buffer a second time. A session that is unavailable (for
  example a document above the 128 KiB cap) or behind the buffer falls back to a local parse.
- `SuCppOutlineMetadata` receives the parent class symbol and scans from its declaration to the
  member: it finds the class body by brace depth, then the nearest `public:`/`private:`/
  `protected:` section. The declaration keyword decides the implicit access (class private,
  struct/union public). Private/protected members get the corresponding extra filter key.
  This does not rely on tree-sitter recognizing the whole class: the scan finds the class body
  by brace depth, so a class left inside an ERROR node for any reason still gets its access
  classified.
- For `.cpp` out-of-line definitions (`void Widget::show()`), clangd reports a top-level method
  with no class parent. The model resolves the class name through the current file and its
  directly included headers (bounded: four ancestor directories, two include levels, 1 MiB per
  file, 12 files), then scans the class body by member name. Namespace-level declarations with
  no matching class are still never access-filtered. Parsed headers are cached by canonical path
  and modification time (`SuCppOutlineHeaderCache`, LRU, shared entries), so the next refresh of
  the same source does not re-read and re-parse them while they are unchanged.
- The metadata also collects `#define`/function-like macro definitions and the model appends them
  as top-level `#define NAME` rows with the macro filter key. Inactive `#if` branches are still
  source text and are included.
- The symbol fingerprint includes access and macros, so adding an access specifier or macro
  rebuilds the Outline even when clangd's symbol tree did not change.

`SuOutlineFilterDialog` is window modal and non-blocking (`open()` with `WA_DeleteOnClose`):
the filters belong to this window's Outline, and an application-modal dialog would block every
window for a workspace-wide setting. The dialog closes when the model it was opened for is
replaced (an editor switch), when the Outline falls back to the empty model, when that model is
destroyed, and when the view goes away; it never outlives the filter list it shows.

Toggling a check box in the dialog writes the value immediately, refilters the model that opened
the dialog, and publishes `app/gusu/outline/filtersChanged`. Every `SuOutlineProxyModel`
subscribes to that application topic and also reloads the settings when the view attaches it, so
all editors and windows agree. The filter bar's text filter is the inherited
`QcwTreeProxyModel` one; it is cleared when the view switches to another editor's model.

The same values are editable from **Preferences > C/C++ > Outline** (`cpp/outline`,
`SuCppOutlinePreferencesPage` in `gscppsupport`). That page reads/writes the same `gusu/cpp/outline/*`
keys and publishes the same change topic, so the dialog and the page stay in sync.

A row whose filter keys are empty is always visible, and a kind the language does not map is
always visible. If a row carries several keys, disabling any one hides it. Disabling a container
kind (a namespace, a class) also hides its subtree: a tree cannot reach a child without its
parent, which is the documented behavior of `QcwTreeProxyModel::isRowExcluded()`.

## 5. Refresh policy

The model only requests symbols while the Outline view shows it:

- attaching the model (`setActive(true)` + `refresh()`) requests immediately;
- a document change marks the model dirty and starts a 250 ms debounce; the request runs only
  while the model is active;
- detaching stops the timer; a detached model ignores `refresh()` and document changes, and a
  subsequent attach requests again;
- a path change drops the rows before the new request;
- a failed request leaves an empty tree; `sessionReady` retries a request that got token 0 once.

A reply that describes exactly the symbols already shown is dropped instead of rebuilding the
tree. The C++ model fingerprints `kind/name/range/selectionRange`, the resolved access and the
macro list recursively, so typing inside a function body (same symbol tree, shifted ranges) still
rebuilds when a range moved, while an unchanged reply causes no `rowsInserted`/`rowsRemoved`, no
expansion reset and no selection jump.

## 6. `SuTreeView::setModels()`

A view whose rows follow the current editor cannot call `QTreeView::setModel()` directly:
`SuTreeView` holds the filter bar, `expandToIndex()`, `saveExtraState()`/`restoreExtraState()`,
the standard actions and the `selectionChanged` hook against its own `proxyModel` member, and
`QTreeView::setModel()` leaves the previous `QItemSelectionModel` alive as a child of the view
(verified on Qt 6.12). `SuTreeView::setModels()`/`setModel()` swap the pair and re-wire all of
it: source model, view model, releasing the previous selection model with `deleteLater()` (guarded
against the same-model early return), reconnecting `selectionChanged`, clearing the filter text
and re-evaluating the actions. `setupUi()` stays the one-time widget construction.

## 7. Empty state

The view creator installs an empty model pair for a file without an outline model (the generic
editor, an unknown file). The view has no per-editor page or placeholder label; the empty model
is the no-outline state.

## 8. Tests

- `gusu_outline_model_test` (core): entry roles, kind filtering through `QcwSettings`, filter
  text, cursor/row mapping including the anchor fallback, keyless rows.
- `gusu_outline_view_test` (`gsoutline`): selection-topic following, installing the editor's
  model, cursor → row, row activation → `revealPosition()`, fallback on an empty selection and on
  model destruction, toolbar.
- `gusu_cpp_outline_test` (`gscppeditor` + fake service): requests only while active, symbol
  rendering and details, filter keys per kind, cursor mapping, kind filtering, no rebuild for an
  identical reply, detached-model behavior, failed request; a class fixture verifies
  private/protected/macro rows and their independent filters, and an out-of-line `.cpp` fixture
  resolves access from an included header.
- `gusu_cpp_outline_metadata_test`: class/struct defaults, public/private/protected sections,
  class-scope scanning after a `QT_BEGIN_NAMESPACE` macro, namespace-level Unknown access and
  `#define` collection.
- `gusu_cpp_outline_clangd_test`: real clangd renders the `SuBoolUtils` struct and its `asBool`
  member.
- `gusu_cpp_editor_plugin_test`: the C++ editor provides an outline model.

## 9. Known limits

- Expansion state is re-expanded (`expandAll`) after a rebuild; a user's collapse survives only
  until the symbol tree changes; expansion is not restored by symbol path.
- The filter list is per language model; a language that needs different grouping subclasses the
  proxy and supplies its own items.
- Out-of-line access resolution reads included headers from disk, not unsaved editor buffers;
  parsed headers are reused while their path and modification time are unchanged. The include
  search is bounded (four ancestor directories, two levels, 12 files, 1 MiB each);
  a class reached only through a generated/configured include path outside those locations is
  not resolved. Duplicate class names in different namespaces use the first declaration found.
  Macros in inactive preprocessor branches are still shown because tree-sitter does not evaluate
  the condition.
- Row text never shows parameter names: clangd describes a function by its type
  (`void (int)`), so `setWidth(int)` is as precise as the outline gets without parsing source.
- The filter dialog is window modal, so switching editors in that window while it is open is not
  possible; a programmatic model switch closes it. Multi-window consistency comes from the
  application topic, not from a shared dialog.
