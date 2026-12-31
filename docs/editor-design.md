# gusu Editor Design

Audience: gusu core, app and plugin developers.

Related documents: `docs/services-design.md` (service host), `docs/ide-feature-isolation.md`
(plugin ownership), `docs/diff-design.md` (the generic diff view built on this editor's viewer
layer), `docs/editor-usability-design.md` (find/replace, editing shortcuts, settings),
`docs/editor-problems-design.md` (diagnostic presentation), `docs/syntax-highlighting-design.md`
(highlighting and theme), `docs/folding-design.md`, `docs/outline-design.md`,
`docs/language-features-design.md`, `docs/search-design.md`,
`docs/project-editor-sync-design.md` (project file lifecycle and path changes), and `AGENTS.md`
(current tree and conventions).

## 1. Why this shape

The editor is the second central board of the IDE. Language services, syntax highlighting,
folding, Outline, search results, VCS decorations and Problems navigation all attach to a
document and a viewer. Those two boundaries stay small and fixed so every feature can attach
without changing the layers.

Rules:

1. The document layer knows nothing about presentation. `SuDocument` owns the text and the file
   semantics; it is not a widget and never touches a viewer.
2. The viewer layer knows nothing about files. `SuTextViewer` presents and edits a
   `QTextDocument`; it has no path, no save, no dirty policy.
3. The editor is composition. `SuTextEditor` owns one document and one viewer and mediates
   between them; language features are collaborators attached to the editor, never editor
   subclasses that reimplement the skeleton.
4. Plugins provide policy and wiring only. `core/editor` holds the shared implementation;
   language editor plugins are thin plugins that decide which document a view gets and what
   language services to attach. `gsgenericeditor` is the fallback for every file no other
   plugin claims.
5. Project stays unaware of editor classes. It emits `fileActivated(path)`; the wiring lives in
   the Project view's plugin creator and goes through the editor service.

## 2. Classes and responsibilities

| Class | Layer | Responsibility | Persisted contract |
|---|---|---|---|
| `SuDocument` | core/editor | Text, path, modified state, save/saveAs/reload, text encoding + BOM, newline convention, read-only snapshots, file watch and external-change signal, expected-text replacement edits in one undo block (anchored on the first edit so undo returns the caret there) | no |
| `SuTextEncoding` | core/editor | Canonical encoding names, BOM/UTF-16 detection, decode/encode through Qt Core5Compat codecs, project path-rule and fallback resolution (snapshots for readers), new-file BOM/line-ending policy and the tool output encoding with its per-stream decoder | no |
| `SuImageViewer` | core/editor | Generic image display widget: local load through QImageReader, fit-down painting, external-viewer context menu; shared by the Markdown lightbox and the image editor | no |
| `SuTextViewer` | core/editor | Abstract `QWidget` that shows and edits a `QTextDocument`; cursor, editing primitives, read-only, font, word wrap, whitespace visibility, scroll-to-end, center-cursor, current-line highlight, view state, visible block range (`viewportChanged`); owner-keyed decorations, gutter marks, diagnostics column, tooltip-handler chain, line-change bars, inline annotations and overview-ruler marks | no |
| `SuPlainTextViewer` | core/editor | The `QPlainTextEdit` implementation of `SuTextViewer`; installs the plain-text layout, starts on the system fixed font, draws the current-line highlight and owns the right-side `SuOverviewRuler` | no |
| `SuEditor` | core/editor | Abstract `QcwView` base: `openPath`, `openSnapshot`, `filePath`, `saveDocument`, `reloadDocument` (re-read the file, generic seam used after a branch switch), `fileMoved`, `isModified`, `isReadOnly`, `text`, `revealPosition` (caret), `revealRange` (select + center), `positionAt`, `applyTextEdits`, `currentBlock`/`currentColumn`/`currentOffset`, `outlineModel`, owner-keyed file decorations, line-change bars and inline annotations, `refreshTitle`, `canRemove`, `focusEditor` | no |
| `SuTextEditor` | core/editor | Shared editor: owns document + viewer, find bar/controller, Problems projection, Vim state, Edit/File actions and handlers, tab title and dirty marker, close prompt, session state, context menu, topic publishing | no |
| `SuEditorService` | core/editor | The concrete application-wide service (pimpl, `SuService`, `SuPathChangeSink`): open/activate/close/track and lookups; `openFile/openFileAt/openFileRange` take an optional navigation `contextPath`; `openSnapshot`, `openFileWithEditor`, `remapPaths`, `saveAll`, removal prompts and path-change handling; registered by the `gseditorservice` plugin | no |
| `SuFileTypeRegistry` | core/editor | Exact file name and suffix → editor view type, content probes for extension-less files, the text-editor candidate list for Open With, plus the default editor for unclaimed files | no |
| `SuEditorSettings` | core/editor | Workspace-level editor presentation and input settings, `applyTo()` and the change topic; the keys are listed in `docs/editor-usability-design.md` | settings keys |
| `SuEditorProblems` | core/editor | Per-editor projection of the process Problems store: decorations, gutter marks, overview marks, tooltip, status counts and in-file navigation; see `docs/editor-problems-design.md` | no |
| `SuLspEditorSupport` | core/lsp | Language-neutral document synchronization and language interaction collaborator for one document: sync, hover, definition, references, completion, rename, formatting, code actions, occurrences and hover tooltip registration; calls the `SuLanguageService` contract only | no |
| `SuLanguageService` | core/lsp | Language-service contract: full-text didOpen/didChange/didSave/didClose, diagnostics, hover, definition, document symbols, completion, references, rename, formatting and code actions | no |
| `SuCppEditor` | gscppeditor plugin | `SuTextEditor` plus C/C++ language-service attachment, tree-sitter highlighting, folding, Outline, completion, navigation, rename/format and code actions | no |
| `plugins/languages/*` | plugin | One editor plugin per language (CMake, Meson, Make, TOML, JSON, YAML, XML, HTML, CSS, Shell, SQL, Rust, Markdown) claiming its file types and view type and attaching the syntax, folding, Outline and language-service pieces it supports | view type id |
| `gsgenericeditor` | plugin | View type `gusu.SuGenericEditor`; claims no suffix and therefore is the fallback | view type id |
| `gsimageeditor` | plugin | View type `gusu.SuImageEditor`; images are read-only image tabs built on `SuImageViewer` | view type id |
| `gscppeditor` | plugin | View type `gusu.SuCppEditor`; claims C/C++ suffixes | view type id |
| `gscppclangd` | plugin | Language service provider; owns clangd sessions, root discovery and the Problems connector | no |

Syntax highlighting, folding, Outline, find/replace, occurrences, navigation history and the
Problems projection attach to these layers through `SuDocumentSyntax`, the viewer's
decoration/gutter/tooltip/overview APIs, `SuTextEditor`'s find controller, and the
language-service collaborators. Each area has its own design document
(`syntax-highlighting-design.md`, `folding-design.md`, `outline-design.md`,
`language-features-design.md`, `editor-usability-design.md`, `editor-problems-design.md`,
`search-design.md`). `core/editor` contains no language-specific policy.

### 2.1 File type resolution

`SuFileType` has `extensions` (entries may contain dots, e.g. `cmake.in`), `fileNames` (exact
basenames) and an optional `contentScore` probe. Resolution is: exact file name first, then the
longest registered suffix (case-insensitive); if the path has **no** suffix, the registry reads
at most 8 KiB once and asks every registered probe for a confidence score, highest wins. The
probe only runs for extension-less paths, so an unknown suffix (`.txt`, `.inc`) still falls back
to the default editor instead of being reclassified by content. `gscppeditor` registers the C/C++
probe (include-like path with one strong signal, or two independent signals elsewhere; a shebang
rejects the file). This is what opens `<vector>`, `<QString>` and `Eigen/Core` in `SuCppEditor`
instead of the generic editor. See `docs/lsp-design.md` §2 for the C/C++ signals.

### 2.2 Overview ruler

`SuPlainTextViewer` keeps an owner-keyed map of `SuOverviewMark` (block, kind, color, tooltip,
faded, character position) and merges it by kind priority for `SuOverviewRuler`, a 12 px sibling
of the text edit. The Problems projection, Search Results and the editor's occurrences publish
under their own owner; a mark carries the optional character offset of its range, and clicking it
reveals that position (or the block when no offset was supplied). The rail is controlled by
`gusu/editor/overviewRuler` and is independent of the inline/gutter switches. Full design:
`docs/editor-overview-ruler-design.md`. The find bar is the shared `SuFindBar` +
`SuFindController` in `core/editor`; `SuConsole` uses its find-only mode, and `SuTextEditor`
embeds the same pair with replace (`docs/editor-usability-design.md`). A viewer that is never
given a font starts on the system fixed font, so an editor without configured settings is
monospace; `SuTextEditor` turns the current-line highlight on by default, and `SuEditorSettings`
controls the font, tab width, word wrap, line numbers, overview-ruler visibility and the other
keys listed in `docs/editor-usability-design.md`.

Search matches are published through the `win/gusu/search/matches` window topic as a path plus
one-based ranges, and painted by the current editor under owner `search/results` with the
configured Search Match color at alpha 70, capped at 2,000 ranges. The panel selects only the
navigated match; the other hits are background decorations and overview marks.

## 3. Ownership and lifetime

- `SuTextEditor` owns its `SuDocument` and its `SuTextViewer`. The viewer is destroyed first;
  the document outlives it. The editor keeps its state in a private class and every public
  accessor tolerates a null private class, because child widgets can call back during
  teardown. The Problems projection is deleted before the viewer and the document.
- `SuDocument` owns the `QTextDocument`. The viewer borrows it and must not delete it — Qt's
  plain-text edit takes ownership only of a document that is its child. `SuPlainTextViewer`
  installs a `QPlainTextDocumentLayout`, which `QPlainTextEdit` requires, and leaves the
  parent alone.
- `SuEditorService` does not own editors. Tabs own them; the service keeps a set, drops an
  editor on `destroyed`, and uses it for path lookup, title refresh and activation.
- A language editor owns its `SuLspEditorSupport`; deleting the support closes the
  language-server document. The support does not own the document and never discovers a root or
  starts a process. It holds its `SuLanguageService` through a `QPointer`, because application
  shutdown destroys services before QCW destroys the windows and tabs.
- Editors are created only by `QcwViewCreator` through the file type registry. The manager
  never instantiates a concrete editor class.
- The editor service permits one tab per path across the process. Opening a file that is already
  open activates the existing tab, including one that lives in another window.
- Tabs are added to the window's shared folder (`QcwWindow::sharedFolder()`), so docking,
  floating and perspective behavior comes from QCW unchanged. An origin that lives in a
  **detached (floating) `QcwTabFolder`** opens its target in that same floating folder: a
  floating tab belongs to a top-level folder rather than to a `QcwWindow`, so the service
  resolves the closest enclosing `QcwTabFolder` first and only falls back to the window's
  shared folder for docked origins. This keeps Go to Definition from a detached editor in its
  floating folder instead of discarding the new editor when the target file is not open yet.

### 3.1 Lazy session restore

Editor creators opt into `QcwViewCreator::restoreLazily()`; the condition is that the saved
path still names a file. QCW then restores every editor tab as a lightweight `QcwView`
placeholder carrying the saved type, id, creating arguments, title, icon and `extraState`. Only
the current tab of each visible folder in the current perspective (and the shared folder's
current tab) is materialized at restore; hidden tabs stay pending until their tab or perspective
becomes current, or until the service asks for them. Restoring a window of many tabs therefore
costs roughly one editor's document load, tree-sitter parse and LSP `didOpen`, not one per tab.

The editor service treats a pending tab as an open file path, not as a live `SuEditor`:
`openFile()` materializes a pending tab and activates it instead of adding a duplicate;
`openFileWithEditor()` materializes it before the normal close/replace path;
`editorForFile()`/`editorsUnder()`/`openEditors()` only see materialized editors, because
pending tabs are clean disk content and must not be saved or returned as dirty documents.
`remapPaths()` retargets pending placeholders through `QcwWindow::updateDeferredViewArguments()`
(and updates the editor `extraState` path) before materializing them; `prepareRemoval()` and
`pathsRemoved()` materialize or discard them through the same QCW contract. The VCS decoration,
language service, highlighter and folding work begins when the placeholder is replaced by the
real view. `QcwWindow::isViewDeferred()` is the generic test; a host that opts in must check it
before casting any `allViews()` entry to its concrete view type.

## 4. Persisted contracts

- View types: `plugins/contracts/SuEditorViewTypes.h` is the single definition. It includes the
  generic editor, the C++, CMake, Meson, Make, TOML, JSON, YAML, Markdown, SQL, Rust, image, XML,
  Shell, CSS and HTML editors.
- `SuEditor::creatingArguments()` is `{ path }` at creation, or `{ path, contextPath }` when the
  open carried a navigation context. It is write-once in QCW for a live view, so it is a
  creation hint and never rewritten; a deferred restore placeholder can be retargeted while
  pending through `QcwWindow::updateDeferredViewArguments()` when the file is renamed.
- `SuEditor::saveExtraState()` writes `stateVersion` (1), `path`, `cursor`, `anchor`,
  `scrollFirstBlock`, `scrollBlockOffset`, `scrollHorizontal`. On restore `path` is
  authoritative: a Save As that moved the file is reflected there, and the document is loaded
  from disk clean. Unsaved buffers are not restored.
- Application topics, in `core/contracts/SuEditorTopics.h`: `app/gusu/editor/opened`,
  `app/gusu/editor/closed`, `app/gusu/editor/saved`, `app/gusu/editor/pathChanged`, each with
  payload key `path`.

## 5. Commands

QCW registers the standard command metadata and menu contributions (`QcwBuiltinCommands`, called
by `QcwWorkbench::start()`): Save, Save As, Undo, Redo, Cut, Copy, Paste, Delete, Select All.
gusu does not duplicate them. `SuTextEditor` supplies the handlers for those ids through
`QcwView::commandHandlers()`, so the same command means "save this file" in an editor and "copy
this file" in the project tree — the window resolves the handler from the current view.

`SuWindow` registers the generic editor commands and Edit-menu entries. `SuTextEditor` handles
Expand Selection (Shift+Alt+Right), Shrink Selection (Shift+Alt+Left), Next Problem (F8),
Previous Problem (Shift+F8), Fold All/Unfold All and the comment fold commands through the same
handler mechanism. The C++ and Rust editors add their language commands: Go to Definition (F12),
Completion, Find References (Shift+F12), Type Hierarchy (F4), Rename Symbol (F2), Code Actions
(Ctrl+.) and Format (Ctrl+Shift+I). A generic editor supplies none of the language handlers, so
those actions stay greyed out there. The details and shortcuts are in
`docs/editor-usability-design.md` and `docs/language-features-design.md`.

Find in Files (`gusu/Edit/findInFiles`, Ctrl+Shift+F) is a window-level command: it is enabled
while at least one project is open or an open editor holds a file (the "Files opened in editors"
scope is valid without a project) and delegates to `SuFindInFilesService`, so it does not depend
on the current view.

`SuWindow` also owns the File > Open entry points:

- `gusu/File/openFile` (Ctrl+O) shows a file dialog and calls
  `SuEditorService::openFile(this, path)`;
- `File > Open Recent Files` lists up to the ten most recent files from the workspace-level
  QcwSettings list `gusu/editor/recentFiles` (newest first, deduplicated), with
  `Clear History` as its last entry. `SuEditorService::openFile()` emits `fileOpened(path)` on
  every successful open or re-activation; the window uses it to update the list. Choosing a path
  that no longer exists removes it from the list and shows a warning. The menu is rebuilt from
  QcwSettings when it is shown, so every window of the process sees the same history. The
  dialog's last directory is `gusu/editor/lastOpenDirectory`.

## 6. External changes

`SuDocument` watches its file while it has a path and debounces events. A clean document
reloads itself; a modified one emits `externalChangeDetected()` and leaves the decision to the
editor, which prompts Reload / Keep My Changes. A missing file is reported, never silently
truncated. The save path re-arms the watch and ignores its own write for a moment, because the
atomic replace behind `QSaveFile` looks like a foreign change and can drop the watch.

A read whose text still matches the clean buffer is a no-op: `readFile()` skips the text reset so
a spurious watcher event does not drop the undo history. When the text really changes,
`SuTextEditor` listens to `aboutToReload()`/`reloaded()` and restores the caret (clamped to the
new text) and the view position, instead of leaving the reader at the start of the file.

That restore is deferred to the first layout pass, so these rules keep it from fighting a
navigation:

- A load that has no reader position to keep — the **first** load of a file, which runs through
  the same `aboutToReload()` with an empty document — captures nothing. Capturing the empty
  document's top-of-file state would undo the reveal that opened the file, so Go to Definition
  and a search result would land at line 1 instead of at the target line.
- A reveal outranks a queued restore: `revealPosition()`/`revealRange()` bump a generation
  counter, and the deferred `restoreViewState()` is dropped when it no longer matches. The
  reader's navigation is the newer statement of where the view belongs.
- The restore counts in the scrollbar's own unit, which is the **laid-out line**: without wrap a
  block is one line, with wrap a paragraph occupies several. `restoreViewState()` therefore sets
  the first visible block's `firstLineNumber()`; the block's pixel offset does not supply the
  wrapped line count and is not added to it.
- `openPath()` is "this tab now shows another file": it drops the queued restore, because the
  captured position belongs to the file the tab no longer shows, and the new file starts at its
  first line. Reloading the path the tab already shows keeps the capture, so an external change
  or `:e` on the same file puts the reader back where they were.

`gusu_editor_service_test` covers all of this against 600-line files in a shown window:
`openFileAt(..., center=true)` and `openFileRange()` on a file that is not open yet keep the
target line inside the viewport after the event loop has run, a second reveal into the open
editor still lands on its line, `openPath()` of another file starts that file at its first line,
and a reload of the shown path (external change and `:e` on the same file) keeps the captured
block — with word wrap on and a 2 000-character leading line, where block numbers and laid-out
lines differ.

## 7. Project integration

- `SuProjectView::fileActivated(path)` is connected in `SuCppProjectViewCreator::doCreate()` and
  `SuRustProjectViewCreator::doCreate()`, where the view and its window are both reachable, to
  `SuEditorService::openFile(view, path)`. The Project view itself never sees the service.
- Enter on a selected file opens every selected file, with the current row first; each file
  takes the same `fileActivated(path)` wiring as a double click.
- Local files dropped on the shared editor area or on an editor view are opened through
  `SuEditorService` by `SuWindow`'s application event filter. The drop is accepted with the copy
  action, and the Project view keeps its own URL drop handler for importing/moving project files.
- The Project view's `Open With` submenu emits `fileActivatedWith(path, editorType)`; the C++
  and Rust project-view creators connect it to `SuEditorService::openFileWithEditor()`. The
  view reads `SuFileTypeRegistry` only to list the candidates; it still opens no tab itself.
  The menu keeps the common choices short: `Text Editor`, the detected editor when it differs
  from the generic editor, and `System Editor` (the OS default application), followed by
  `Other...`. `Other...` opens a dialog with a filterable `QcwTabListWidget` that lists every
  text editor plus the detected viewer for the file (for example `.clang-format` can be opened in
  the YAML editor). Viewers whose `SuFileType::text` is false, such as the image viewer, are not
  offered for arbitrary text files. If the path is already open in another editor, the service
  runs the normal close confirmation, removes the old tab and creates the requested editor in its
  place; the same type just activates it.
- Project removal asks `SuEditor::canRemove()` before the disk operation: a dirty buffer offers
  only Discard and Cancel (Save would write a file that is deleted immediately afterwards).
  `pathsRemoved()` reports only paths that were actually deleted, so a partially failed recursive
  removal still closes the tabs and build-file entries for the files that are gone.
- Project rename/delete drive `pathChanged`/close: the service retargets open editors and pending
  tabs under the moved path, and `editorsUnder()` answers which editors are below a directory.
- Problems navigation uses `openFileAt(origin, path, line, column)` and
  `SuEditor::revealPosition()`. The wiring lives in `SuProblemsViewCreator::doCreate()`: the
  Problems view asks `SuServices::get<SuEditorService>()` at activation time and passes itself
  as the origin, so the Problems plugin knows no editor class and the tab lands in the
  requesting window.

## 8. Subsystems attached to these seams

| Feature | Attaches through | Editor seam it leaves unchanged |
|---|---|---|
| Language services | `SuLanguageService` and `SuLspEditorSupport` in `core/lsp`; the C++ and Rust editors attach them; diagnostics flow through connectors into the Problems store | document/viewer split; the service is consumed through `SuLanguageIds` |
| Language features | request contract for hover, definition, document symbols, completion and references; the Outline view consumes the editor-owned `SuEditor::outlineModel()` | `SuDocument`, the Project layer and the diagnostics contract |
| Search | Find References uses the current editor's reference handler; Find in Files is window-level; Replace in Files uses the editor's `applyTextEdits()` for open buffers and `SuDocument` for closed files; the Search Results panel is reached through `SuSearchResultsService` | document/viewer; search never reaches into a concrete editor |
| Syntax highlighting | `SuEditorTheme`, `SuHighlighter`, `SuSyntaxTree`/`SuDocumentSyntax`, `SuTreeSitterHighlighter`, lexical `SuCppHighlighter` and `SuViewportHighlighter`; palette-driven theme refresh and owner-keyed viewer decorations | document/viewer class boundaries; the highlighter seam is one interface |
| Folding | `SuFoldingController` and `SuDocumentSyntax`; brace/comment and indentation fallbacks when a syntax session is unavailable | document/viewer |
| Outline | editor-owned model behind `SuEditor::outlineModel()`, with access/macro filters and multi-key filtering from the same tree | document/viewer |
| Editor usability | find bar, editing operations, go-to-line, navigation history, structural selection, completion popup, Vim mode | document/viewer; the C++/Rust plugins supply counterpart and language policy |
| Rename/format/code actions | `SuLanguageService` requests and `SuWorkspaceEdit`/`SuDocument::applyTextEdits()` for current, open and closed files; leading language plugins supply handlers | language-service contract; editor/document apply path |
| Editor settings | `SuEditorSettings` under `gusu/editor/*`, the `app/gusu/editor/settingsChanged` topic and the Editor preferences page | editor presentation/input; formatting style remains clang-format |
| Editor context menu | edit/find actions in `SuTextEditor`; language editors append their own actions | editor view, reusing its existing actions and command handlers |
| Problems projection | per-editor `SuEditorProblems`: squiggles, severity gutter, diagnostic tooltip over hover, per-file status count, F8/Shift+F8 navigation and gutter clicks | document/viewer; Problems contract, panel and producers unchanged |
| VCS decorations | consumer plugin contributes owner-keyed file decorations and line change bars; the editor knows no VCS class | document/viewer |

## 9. Testing

Headless and offscreen, one executable per seam:

- `gusu_document_test`: load/save, BOM and CRLF preservation, UTF-16/GBK decoding and round trips,
  reload with encoding, conversion and new-file encoding/BOM/newline defaults, undecodable
  files opening read-only, `saveAs`, `reload`, clean external reload, `applyTextEdits()`
  expected-text refusal and single-undo grouping.
- `gusu_text_encoding_test`: encoding names, BOM and UTF-16 detection, legacy codec round trips,
  unrepresentable-character errors, the workspace/project encoding defaults, project path rules
  and snapshot resolution, editor open/save and Replace under a rule, the configured tool
  output encoding and its stateful chunk decoder.
- `gusu_file_type_registry_test`: exact-name and suffix mapping, association, default editor
  fallback, and the content-probe mechanism (highest score wins, no probe for suffixed paths,
  re-registration drops the old probe).
- `gusu_editor_test`: open/edit/dirty/save, title and tab dirty marker, `positionAt` and
  `revealPosition`, command handlers, session state save/restore, clean close, the Problems
  projection's status count/gutter/decorations, stale behavior after an edit, and the in-editor
  find bar and Replace All with one undo step.
- `gusu_editor_editing_test`: Ctrl+D/Ctrl+Shift+D, line move, comment toggle, Tab/Shift+Tab,
  auto-indent, pair insertion/wrapping; the window-level Alt+Left/Right history is covered by
  `gusu_navigation_history_test`/`gusu_navigation_window_test`.
- `gusu_cpp_file_pair_test`: same-directory and `include/`/`src/` header/source counterpart
  lookup; `gusu_cpp_editor_plugin_test` checks Ctrl+Tab opens the counterpart tab.
- `gusu_lsp_editor_support_test` and `gusu_clangd_integration_test`: document sync, navigation
  context, definition/hover/references, rename workspace edits and formatting, including a
  zero-length insertion and real clangd answers.
- `gusu_editor_settings_test`: settings persistence, font/tab/wrap/line-number/overview-ruler
  application and the C/C++ preferences page. `gusu_format_on_save_test` covers the
  format-then-save handshake, and `gusu_cpp_editor_plugin_test` checks the page registration.
- `gusu_lsp_conversions_test`: code-action conversion (including clangd command actions).
- `gusu_editor_service_test`: loads the built `gsgenericeditor` plugin into `QcwPluginManager`,
  opens the same file twice through the service and asserts one tab, and checks tracking and
  closing; also covers pending restored tabs (only the current tab is materialized, `openFile()`
  activates the hidden tab in place without a duplicate, and rename and removal update or drop
  pending tabs), `openFileRange()` selection and `openFileAt()` clearing it, and the
  reveal/reload view-state rules. `gusu_editor_lifecycle_test` covers `SuDocument::setPath`,
  `SuTextEditor::fileMoved` and service path remapping.
- `gusu_cpp_editor_plugin_test`: loads the real `gscppeditor` plugin, checks the suffix claims,
  the extension-less content probe (include-path header, `#pragma once`, quoted-include document,
  shebang script), the line-number gutter, language context-menu actions and selection ladder,
  and that `SuCppEditor` is produced without a language service.
- `gusu_problems_navigation_test`: activates a Problems location and asserts that the editor
  service opens the file at the one-based line/column.
- `gusu_overview_ruler_test`: owner merge and kind priority, aggregated tooltips, block→rail
  scale, click/empty-click, visibility, and Problems marks staying visible with the gutter and
  inline marks turned off.
- `gusu_search_results_model_test` / `gusu_search_results_view_test`: grouping, ordering,
  deduplication, counts, labels, tab/status title and the one-based `matchActivated`
  coordinates.
- `gusu_search_plugin_test`: the real `gssearchservice` and `gssearchresultsview` plugins
  provide the services and the view type, reuse one panel per window, stream/cancel a session,
  open one dialog per window, and the C++ perspective pre-creates the panel in the bottom
  folder.
- `gusu_find_in_files_engine_test`: the language-neutral scanner (case/whole word, regex and
  captures, globs, ignored/build directories, encoding/binary/size skips, buffer overrides,
  exact-file scopes, batching, cap, cancellation, parallel roots).
- `gusu_search_result_applier_test`: closed-file replacement through `SuDocument`, expected-text
  safety, BOM/CRLF preservation, deletion, missing-file counting and the atomic rename abort.
- `gusu_cpp_highlighter_test`: lexical C/C++ roles, multi-line block comments, escaped strings,
  preprocessor, Unicode positions, raw-string protection, light/dark theme switching, and no
  document/undo mutation.
- `gusu_syntax_tree_test`: full parse, UTF-16/UTF-8 mapping with Chinese/emoji and incremental
  insertion/deletion.
- `gusu_tree_sitter_highlighter_test`: query roles, user-defined types, theme switching,
  edit/undo updates and no document mutation.
- `gusu_text_viewer_test`: line-number gutter visibility/margins and owner-keyed decorations;
  `gusu_cpp_editor_plugin_test` checks that a real C++ editor enables the gutter.
- `gusu_editor_test` / `gusu_document_test` also cover `applyTextEdits()` expected-text refusal,
  BOM/CRLF preservation, single-undo grouping and dirty state.

## 10. Limitations and non-goals

- Editing is single-cursor: there is no multi-cursor or column selection.
- One process serves one workspace; multi-root workspaces are not supported.
- Text files support UTF-8, UTF-16/UTF-32, Latin-1, the system locale codec and the legacy
  encodings exposed by Qt Core5Compat (GBK/GB18030, Big5, Shift-JIS, EUC-JP/KR, Windows-125x,
  ...). A BOM selects the encoding. Without a BOM, `SuTextEncoding::defaultForPath()` resolves
  the project path rule (first matching glob in table order), then the project encoding, then
  the workspace default; that value is the fallback for plain ASCII/empty files and the
  declared non-UTF-8 encoding, while strict UTF-8 is detected when it is UTF-8. A file that
  cannot be decoded opens read-only. The editor context menu offers Reopen/Save/Convert with
  Encoding, and the status bar shows the encoding and newline. New-file encoding, UTF-8 BOM and
  line ending are edited on the Editor preferences page. A project's File Encodings page edits
  the project encoding and an ordered JSON list of path rules (`gusu/editor/encoding/rules`);
  rules use the same glob syntax as Find in Files and the first match wins. A rule change
  applies when a file is opened or reloaded, not to already-open documents. Find in Files and
  Replace, VCS working-tree and history content, generic diff, SQL indexing, LSP companion and
  preview reads, CMake/Meson sync and include update use the same resolution (per-path or
  through a snapshot injected into worker threads). Build-system metadata parsed on build
  worker threads (Makefile/CTest files and CMake/Meson JSON) stays UTF-8. Build, run and
  toolchain-scanner output uses the Global **Tool output encoding** preference
  (`gusu/tools/encoding`); see [`build-system-design.md`](build-system-design.md) and
  [`run-design.md`](run-design.md).
- Unsaved buffers are not restored across sessions; a restored tab loads clean from disk. There
  is no crash recovery.
- Large-file behavior:
  - Documents beyond the language's syntax cap (128 KiB for the bundled languages) keep lexical
    highlighting driven by the viewport, fold through the brace/comment or indentation fallback,
    and have no syntax session.
  - Documents above 512 KiB skip the lexical occurrence scan.
  - Documents above 20,000 blocks ignore the global Fold All, Unfold All and comment-fold
    commands; local folding at the cursor still works.
  - Files above 32 MB open read-only. Files above 2 MiB are not synchronized with a language
    server.
- Language features, highlighting, folding, Outline, search, Problems, VCS decorations and
  settings are separate subsystems attached through the seams above; `core/editor` itself carries
  no language-specific policy.
