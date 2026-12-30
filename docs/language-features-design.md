# gusu Language Features Design

This document describes the language-intelligence features an editor obtains through
`SuLanguageService`: hover, go to definition, document symbols and the Outline, completion,
Find References, rename, formatting, quick fixes and semantic document highlights. The LSP
transport, session engine, diagnostics loop and provider contracts are described in
[`docs/lsp-design.md`](lsp-design.md); the reference result surface in
[`docs/search-design.md`](search-design.md); completion, rename and formatting behaviour and
their settings in [`docs/editor-usability-design.md`](editor-usability-design.md); and the
editor seams in [`docs/editor-design.md`](editor-design.md).

Audience: gusu core, app and plugin developers.

Related documents: [`docs/lsp-design.md`](lsp-design.md) (contract and diagnostics),
[`docs/editor-design.md`](editor-design.md) (editor seams),
[`docs/services-design.md`](services-design.md) (service host),
[`docs/outline-design.md`](outline-design.md) (Outline model and view),
[`docs/ide-feature-isolation.md`](ide-feature-isolation.md) (plugin ownership), and
`AGENTS.md` (current tree).

## 1. Scope

### 1.1 In scope

- The request half of `SuLanguageService`: hover, definition, document symbols and
  completion, plus completion resolve, references, semantic document highlights, rename,
  formatting and code actions, with typed results and request tokens.
- The viewer interaction primitives hover, completion and Ctrl+Click need.
- Hover over the symbol under the cursor.
- Go to Definition through a command and through Ctrl+Click.
- `textDocument/documentSymbol` and the language-neutral Outline view over each editor's
  Outline model.
- Completion with local prefix filtering, automatic triggers on `.`/`->`/`::` and after a
  configurable identifier prefix, a single-undo insertion and a completion resolve step.
- Find References and the reference-based Rename flow, both displayed through the generic
  Search Results service and panel.
- Formatting, quick fixes/code actions and semantic document highlights.
- A window-scope selection topic so the Outline can follow the current editor.

### 1.2 Out of scope

- Syntax highlighting, themes, diagnostic squiggles and diagnostic-first hover tooltips.
- Signature help and semantic tokens.
- Server trigger-character notifications, inline snippet editing (completion snippets are
  expanded to plain text), include-path completion and a dedicated completion preferences
  page (the automatic on/off and character threshold are controls on the existing C/C++ >
  Editor page).
- Incremental synchronization, clangd diagnostics for unopened headers and compile-database
  watching.
- Search Results grouping, navigation and Find in Files; those belong to the search
  subsystem.
- Changing `SuDocument`, the project layer or the diagnostics contract; the language
  features consume them.

### 1.3 References and the search surface

The user-visible value of Find References is mostly in the result surface: grouping by
file, ordering, deduplication, the tab title and navigation. Find in Files needs the same
surface, so gusu provides one generic Search Results service and panel, and Find References
is a producer of it. `SuLanguageService::requestReferences()` returns `SuLocation` values;
`SuLspEditorSupport` converts them into one `SuSearchResult` snapshot and shows it through
`SuSearchResultsService`. Rename uses the same result with a rewrite field, so the editor's
rename operation and Find References also share the same result set. See
[`docs/search-design.md`](search-design.md) for the panel contract.

## 2. Layers and ownership

| Layer | Location | Contents |
| --- | --- | --- |
| Generic language core | `core/lsp/` in `gusucore` | `SuLanguageService` request contract, request result types, `SuLspSessionService`, `SuLspConversions`, `SuLspEditorSupport` |
| Language service providers | `plugins/languages/cpp/clangd` (`gscppclangd`), `plugins/languages/rust/analyzer` (`gsrustanalyzer`) | Provider policy over the shared session engine: request JSON, result conversion, capabilities and language-specific discovery |
| C/C++ editor | `plugins/languages/cpp/cppeditor` (`gscppeditor`) | `SuCppEditor`, command handlers, `SuCppOutlineModel`/`SuCppOutlineProxyModel` |
| Rust editor | `plugins/languages/rust/rusteditor` (`gsrusteditor`) | `SuRustEditor`, command handlers, `SuRustOutlineModel` |
| Language-neutral Outline view | `plugins/outline/` (`gsoutline`) | `SuOutlineView` and its creator; follows the selection topic; shows the current editor's model; never requests symbols |
| Outline models | `core/common/` and `core/editor/` | `SuOutlineModel`/`SuOutlineProxyModel` and `SuLspOutlineModel` request lifecycle |
| Editor core | `core/editor/` | `SuTextViewer` primitives, `SuOutlineProxyModel` access, selection publishing |
| Editor/IDE contracts | `core/contracts/` | `SuSelectionKeys` (window topics and payload), `SuEditorActionIds` (language commands) |
| Plugin contracts | `plugins/contracts/` | `SuOutlineTypes` (stable Outline view type) |

Rules:

- `core/` contains no provider name, executable name, settings key or project-root policy.
  The request contract names no language.
- `gscppeditor` and `gscppclangd` stay separate plugins and never link to each other. The
  editor resolves `SuServices::get<SuLanguageService>()`; without a provider it still opens
  and edits, and the language commands are disabled or no-ops.
- `gsoutline` is language-neutral. It consumes the selection topic, `SuEditorService` and
  the editor's outline model only; it does not consume `SuLanguageService` and does not
  include any C++ header.
- A plugin never links another plugin. The Outline view reaches the current editor through
  `SuEditorService`, the editor owns its Outline model, and the model reaches the server
  through the language service contract.
- The Outline view is not a service. It is a view type created by a normal
  `QcwViewCreator`, like Problems and Console. Search Results is a service because editors
  reach it from a command without linking the view plugin.

## 3. Request contract

### 3.1 Result types

All positions and ranges stay in the zero-based LSP coordinate system.

```cpp
struct SuLocation
{
    QString path;      // absolute, clean, not canonicalized
    SuRange range;
};

struct SuHover
{
    QString text;
    bool markdown { false };
    SuRange range;
};

struct SuCompletionItem
{
    QString label;
    QString detail;
    QString insertText;     // the text to insert, snippet placeholders already expanded
    QString filterText;     // local prefix filtering; falls back to the trimmed label
    int kind { 0 };         // LSP CompletionItemKind (2 method, 3 function, ...)
    int cursorOffset { -1 };// caret position inside insertText, from the snippet's $0
    QJsonObject payload;    // the server's original item, sent back on completionItem/resolve
    QList<SuTextEdit> additionalTextEdits; // edits that accompany the item, such as a use statement
};

struct SuDocumentSymbol
{
    QString name;
    QString detail;
    int kind { 0 };     // LSP SymbolKind
    SuRange range;
    SuRange selectionRange;
    QList<SuDocumentSymbol> children;
};
```

`SuLocation`, `SuHover`, `SuCompletionItem`, `SuDocumentSymbol`, `SuDocumentHighlight`,
`SuWorkspaceEdit`, `SuCodeAction`, `SuTypeHierarchyItem` and their `QList` forms are declared
as metatypes; signals cross the plugin boundary only as Qt-visible values.

### 3.2 Methods and signals

`SuLanguageService` exposes request methods and their answer signals. Each request
returns a `quint64` token; `0` means the service could not schedule the request (no session,
session not ready, document not synchronized, unsupported). A non-zero token is unique for
the lifetime of the service instance.

| Method | Answer signal |
| --- | --- |
| `quint64 requestHover(const QString& path, const SuTextPosition& position)` | `void hoverReady(quint64 token, const SuHover& hover)` |
| `quint64 requestDefinition(const QString& path, const SuTextPosition& position)` | `void definitionReady(quint64 token, const QList<SuLocation>& locations)` |
| `quint64 requestDocumentSymbols(const QString& path)` | `void documentSymbolsReady(quint64 token, const QList<SuDocumentSymbol>& symbols)` |
| `quint64 requestCompletion(const QString& path, const SuTextPosition& position)` | `void completionReady(quint64 token, const QList<SuCompletionItem>& items)` |
| `quint64 requestCompletionResolve(const QString& path, const SuCompletionItem& item)` | `void completionResolved(quint64 token, const SuCompletionItem& item)` |
| `quint64 requestReferences(const QString& path, const SuTextPosition& position, bool includeDeclaration)` | `void referencesReady(quint64 token, const QList<SuLocation>& locations)` |
| `quint64 requestDocumentHighlights(const QString& path, const SuTextPosition& position)` | `void documentHighlightsReady(quint64 token, const QList<SuDocumentHighlight>& highlights)` |
| `quint64 requestRename(const QString& path, const SuTextPosition& position, const QString& newName)` | `void renameReady(quint64 token, const SuWorkspaceEdit& edit)` |
| `quint64 requestFormatting(const QString& path)` | `void formattingReady(quint64 token, const QList<SuTextEdit>& edits)` |
| `quint64 requestRangeFormatting(const QString& path, const SuRange& range)` | `void formattingReady(quint64 token, const QList<SuTextEdit>& edits)` |
| `quint64 requestCodeActions(const QString& path, const SuRange& range)` | `void codeActionsReady(quint64 token, const QList<SuCodeAction>& actions)` |

Shared signals:

```cpp
void requestFailed(quint64 token, const QString& reason);
void sessionReady(const QString& root);
```

- `requestFailed` is emitted for every token that was scheduled but cannot be answered:
  session stop, crash, startup failure, `didClose`, path change, client process death, or a
  malformed response. It is also the signal a caller uses to release UI state.
- `sessionReady(root)` is emitted after a session finishes its `initialize` handshake. A
  caller that got `0` during the handshake may retry once. The root names the directory the
  server was started in; a consumer that does not know its root may still use the signal as
  a nudge and let a second request return `0` again.
- `requestCompletionResolve` is optional: a service that does not resolve returns `0`, and the
  editor applies the item as-is.
- `requestRename` is part of the contract. The editor's Rename command is based on
  `requestReferences` and applies the result through the Search Results panel; see §5.7.
- Type-hierarchy requests (`requestTypeHierarchy`, `requestSupertypes`, `requestSubtypes`) are
  part of the same contract and are described in [`type-hierarchy-design.md`](type-hierarchy-design.md).

### 3.3 Tokens and pending requests

`SuLspClient` matches responses by a client-local token. The service adds a service-level
token namespace so a plugin never has to know which session answered:

- The service keeps one monotonically increasing counter and one pending map
  `serviceToken -> { session, clientToken, path, kind }`.
- `requestXxx()` picks the session for `path`, checks that the document is open and the
  session is initialized, sends the request through that session's client, and records the
  mapping. It returns `0` instead of sending when any precondition fails.
- A response from the client is looked up by `clientToken` inside that session and re-emitted
  with the service token. Responses with no pending entry are dropped.
- Stopping a session, a crash, `didClose(path)` and a path change reject every pending
  request that belongs to the session or path with `requestFailed(token, reason)`.
- Tokens are never reused. A late response after a rejection therefore cannot be mistaken
  for a newer request.

This keeps token uniqueness across sessions without changing `SuLspClient`'s contract. The
service may still give each client a disjoint numeric range; the pending map is the
authority either way.

### 3.4 Readiness and retry

The service does not queue requests:

- During a handshake a request returns `0`; the service does not hold it.
- `sessionReady(root)` tells consumers a session became ready. Consumers retry once:
  - the Outline model retries `requestDocumentSymbols()`;
  - hover and completion do nothing and wait for the next user gesture;
  - definition may retry on the next F12/Ctrl+Click.
- A startup failure is permanent for that session. Pending requests fail; there is no
  automatic retry loop.

Queueing is deliberately left out: it adds cancellation, ordering and timeout state for a
case the user can trigger again with one keystroke or click.

### 3.5 Staleness

Tokens are the first gate. The editor support adds a document-state gate so a late answer
does not apply to newer text:

- Hover: accept only when the token is current, the path is unchanged and
  `QTextDocument::revision()` equals the revision recorded at request time. Any edit
  invalidates the tooltip.
- Definition: accept when the token is current and the path is unchanged. A revision check
  is not required because navigation targets remain meaningful; a path change cancels the
  request.
- Completion: accept when the token is current, the path is unchanged, and the insertion
  prefix still starts at the recorded position. Local filtering then uses the current
  cursor; a selection or a cursor outside the prefix hides the popup.
- Document symbols (Outline): accept when the token is current and the path is unchanged.
  A model that changes path drops its rows, cancels its old token and requests again.
- References: accept when the token is current and the path is unchanged; an edit, path
  change, close, service detach or failure drops the token. Build a result only from live
  locations.
- Document highlights: accept when the token is current, the path is unchanged and the
  document revision equals the revision recorded at request time.
- Formatting: accept when the token is current, the path is unchanged and the document
  revision equals the request-time revision. A revision change rejects the answer and reports
  that the file changed while the request was in flight.
- Code actions: accept when the token is current and the path is unchanged; an edit cancels
  the request.

The diagnostic version gate is independent of this. Request staleness is not tied to the
diagnostic version; the two facts serve different consumers.

### 3.6 Capabilities

The initialize parameters advertise the client capabilities these requests use:

```text
textDocument.hover.contentFormat                  ["markdown", "plaintext"]
textDocument.definition.linkSupport               true
textDocument.documentSymbol.hierarchicalDocumentSymbolSupport true
textDocument.completion.completionItem.snippetSupport true
textDocument.completion.completionItem.documentationFormat ["plaintext"]
```

Dynamic registration is off. clangd runs with background indexing on by default, because
cross-file Find References depends on it; `--background-index=0` limits references to the
documents clangd has parsed. rust-analyzer adds `workspaceFolders`, workspace-edit
`documentChanges` and completion-item resolve support to the same initialize parameters.

## 4. Protocol conversion

`SuLspConversions` converts the protocol shapes to the contract types. All of them keep file
URIs local-file-only and paths absolute, clean and not canonicalized.

- `SuTextPosition textPosition(const QTextDocument* document, int characterOffset)`
  converts a `QTextDocument` character offset to a line and a UTF-16 column.
- `QList<SuLocation> locationsFromJson(const QJsonValue& value)` accepts a single
  `Location`, a `LocationLink` (`targetUri`, `targetRange`, `targetSelectionRange`), an
  array of either, and `null`; non-file URIs are dropped. Used by definition and references.
- `SuHover hoverFromJson(const QJsonValue& contents)` accepts a string, a
  `MarkupContent { kind, value }`, a `MarkedString` object or an array of them; joins the
  parts, sets `markdown` when any part declares markdown, and caps the text at 64 KiB.
- `QList<SuCompletionItem> completionItemsFromJson(const QJsonValue& value)` accepts a
  `CompletionList { items }` or a bare array. `insertText` is `textEdit.newText`, else
  `insertText`, else the trimmed label; `filterText` is the LSP `filterText` or the trimmed
  label. Snippet (`insertTextFormat: 2`) text is expanded to plain text: `${1:default}` keeps
  the default, `$1`/`${1}` disappear and `$0` becomes `cursorOffset`, so the raw function item
  carries `name(int a, ...)` without any inline-snippet engine. The editor support then reduces
  function/method/constructor items to the callable skeleton `name()` (see §5.5). The result is
  capped at 500 items before it reaches the popup.
- `QList<SuDocumentSymbol> documentSymbolsFromJson(const QJsonValue& value)` supports both
  hierarchical `DocumentSymbol` (recursive `children`, depth limit 64) and flat
  `SymbolInformation` (converted to top-level symbols). A missing `selectionRange` falls
  back to `range`; a node with an empty name but children is kept (anonymous namespaces); an
  empty-name leaf is dropped.
- `QList<SuDocumentHighlight> documentHighlightsFromJson(const QJsonValue& value)` reads the
  file-local occurrence array with the Text/Read/Write kind.
- `SuWorkspaceEdit workspaceEditFromJson(const QJsonValue& value)` reads either `changes` or
  `documentChanges`; `textEditsFromJson()` reads TextEdit arrays, and
  `SuLspConversions::diagnosticToJson()` converts a stored diagnostic for a code-action
  context.
- `QList<SuCodeAction> codeActionsFromJson()` reads action fields and an embedded workspace
  edit. A provider supplies a command handler that folds server commands into their edit;
  clangd maps `clangd.applyFix` and `clangd.applyTweak`. Command-only actions without a
  mapping are not offered.
- `typeHierarchyItemFromJson()`, `typeHierarchyItemsFromJson()` and
  `typeHierarchyItemToJson()` convert the type-hierarchy item, including its opaque `data`.

`SuLspProblems` and the provider diagnostics connectors keep their own conversion; language
answers never bypass them.

## 5. Viewer and editor support

### 5.1 SuTextViewer primitives

The viewer stays file-agnostic; the additions are presentation primitives only:

```cpp
virtual int positionAt(const QPoint& viewportPosition) const = 0;
virtual QWidget* inputWidget() const = 0;
virtual QWidget* viewportWidget() const = 0;
virtual QRect cursorRect() const = 0;
```

- `positionAt()` takes a point in the viewport's coordinate system and returns a document
  character offset, clamped to the document.
- `cursorRect()` returns the cursor rectangle in the viewport's coordinate system; a caller
  maps it with `viewportWidget()->mapToGlobal()` for popup placement.
- `inputWidget()` is the widget that receives key events (the `QPlainTextEdit` in the
  current implementation); `viewportWidget()` is the widget that receives mouse and tooltip
  events.
- `SuPlainTextViewer` implements all four by forwarding to its wrapped `QPlainTextEdit`
  (`cursorForPosition`, the edit, `viewport()`, `cursorRect()`).

These four are enough for hover, completion and Ctrl+Click. Extra selections, squiggles,
screen-coordinate mapping and language logic stay out of the viewer.

### 5.2 SuLspEditorSupport

`SuLspEditorSupport` is the single owner of request state and generic language UI for one
document:

```cpp
SuLspEditorSupport(SuDocument* document, SuTextViewer* viewer = nullptr,
                   QObject* parent = nullptr);
```

- The viewer may be null for a headless/sync-only support; without it the class still
  synchronizes the document but installs no event filters and shows no UI.
- `documentOpened()`, `documentSaved()`, `documentPathChanged()` and `documentClosed()` drive
  the document synchronization lifecycle. Opening, path changes and closing also cancel
  pending UI requests and hide the tooltip/popup.
- The class keeps one token and one path/revision per request kind (hover, definition,
  completion, references, formatting, code actions, document highlights) and drops answers
  that fail the checks in §3.5.
- It installs event filters on `inputWidget()` and `viewportWidget()`:
  - `ToolTip` on the viewport: hover;
  - `Ctrl+LeftButton` on the viewport: definition at the clicked position;
  - `MouseMove` on the viewport: refresh the Ctrl+hover hyperlink affordance (mouse tracking
    is enabled on the viewport because `QPlainTextEdit` leaves it off by default);
  - `KeyPress`/`KeyRelease` Ctrl on the input: show/clear the Ctrl+hover affordance before the
    pointer moves;
  - `KeyPress` on the input: completion navigation and acceptance while the popup is open;
  - `FocusOut`: clear the hover affordance and invalidate the pending request; hide the
    completion popup and the hover tooltip only after a short grace period finds that the focus
    really moved away. A transient focus loss (the non-activating popup or a window-activation
    change) keeps both.
- Teardown order is part of the contract: the support removes its event filters before the
  viewer is destroyed. The language editor deletes the support before `SuTextEditor` deletes
  the viewer; the support must not rely on the viewer outliving it.
- `SuTextEditor` provides a protected `textViewer()` accessor so a language editor can
  construct the support with both halves. `SuTextEditor` itself remains language-neutral
  and does not create a support.

### 5.3 Hover

- Hover is triggered by the viewer's tooltip handler on the viewport; it is not prefetched on
  mouse move.
- While Ctrl is held over an identifier, `MouseMove`/`KeyPress` underline that identifier with
  the palette link color and switch the viewport cursor to a pointing hand. The decoration and
  cursor are restored on Ctrl release, pointer leave, focus loss, scrolling or an edit.
- The position under the mouse is converted with `positionAt()` and
  `SuLspConversions::textPosition()`.
- The support requests hover and records token/path/revision plus the identifier range under the
  pointer, and shows the answer only when the checks pass. Hover is anchored to that range, not
  the exact caret: a pending request or a cached answer for the same range is reused (and the
  cached tooltip is shown again if Qt hid it) instead of hidden and re-requested, so moving
  anywhere inside one symbol neither cancels nor regenerates the tooltip. Moving to another
  symbol replaces it.
- Content: markdown is converted to HTML with a local `QTextDocument` (`setMarkdown()` then
  `toHtml()`), capped at 64 KiB; plain text uses `Qt::convertFromPlainText()`. An empty
  answer shows nothing.
- Diagnostics are painted by `SuEditorProblems`, not by the language support. Tooltip
  handlers are arbitrated by the viewer; the Problems projection registers at a higher
  priority, so a diagnostic takes the hint before a hover is requested. A hover tooltip never
  replaces a diagnostic tooltip.
- Read-only and >2 MiB documents are not synchronized, so requests for them return `0` and
  hover is a no-op.

### 5.4 Go to Definition

- F12 and Ctrl+Click both request definition at the cursor/clicked position.
- `0` locations: no-op. `1` location: navigate directly. More than one: show a small menu
  at the cursor with up to 10 entries labeled `file:line:col` (full path as the action
  tooltip); choosing one navigates.
- Navigation centers the target line vertically when the document allows it:
  - same path: `editor->revealPosition(position, /*center=*/true)`;
  - another path: `SuEditorService::openFileAt(editor, path, line + 1, character + 1,
    /*center=*/true)`, with the editor as origin so the tab lands in the same window.
- Non-file URIs are dropped by `locationsFromJson()`. Files outside the project are allowed
  because the contract is an absolute path.
- Ctrl+Click consumes the press when the control modifier is down, sets the cursor to the
  clicked position, and requests; a plain click is untouched.

### 5.5 Completion

- Completion is available manually through Ctrl+Shift+Space and automatically on member/scope
  access and after an identifier prefix. Manual Ctrl+Shift+Space works regardless of the automatic
  switch.
- The support reads `SuEditorSettings` (`completion/auto`, default on; `completion/minChars`,
  default 3) and subscribes to `app/gusu/editor/settingsChanged`, so a preferences change
  reaches open editors immediately.
- Automatic triggers:
  - `.`, `->`, `::` request immediately after the operator. A numeric dot (`1.`, `1.5.`),
    `...` and the first half of a two-character operator do not trigger.
  - an identifier prefix of at least `completionMinChars` characters requests after a 150 ms
    typing pause; prefixes must start with a letter or `_`, so numbers do not trigger;
  - only a printable `KeyPress` can start an automatic request, so paste, undo/redo,
    programmatic edits and auto-pair insertion do not pop the list;
  - while the same prefix is in flight or on screen, typing filters locally; a new operator
    or a subsequent pause starts a new request. Escape and non-identifier characters cancel the
    pending request along with the popup.
- `SuClangdService::requestCompletion()` flushes a debounced `didChange` before sending the
  request, because an automatic request can arrive right after the keystroke that changed
  the text.
- On Ctrl+Shift+Space the support requests completion at the cursor. `0` means the server is not
  ready; nothing pops.
- The popup is focusless so the editor keeps the keyboard. It is positioned from
  `cursorRect()` mapped to global coordinates and adjusted to stay on screen.
- Local filtering: the prefix is the identifier text immediately before the cursor (letters,
  digits and `_`), not the whole block. Items whose `filterText` (or trimmed label) starts
  with the prefix, case-insensitively, are shown; the list is capped at 200 rows. Filtering
  happens on every edit while the popup is open; no server round trip is made.
- Keys: Up/Down and PageUp/PageDown move, Enter/Tab accept, Esc hides, a mouse click accepts a row. Accepting
  replaces the prefix with `insertText`, uses one `QTextCursor` edit block so the whole
  insertion is a single undo, and does not immediately reopen the popup. Function, method and
  constructor items insert a callable skeleton: the name (with any qualification or template
  arguments) followed by `()`. The server's parameter list is not inserted — the popup detail
  column shows the signature — and no trailing `;` is inserted, because the call may be part of an
  expression such as `if (foo())` or `return foo()`.
- Acceptance may call `requestCompletionResolve()` before applying the item. When the
  server advertises resolve support, rust-analyzer supplies an auto-import `use` statement
  as `additionalTextEdits` on `completionItem/resolve`; the support waits up to 700 ms for
  the answer and then applies any returned edits together with the insertion in the same
  undo step. A failed, late or superseded resolve falls back to the plain insertion, so
  accepting a completion never depends on the resolve answer.
- Lookahead before accepting: the support reads at most `insertText.size()` characters after the
  replaced range and keeps the longest suffix of `insertText` that is also a prefix of that
  text. Only the missing head is inserted; the caret moves over the tail the buffer already had,
  so nothing is duplicated, nothing after the caret is deleted, and the whole acceptance is
  still one undo step.
  `#include <QFr|>` accepts `QFrame>` as `#include <QFrame>` rather than `#include <QFrame>>`,
  and `mFo|Edit` accepts `mFontEdit` as `mFontEdit` rather than `mFontEditEdit`.
- Caret on acceptance: with an overlap the caret lands after the inserted head plus the
  pre-existing tail; without one it follows the item's `cursorOffset` when the answer supplied
  one, else it stays after the inserted text. A callable with no parameters (the original
  `insertText`, else the label/detail signature, shows `()` with only whitespace between the
  parentheses) puts the caret after the closing paren. A callable whose arguments were stripped,
  and a bare name that carries no parenthesis evidence at all, keep the caret between the
  inserted parentheses so the next keystroke types the argument.
- The popup hides on a real focus change (after a short grace period, so a transient
  window-activation change or a focusless turn does not close it), scroll, a cursor that leaves
  the prefix, a selection, a path change, service detach, document close, or an empty filtered
  list. Replacing its rows while it is visible updates the model with painting suspended, so
  narrowing the list on a keystroke does not blink the popup. Leaving the
  editor viewport does not hide it: moving the mouse onto a row leaves the viewport first.
- `SuCompletionPopup` lives in `core/editor` next to the other editor widgets. It is a
  `QFrame` with a focusless `QListView`, receives labels/details from the support and knows
  nothing about LSP or files; the support filters `SuCompletionItem` and maps it to the rows.

### 5.6 References

- Find References (Shift+F12) requests `textDocument/references` at the cursor with
  `includeDeclaration = true`; only one references request is in flight per support.
- The title names the identifier at the cursor. The support steps left over punctuation
  (`(`, `)`, `*`, ...) to find the nearest identifier, so the title does not read
  `Found references: ()`; invoking on whitespace still runs the request with the bare title.
- A request that cannot be scheduled shows an information notification and leaves the current
  result untouched. A successful answer drops any location whose file neither exists on disk
  nor is open in an editor, then drops locations inside an open project's build output; the
  hidden count is appended to the title.
- Each surviving location becomes one `SuSearchMatch` with its project-qualified display path
  and the source line (from the open buffer when there is one, otherwise from disk). The
  result is a snapshot shown through `SuSearchResultsService`; it is not refreshed
  automatically. If the search results service is unavailable, the support shows a warning.
- Build output is derived from the build service for every configuration of every open
  project. A location in a generated `moc_*.cpp` therefore disappears from the result, and a
  rename based on the same result does not rewrite it.
- Cross-file answers depend on clangd's background index. The first query while the index is
  still building can be partial; with `--background-index=0` the answer is limited to the
  files clangd has parsed.

### 5.7 Rename

- Rename Symbol (F2) calls `SuLspEditorSupport::renameSymbol()`, which issues the same
  references request with a Rename transform and starts the Search Results panel with a
  `Rename to:` field. The editor does not send `textDocument/rename`; that request remains
  part of the language-service contract.
- The panel prefills the current symbol and the language's identifier pattern. Applying a
  name validates every file and every occurrence before writing anything: a stale occurrence,
  an unreadable file or a read-only file aborts the whole rename. Open buffers change as one
  undo step and stay unsaved; closed files are written through `SuDocument` and keep their
  BOM/newline convention.
- The references request opens the header/source companion for the duration of the query
  when it is not already open and waits for its parse, so a rename in a header includes the
  source even when the background index has not reached it. The companion is closed
  afterwards; an editor that already has the file open is not replaced.
- There is no preview or diff step beyond the result list. Constructor/destructor names and
  override chains are not rewritten specially by the reference-based rename; a
  `prepareRename`-based path would be needed for that.

### 5.8 Formatting

- Format (Ctrl+Shift+I) sends `textDocument/formatting` with the editor's tab width and
  insert-spaces setting, or `textDocument/rangeFormatting` for the current selection. Without a selection it formats
  the whole document.
- The session flushes a debounced `didChange` before sending the request, so the server
  answers for the text under the cursor. The support records the document revision at request
  time; if the revision changed, it rejects the answer and reports that the file changed
  while the request was in flight.
- Returned edits are applied through the expected-text path, all or nothing. A stale mapping
  is reported with the edit/match/applied counts and nothing is written. Zero-length insertion
  edits are supported. When edits are applied, the support emits
  `formattingFinished(true, changed)`; a cancelled or failed in-flight request emits
  `formattingFinished(false, false)`.
- Formatting has no preview or diff step, and the style comes from the project's
  `.clang-format` with the clangd fallback preset from the language-service page. Format on
  save is a post-save handshake: the first save writes the unformatted text, formatting runs,
  and a second save writes the formatted buffer when edits were applied.

### 5.9 Code actions

- Code Actions (Ctrl+.) requests `textDocument/codeAction` for the cursor or the current
  selection. The session flushes a debounced change first and sends the document diagnostics
  that overlap the range as request context, or all of the document's diagnostics when none
  overlap. A server can therefore offer the matching quick fix even when the caret sits just
  outside a diagnostic.
- Only actions carrying a workspace edit are shown. The server's preferred action is bold.
  Choosing an action applies its workspace edit through the same open/closed-file path as
  rename; a stale edit reports that the file changed.
- clangd's command-form actions (`clangd.applyFix`, `clangd.applyTweak`) are folded into their
  workspace edit by `SuClangdService`; arbitrary command-only actions are not shown. When no
  applicable action is returned, the support reports how many actions the server returned and
  how many carried edits. An edit cancels a pending code-action request.

### 5.10 Document highlights

- The editor's instant occurrences are file-local. With a synchronized language service the
  support requests `textDocument/documentHighlight` for the identifier under the cursor after
  a 150 ms debounce, and uses the returned Text/Read/Write ranges; without semantic support
  the editor keeps its language-agnostic lexical scan. A document above the lexical cap uses
  the semantic path when the service is available.
- The support accepts an answer only when the token is current, the path is unchanged and the
  document revision matches the request-time revision. Moving the caret, an edit, a path
  change, a service detach, failing to identify an identifier or losing the service emits an
  empty occurrence set.
- These occurrences are local to the support's document; Find References across files is the
  separate Search Results operation in §5.6.

## 6. Selection topic

### 6.1 Contract

`core/contracts/SuSelectionKeys.h` defines a window-scope topic:

```text
topic:  win/gusu/selection/text
kind:   gusu/text
keys:   kind, path, position, anchor, revision
```

- `kind` names the vocabulary; unknown kinds are ignored by consumers.
- `path` is the absolute file path of the current text.
- `position` and `anchor` are zero-based `QTextDocument` character offsets.
- `revision` is `QTextDocument::revision()` at publication time. It is a best-effort stale
  marker, not an LSP document version and not a diagnostic version. A reload or a new
  document may reset it; consumers that cache derived data must also compare the path and
  treat a path change as a new subject.

`SuSelectionKeys::CurrentEditorTopic` (`win/gusu/editor/current`) is the activation-only
companion: it carries only `path`, and is published when an editor becomes the window's current
view and when its path changes, not on cursor moves or edits. The Outline follows
`SelectionTopic` because it follows the cursor; Project view's Link with Editor uses
`CurrentEditorTopic` so it does not scroll on every cursor move.

The topic is window-scoped because a selection belongs to one window; two windows must be
able to show different editors and Outlines at the same time. `QcwView::subscribeWindowTopic()`
is the consumer API, so a view follows attach/move/detach and window teardown without caching
a window or a topic service.

### 6.2 Publication and clearing

`SuTextEditor` owns publication, through a private helper:

- Only the window's `currentView()` publishes a non-empty payload.
- Publish on Show (deferred with `QTimer::singleShot(0, ...)` because the window finishes
  making the view current after the show event), on cursor/selection/text changes, on
  document path change and after `openPath()`.
- On Hide or close, publish an **empty payload** (`publish(topic, {})`) instead of
  `clear()`. `QcwTopicService::clear()` does not notify subscribers, which would leave the
  Outline showing stale symbols. An empty map is a valid state and reaches subscribers.
- When an editor hides because another editor became current, do not overwrite the newer
  editor's payload: publish the empty state only when this view is still the window's
  current view (or when there is no current view).
- Publishing is guarded against teardown: no window, no topic service or no path means
  publish the empty state (or skip if the window is already gone), never dereference a
  cached window.
- `QcwView::subscribeWindowTopic()` replays the current payload on attach, so a late Outline
  sees the current selection without an extra query.

### 6.3 Consumers

The Outline view consumes the topic to learn which editor is current and to follow the
cursor: it resolves the editor, installs its Outline model and maps `position`/`anchor` through
the model's proxy. The revision is informational only. Project view consumes the activation
companion for Link with Editor.

The selection topic is not used for:
- result panels (they do not publish selection, so they cannot make the editor chase them);
- opening another file (definition/references navigation goes through the editor service;
  same-file definition reveals directly);
- language-server state (that is the request token, not the topic).

## 7. Outline

The Outline is a model/view pair. Each editor owns its Outline model; the single Outline view
shows the current editor's model. See [`outline-design.md`](outline-design.md) for the full
model, filter and view contract.

### 7.1 View type and view

- Stable view type: `gusu.SuOutlineView`, in `plugins/contracts/SuOutlineTypes.h`.
- `plugins/outline/` (`gsoutline`) provides `SuOutlineView : SuTreeView` and its creator. The
  creator is a per-window singleton like the Problems view.
- `SuOutlineView` subscribes to `SuSelectionKeys::SelectionTopic` in its constructor. On a
  payload it shows the empty state for an empty payload, a non-text kind or a path without an
  editor; otherwise it resolves the editor with `SuEditorService::editorForFile(path)`, takes
  `editor->outlineModel()`, detaches the previous model, installs the new model/proxy through
  `SuTreeView::setModels()`, activates it and refreshes it.
- It maps `position` (with `anchor` as fallback) through the proxy, expands ancestors and
  selects/scrolls to the row. A current-row change reveals the symbol in the editor; the view
  never publishes the selection topic.
- The top-right toolbar carries the inherited Expand All, Collapse All and Filter actions.
  Expansion state and the text filter belong to `SuTreeView`; the language proxy offers the
  kind/access/macro filter list.
- The view never requests symbols, never touches `SuLanguageService`, and includes no
  language-plugin header. Without an editor service or model it shows the empty model installed
  by its creator.

### 7.2 Model contract

- `SuOutlineModel` holds the rows; `SuOutlineProxyModel` is the view-facing model with kind
  filters and document-offset mapping. A language subclasses the proxy to supply its filter
  list and source model.
- The editor owns the proxy and source model. `SuEditor::outlineModel()` returns the proxy or
  `nullptr`; `SuTextEditor` creates it lazily through `createOutlineModel()` (default `nullptr`)
  and deletes the proxy before the document. The source model is parented to the proxy.
- Rows answer display text, icon, tooltip, filter keys, a navigation offset and a covered
  range. The C++ model extends the covered range over a contiguous leading comment block so a
  cursor in a member's doc comment selects that member rather than its class.
- `SuLspOutlineModel` owns the shared `textDocument/documentSymbol` lifecycle: a 250 ms
  debounce, token and path gating, a row fingerprint that avoids rebuilding when the answer
  describes the same symbols, and one retry after `sessionReady`. It requests only while the
  Outline view shows it. A language subclass supplies `applySymbols()` and the fingerprint; a
  syntax-tree model can override `clearSymbols()`/`documentChanged()` and
  `keepsRowsOnFailure()` so a missing server never blanks its rows.
- A path change drops the rows and requests for the new path. A failed request clears the rows
  unless the model keeps a syntax fallback. An unchanged answer causes no reset, no expansion
  change and no selection jump.

### 7.3 Language models

- C/C++: `SuCppEditor::createOutlineModel()` returns `SuCppOutlineProxyModel` over
  `SuCppOutlineModel`. The model requests `documentSymbol` from the clangd service; it derives
  access and macro filters from the tree-sitter metadata and displays declaration-style row
  text from clangd's detail. Its fingerprint includes the resolved access and macros.
- Rust: `SuRustEditor::createOutlineModel()` returns the Rust proxy over
  `SuRustOutlineModel`. The model requests `documentSymbol` from the rust-analyzer service
  and rebuilds syntax-tree rows as a fallback when the server is unavailable, fails or
  answers empty; semantic rows replace the fallback rows when they arrive.
- Cursor following and navigation stay in the Outline view: the proxy maps offsets to rows
  and back, and the view selects and reveals the row's offset in the editor. Outline models
  never write to the editor.

### 7.4 Perspective wiring

- The C++ and Rust main and debug perspectives create the Outline view with
  `getOrCreateView(gusu.SuOutlineView)` and add it to `SuNamedFolders::Right`.
- The right folder exists and is hidden when empty; placing the view makes it
  visible. The existing splitter sizes are unchanged.
- The view type is written into the saved layout, so the plugin must stay loaded for a saved
  session to restore the tab. Removing `gsoutline` loses the tab, not the window.

## 8. Commands and shortcuts

`core/contracts/SuEditorActionIds.h` defines the language-command ids:

```text
gusu/Edit/definition      Go to Definition      F12
gusu/Edit/references      Find References      Shift+F12
gusu/Edit/typeHierarchy   Open Type Hierarchy  F4
gusu/Edit/completion      Completion           Ctrl+Shift+Space
gusu/Edit/rename          Rename Symbol        F2
gusu/Edit/codeActions     Code Actions...      Ctrl+.
gusu/Edit/formatDocument  Format               Ctrl+Shift+I
```

- `SuWindow` registers the `QcwCommandInfo` metadata and the `QcwContribution` entries that
  place these commands in the `Edit` menu. They are application commands, not language
  commands; the handler comes from the current view through
  `QcwView::commandHandlers()`.
- `SuCppEditor` and `SuRustEditor` override `commandHandlers()` to add handlers for these
  ids, backed by the same support methods the shortcuts use.
- `SuTextEditor` (and therefore the generic editor) registers no handler for these ids. The
  command stays visible but disabled/greyed out when the current view has no language
  support; a no-op handler is not installed.
- Ctrl+Click is not a command; it is an event-filter gesture on the viewer.
- The C++ and Rust editors append the same commands to their context menus; the shortcut shown
  there is read from the owning window's command action, so a user binding is not contradicted.
  Rename and Format are disabled for read-only documents.

## 9. Lifecycle and edge cases

- **Application shutdown**: services are stopped and destroyed before QCW destroys windows
  and tabs. `SuLspEditorSupport` keeps a `QPointer<SuLanguageService>` and becomes inert when
  the service goes; it must not dereference a destroyed service while answering a pending
  request or showing UI. The Outline model resolves its service at request time and stops
  requesting when it is gone.
- **Support vs viewer**: the language editor deletes the support before the text editor
  deletes the viewer. The support removes its event filters in its destructor. The editor
  deletes its Outline proxy before the document; the Outline view only borrows the model.
- **Session stop/crash**: pending requests fail with `requestFailed`; hover and completion
  hide; the Outline clears semantic rows unless the model keeps a syntax fallback. A restart
  re-sends open documents; a model that received token `0` retries once when `sessionReady`
  fires.
- **Save As / project rename / move**: the editor's path changes, the support closes the old
  document and opens the new one, the selection topic publishes the new path, and the Outline
  model drops its rows and requests again for the new path. Completion/hover state is
  dropped.
- **Read-only and large files**: read-only documents and documents above 2 MiB are not
  synchronized; requests return `0`, so no language UI appears. The editor remains usable.
- **No language provider**: the C++ and Rust editors still open, edit and save. The support
  has no service, requests return `0`, the language commands are disabled, and the Outline
  shows the empty model (or the Rust syntax-tree fallback).
- **Multiple windows**: the selection topic is per window; the editor service's origin rule
  puts definition targets in the requesting window; each window has its own Outline and
  Type Hierarchy views.
- **Session restore**: the Outline tab restores by view type. The editor's Outline model is
  created lazily when the restored editor is first followed.
- **No current editor**: the selection topic is empty (or absent), the Outline shows the
  empty model, and language commands are disabled.

## 10. Tests

| Test | Coverage |
| --- | --- |
| `gusu_lsp_conversions_test` | `textPosition`, Location/LocationLink arrays, hover contents shapes, CompletionList/array and filter text, hierarchical/flat document symbols, empty names, selectionRange fallback, document highlights and workspace-edit conversions |
| `gusu_lsp_editor_support_test` | Hover token/revision/path gating; definition token/path gating and same-file reveal; references, formatting and code-action state; no viewer means no UI; event-filter teardown |
| `gusu_lsp_client_integration_test` | Hover, definition, documentSymbol, completion, resolve, references, rename and formatting round trips; service tokens; pending rejection on `didClose`/session stop |
| `gusu_lsp_crash_test` | Crash/restart behavior; the service rejects pending requests on every session stop path |
| `gusu_editor_test` | `positionAt(QPoint)`, `cursorRect()`, input/viewport widgets against real text geometry |
| `gusu_selection_topic_test` | Publish only while current; cursor/selection/text/path updates; empty payload on tab switch/removal; no clobber when another editor is current; revision follows the document |
| `gusu_outline_view_test` | Plugin loads; creator registered; follows selection and forwards position/anchor; empty model for empty selection; model replacement and destruction; no language service use |
| `gusu_lsp_outline_model_test` | Debounce, active-only requests, path change, token gating, fingerprint suppression and the single retry after `sessionReady` |
| `gusu_cpp_outline_test` | C++ Outline rows, hierarchy rendering, access/macro metadata, cursor-to-symbol mapping and navigation position |
| `gusu_cpp_outline_clangd_test` (real clangd, skip 77) | The real editor/model against `SuBoolUtils.h`: the struct's `asBool` child is rendered, which also covers the `project()` CMakeLists root rule |
| `gusu_cpp_editor_plugin_test` | `gscppeditor` produces an Outline model, provides the command handlers and works without a language service |
| `gusu_rust_lsp_outline_test` | Rust Outline semantic rows and the syntax-tree fallback |
| `gusu_completion_test` | Popup filtering, Enter/Escape handling, single-undo insertion, hide rules, automatic word/member triggers, the settings switch, accept lookahead (no duplicated `>`/identifier tail), the callable caret rules (arguments, no arguments, bare name) and completion resolve edits |
| `gusu_clangd_integration_test` (skip 77 if absent) | Real clangd hover, definition, documentSymbol, completion, references, rename, formatting and document highlights |
| app smoke / plugin test | `gusu_app_startup` starts the real application; `gusu_outline_view_test` loads `gsoutline`; perspectives are wired to create the view |

## 11. Acceptance

- Hover shows documentation or signature information for the symbol under the cursor.
- Go to Definition opens the target file and places the cursor at the definition; same-file
  and Ctrl+Click work.
- The Outline follows the current editor and lists its symbols; it clears when no editor is
  current.
- Completion inserts the selected item with a single undo and filters locally.
- Find References shows a live-location snapshot in the Search Results panel; Rename applies
  the same result set only after validating every file and occurrence.
- Formatting applies its edits through the expected-text check or reports a stale answer
  without writing; a code action applies its workspace edit or reports that it could not be
  applied.
- The language features add no change to `SuDocument`, the project layer or the diagnostics
  contract.

## 12. Limits and design notes

- **Clangd completion volume**: clangd can return hundreds of items. The conversion and
  popup cap them; the exact caps (500 conversion, 200 rows) are implementation constants,
  not contract.
- **Markdown conversion**: `QTextDocument::setMarkdown()` covers the common clangd output;
  unknown markup degrades to readable text. The 64 KiB cap protects the UI.
- **QTextDocument revision resets**: the selection topic documents this; hover strictness is
  within one document lifetime and support clears on path change.
- **Command registration**: `SuWindow` registers generic editor commands; the C++ editor
  provides handlers. A language editor that does not offer a command returns no handler and
  the command is disabled.
- **Outline model memory**: each editor keeps its Outline model for its lifetime; switching
  the Outline view between editors reuses each editor's model.
- **`sessionReady` scope**: the signal names a root, but the Outline model does not know its
  root; it retries once and accepts a second `0`. A per-path readiness query is not part of
  the contract.
- **References are a snapshot**: results are not refreshed when files change after the query,
  and generated build output is excluded rather than displayed.
