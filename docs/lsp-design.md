# gusu LSP Design

This document describes the language-service design: how an editor opens a document, a
provider synchronizes it with a language server, diagnostics reach the Problems store, and
language requests use the same session and token machinery. The per-feature UI and request
flows are described in [`language-features-design.md`](language-features-design.md), the
reference result surface in [`search-design.md`](search-design.md) and the Type Hierarchy
view in [`type-hierarchy-design.md`](type-hierarchy-design.md).

Related documents: [`docs/editor-design.md`](editor-design.md) (editor seams),
[`docs/services-design.md`](services-design.md) (service host and connectors),
[`docs/ide-feature-isolation.md`](ide-feature-isolation.md) (language plugin
responsibilities), [`docs/rust-language-design.md`](rust-language-design.md) (rust-analyzer
provider) and `AGENTS.md` (current tree).

## 1. Layering and ownership

The implementation is split in three layers. No layer is a substitute for another.

| Layer | Location | Contents |
| --- | --- | --- |
| Generic LSP core | `core/lsp/` in `gusucore` | `SuLanguageService` contract, `SuLanguageTypes`, `SuLspSessionService` (sessions, document sync, requests, diagnostics gating, restart), `SuLspTypes`, `SuLspFrameParser`, `SuLspClient`, `SuLspConversions`, `SuLspEditorSupport`, `SuLspProblems` |
| Language service provider | `plugins/languages/cpp/clangd` (`gscppclangd`) | `SuClangdService` (the policy hooks: executable, arguments, compile-database discovery, language id, header companion, clangd code-action commands), `SuClangdRootDiscovery`, `SuClangdSettings`, `SuClangdProblemsConnector` |
| Language service provider (Rust) | `plugins/languages/rust/analyzer` (`gsrustanalyzer`) | `SuRustAnalyzerService` on the same session engine: executable/arguments, Cargo toolchain environment, Cargo root discovery, `rust` language id, initialization options, closed-file diagnostics policy; see [`rust-language-design.md`](rust-language-design.md) |
| C/C++ editor | `plugins/languages/cpp/cppeditor` (`gscppeditor`) | `SuCppEditor`, `SuCppEditorCreator`, suffix claims, view type `gusu.SuCppEditor` |
| Rust editor | `plugins/languages/rust/rusteditor` (`gsrusteditor`) | `SuRustEditor`, file-type claim, view type `gusu.SuRustEditor` |
| Language service provider (Python) | `plugins/languages/python/analyzer` (`gspythonanalyzer`) | `SuPythonAnalyzerService` on the same session engine: environment-first tool lookup (Env -> PATH -> uvx) for basedpyright/pyright/pyrefly/ty, project-interpreter `pythonPath` through `workspace/configuration`, Python root discovery and closed-file diagnostics; see the devlog design `devlog/gusu-python-ide/design.md` |
| Python editor | `plugins/languages/python/pythoneditor` (`gspythoneditor`) | `SuPythonEditor`, file-type claim (`py`/`pyi`), view type `gusu.SuPythonEditor` |

Rules:

- `core/` knows only the `SuLanguageService` interface and protocol-shaped data. It contains
  no provider name, executable name, settings namespace or project-root policy.
- The generic LSP files live in `core/lsp/`; `SuLspSessionService` is the provider-neutral
  session engine and a provider subclasses it instead of reimplementing process, document and
  request handling.
- `gscppsupport` stays reserved for C/C++ preferences pages. It does not provide the language
  service.
- `gscppeditor` and `gscppclangd` are separate plugins and do not link to each other. The
  editor resolves `SuServices::get<SuLanguageService>(SuLanguageIds::Cpp)`; when the provider is
  absent, the editor opens, edits and saves without diagnostics. Providers register under
  a language key (see `docs/services-design.md` §9.2), so clangd and rust-analyzer can be loaded
  in one process.
- The service provider is registered Eager by `gscppclangd` in
  `doRegisterContributions()`. `SuLspSessionService::start()` calls the provider's `prepare()`
  (settings) and hooks project lifecycle; no language-server process starts until the first
  document is opened.
- `SuLspEditorSupport` holds a `QPointer<SuLanguageService>`. Application shutdown stops and
  destroys services before QCW destroys the windows and tabs, so an editor outlives its
  language service; the support becomes inert instead of calling a destroyed service.

`SuLanguageService` is a `QObject` plus `SuService`. It exposes document synchronization and
`diagnosticsPublished`, plus the hover, definition, document-symbol, completion, completion
resolve, references, document-highlight, rename, formatting, code-action and type-hierarchy
requests with their answer signals and the shared `requestFailed`/`sessionReady` signals. The
editor consumes the file-local `textDocument/documentHighlight` answer, with the
Text/Read/Write kind, instead of its lexical scan when a provider is available.
`gusu_lsp_editor_support_test` covers the debounce/token/stale handling and
`gusu_clangd_integration_test` covers the real answer (including the exclusion of comment and
string copies of the word).

## 2. C++ editor plugin

- View type: `gusu.SuCppEditor`, in `plugins/contracts/SuEditorViewTypes.h`.
- Claims `c, cc, cpp, cxx, c++, h, hh, hpp, hxx, h++, inl, ipp, tpp`; the generic editor
  remains the default for unclaimed files.
- An extension-less header is claimed by content, not by a suffix: the creator registers
  `SuFileType::contentScore`, the registry reads at most 8 KiB and runs it only when the path
  has no suffix. The probe accepts an include-like path with one strong signal, or two
  independent signals anywhere (`#pragma once`, an include guard, `#include`, `namespace`,
  `template<`, `extern "C"`, `std::`), and rejects a shebang. This is what routes `<vector>`,
  `<QString>` and `Eigen/Core` to `SuCppEditor` instead of the generic editor.
- `SuCppEditor` subclasses `SuTextEditor` and translates language-neutral document lifecycle
  hooks into `SuLspEditorSupport` calls. Highlighting, folding and the Outline model are
  separate editor features that use the same language service.
- `SuTextEditor` provides protected virtual hooks (`documentOpened`, `documentSaved`,
  `documentPathChanged`) and a protected `textDocument()` accessor. The hooks carry no LSP
  types; closing is handled by the plugin-owned support object's destructor.

## 3. Root discovery

`SuClangdRootDiscovery` starts at the document's directory and does not search above the
containing project. The containing project is the longest project location that is a prefix
of the document path. Without a project, the search runs to the filesystem root.

At each directory, in order:

1. `compile_commands.json` — root and compile-commands directory are that directory;
2. `compile_flags.txt` — root is that directory;
3. `build/compile_commands.json` — root is the parent, compile-commands directory is `build`;
4. `.clangd` — root is that directory;
5. `CMakeLists.txt` — root is that directory, but only when the file declares `project()`.
   A CMakeLists in a source subdirectory (for example `core/CMakeLists.txt`) is not a project
   root; treating it as one would hide the repository's `build/compile_commands.json`.

The nearest directory wins. If no marker is found, the project root is used; for a document
outside every project, the file's directory is used. That last fallback keeps clangd running
with its fallback flags instead of leaving the file without diagnostics.

After discovery the service asks `SuBuildService::requestForProject(projectName, Build)` for
the active configuration's build directory. When that directory contains
`compile_commands.json` (for example `build/debug`, which is not the conventional `build/`),
it replaces the discovered compile-commands directory. This is how gusu tells clangd where
CMake actually wrote the database; a missing build service or database leaves discovery's
result untouched.

The workspace root is a configuration directory, not a source root, so it is never used as a
discovery fallback. The root is discovered when a document is first opened or its path changes
and is cached while the document is open. A compile database that appears after the document
is opened is not watched; reopening the document or starting another session picks it up. A
custom build directory outside the checked locations can be described with `.clangd`.

## 4. Document synchronization

Synchronization is full-text:

- `didOpen` sends version 1 and the complete text;
- `didChange` sends the complete text after a 120 ms debounce, with an increasing version;
- `didSave` is sent after a successful write;
- `didClose` is sent when the document closes or moves to another path.

Versioning:

- the support starts at version 1 and increments on every text change;
- the service sends the latest version; a publish is accepted only when its version equals the
  last version sent for that document;
- a publish without a version is accepted only when no change is pending;
- older publishes are dropped.

When a change is actually sent, the service emits an empty diagnostic set with version -1,
because the server still describes the previous text. The same clear is emitted on close and
on session stop.

Format-only repaints are not edits. `QSyntaxHighlighter::rehighlight()` (for example a theme
switch or a viewport-driven large-file refresh) emits `QTextDocument::contentsChanged` without
emitting `contentsChange`. `SuLspEditorSupport` listens to `contentsChange`, so a repaint neither
sends `didChange` nor clears diagnostics. The support does not copy and compare the last
synchronized text on every repaint; the text is read only when an actual change is sent (or at
`didOpen`). A layout-less document (tests, or a document before a viewer attaches) emits only
`contentsChanged`, so that case keeps the full-text comparison fallback; every real editor
document has a layout and uses `contentsChange`.

Limits and eligibility:

- a read-only document is not synchronized;
- a document above 2 MiB is not synchronized;
- files that cannot be decoded with their encoding and files above 32 MiB are read-only in the editor;
- a restored session loads the document clean from disk and sends `didOpen` normally.

Path changes (Save As, project rename/move) are `didClose(old)` + `didOpen(new)`; LSP has no
document rename notification. The `languageId` is `c` for `.c` and `cpp` otherwise.

Files changed on disk without an open editor (Search/Rename on closed files and other
workspace writes) are reported with `workspace/didChangeWatchedFiles` type 2. The client
advertises `workspace.didChangeWatchedFiles.dynamicRegistration = false` and the session
service sends the notification to every initialized session whose root contains the file.
clangd does not refresh a closed file's index shard from `workspace/didChangeWatchedFiles`
(`ClangdServer::onFileEvent` is a no-op), so the clangd provider opts into
`refreshesClosedFilesOnDisk()`: each changed closed file is reopened with its current text, a
`documentSymbol` request is used as the parse barrier, and the document is closed again. A
Find References request waits for those refresh barriers so it does not answer from the stale
shard. Open documents use `didChange`/`didSave`.

Language context: a document opened through navigation inherits the source document's server
session. `SuCppEditor` gets the source path from the editor service (`openFile*`'s
`contextPath`, passed as creator `args[1]`), gives it to `SuLspEditorSupport::setContextPath()`,
and the support calls `ensureDocumentOpenForContext()` instead of `ensureDocumentOpen()`.
`SuClangdService::sessionForDocument(path, contextPath)` then reuses the source's existing
session (and therefore its compile database and include paths) instead of discovering a root at
the target's own directory. This is what keeps a Qt header such as
`.../QtCore/qstring.h` on the project's flags: a standalone session rooted at the header
directory reports every Qt include as missing. Without a context (Open File, Project view) the
normal discovery applies.

The service sends full text even though clangd advertises incremental synchronization. The
real-clangd integration test covers this. Incremental synchronization is not supported;
adding it would not need to change the `SuLanguageService` contract.

## 5. Diagnostics and Problems

- Owner ids are `clangd/<absolute path>` and `rust-analyzer/<absolute path>`. Each publish
  replaces exactly that document's records.
- The language service only forwards facts. `SuClangdProblemsConnector` and
  `SuRustAnalyzerProblemsConnector` translate using `SuLspProblems` and write through
  `problemManager->replaceProblems(ownerId, records)`.
- `source` is `clangd` or `rust-analyzer`; `category` is `lsp`; the project name is attached
  when the file is inside a project.
- LSP severity 1/2/3/4 maps to `Error/Warning/Info/Note`; a missing or unknown severity maps
  to `Info`.
- Positions are converted from zero-based LSP coordinates to one-based Problems coordinates;
  the end position is converted too.
- File URIs are accepted only for local files. Paths are absolute and clean but not
  canonicalized, so a diagnostic path compares equal to the editor's path even under a
  symlinked project.
- Build diagnostics keep their own `build/...` owners. A clangd refresh never clears them and
  a build refresh never clears language-service records.
- clangd accepts diagnostics only for documents the session has open; diagnostics for headers
  that clangd parsed but the editor never opened are not shown.
- rust-analyzer accepts `publishDiagnostics` for any `.rs` path under the session root,
  including files no editor has opened, keeps those records after the editor closes and clears
  them when the session stops or the project is removed. Open documents keep the version
  gate; closed documents bypass it.

Clear policy: on the edit that is sent, on `didClose`, on session stop/crash, and on project
removal (the session is stopped and the connector removes the records). Closing a project
while its tabs remain open does not close the editors and does not stop the session.

The editor projects the store into the open document: `SuEditorProblems` (core/editor, one per
editor) draws the merged build/clangd records as squiggles, gutter marks, a diagnostic tooltip
and a per-file status count. It is a store consumer only; the connector, the record type and
this document's clear policy are unchanged. See `docs/editor-problems-design.md`.

The Problems store's id policy (`owner|path|line|column|code|message`) merges identical
diagnostics at one location. Server-provided stable ids are not used.

## 6. Problems navigation

`SuProblemsViewCreator::doCreate()` connects the new view's `problemActivated(path, line,
column)` to a service lookup:

- at activation time it calls `SuServices::get<SuEditorService>()`;
- if present, `openFileAt(view, path, max(1, line), max(1, column))`;
- the view is the origin, so the tab lands in the requesting window's shared folder;
- the Problems plugin depends only on the editor service contract in `gusucore`, never on an
  editor class or editor plugin;
- without an editor service the view shows Problems and the activation is a no-op.

`SuEditorService::openFileAt()` uses one-based line/column and
`SuEditor::revealPosition()`.

## 7. Process lifecycle

- One session per `(root, compileCommandsDir)`, keyed by canonical root; documents are keyed by
  absolute path and reference counted.
- A session starts lazily on the first `didOpen`; project open does not pre-start a server.
- Handshake timeout: 10 s. A startup failure (missing executable, failure to start, handshake
  error or timeout) is permanent for that session; no automatic retry.
- A crash after a successful handshake restarts once after 1.5 s and re-sends every open
  document. A second crash within 60 s stops automatic restarts and leaves a status message.
- A request answered with LSP `ContentModified` (-32801) is retried with the same parameters
  (up to 5 times) instead of surfacing `requestFailed`. Servers return it while their view of
  an edited document catches up; rust-analyzer returns it for the first hover while it loads
  the workspace.
- `completionItem/resolve`: when the user accepts a candidate, the editor calls
  `SuLanguageService::requestCompletionResolve()`. The session sends the request only when the
  server's initialize capabilities set `completionProvider.resolveProvider`, and returns 0
  otherwise; the editor then applies the candidate as-is. The resolved
  `additionalTextEdits` (the `use` statement of an auto-import) are applied together with the
  insertion in one undo step. A failed, late or superseded resolve falls back to the plain
  insertion, so accepting a completion never depends on the resolve answer.
- When the last document of a session closes, the session stops and the process is reaped.
  This makes window close and application quit deterministic.
- Project removal stops sessions whose project name or root matches the removed project.
  Project relocation is handled by the editor's path changes (`didClose` old, `didOpen` new);
  the old session stops when its last document leaves.
- Shutdown order: `shutdown` request, up to 800 ms; then `exit`, up to 300 ms; then `kill`.
  `SuClangdService::stop()` and application shutdown use this path, so no server is left
  behind.

## 8. Threading and framing

- `QProcess` runs on the GUI thread; reads are non-blocking and JSON parsing is synchronous
  but bounded.
- `SuLspFrameParser` handles partial headers/bodies, multiple frames, case-insensitive
  `Content-Length`, and a 64 MiB body limit. A malformed or oversized frame stops the session.
- `SuLspClient` matches responses by request token, rejects pending requests when the process
  dies, and forwards server requests. `window/workDoneProgress/create`,
  `client/registerCapability`, `client/unregisterCapability` and `workspace/configuration` get
  a benign response; an unknown request gets `MethodNotFound`.
- Only bounded shutdown waits block the GUI thread.

## 9. Settings

The provider reads its keys when a session starts; a session restart reloads them:

- `gusu/lsp/clangd/executable`: empty means `clangd` from `PATH`;
- `gusu/lsp/clangd/extraArguments`: appended to the fixed arguments;
- `gusu/lsp/clangd/fallbackStyle` (default `LLVM`): the clang-format preset clangd uses when the
  file and its parent directories contain no `.clang-format`. The page offers the clang-format
  presets `LLVM`, `Google`, `Chromium`, `Mozilla`, `WebKit`, `Microsoft` and `GNU`; an unknown
  stored value falls back to `LLVM`;
- `gusu/lsp/clangd/backgroundIndex` (default `true`): whether clangd keeps a project
  index. Cross-file Find References depends on it, so it is on by default.

Fixed arguments: `--background-index=1|0 --clang-tidy=0 --log=error --header-insertion=never
--fallback-style=<preset>`; when discovery or the build service found a compile database
directory, `--compile-commands-dir=<dir>` is added. `extraArguments` is appended after the fixed
arguments, so an explicit `--fallback-style` there still overrides the preference. A project
`.clang-format` always wins over the fallback preset.
clangd rejects the whole `.clang-format` when it contains an option unknown to that clangd
release. It then formats with LLVM and does not apply `--fallback-style`, so the fallback
preference appears to have no effect. Keep project style files compatible with the oldest
clangd the project supports; the repository's own file targets clang-format 17.
The `lsp/cpp/clangd` preferences page (contributed by `gscppclangd`) edits these keys and offers
the formatting fallback preset plus Browse/Detect for the executable. A change applies to new
clangd sessions. The page restarts running sessions for the fallback style and background index;
executable and extra-argument edits apply when the field is committed. A missing executable is
not fatal: the editor opens and edits, and the service reports `clangd: executable not found`.

## 10. Tests

- `gusu_lsp_frame_parser_test`: incremental framing, multiple frames, malformed and oversized
  input.
- `gusu_lsp_conversions_test`: URI/position/range conversion, diagnostic parsing and the
  diagnostic-to-Problem mapping.
- `gusu_lsp_root_discovery_test`: nearest marker, project boundary, `.clangd`,
  `compile_flags.txt`, `build/compile_commands.json`, fallbacks, nested projects, and the
  configured `build/debug` directory supplied by the build service.
- `gusu_lsp_editor_support_test`: fake `SuLanguageService` verifies didOpen/didChange/didSave/
  didClose, versions, path changes, read-only and size eligibility, and that a navigation
  context reaches `ensureDocumentOpenForContext()`.
- `gusu_lsp_client_integration_test`: deterministic fake server verifies handshake, full-text
  sync, version gating, Problems writing/clearing, shutdown, that a document opened with a
  navigation context joins the existing session instead of starting a second server, that a
  `ContentModified` hover answer is retried instead of failed, and that a
  `completionItem/resolve` answer's `additionalTextEdits` reach the consumer.
- `gusu_lsp_crash_test`: a crashing server restarts once and a second crash inside 60 s stops
  automatic restarts instead of looping.
- `gusu_cpp_editor_plugin_test`: the real C++ plugin claims suffixes and produces
  `SuCppEditor` without a language service, and a support outliving its service is safe at
  shutdown.
- `gusu_problems_navigation_test`: activating a Problems location opens the editor at the
  one-based line/column.
- `gusu_clangd_integration_test`: real clangd, skipped (77) when it is absent; covers
  diagnostics, hover, definition, document symbols, completion, cross-file references (two
  open files), document highlights (the semantic file-local occurrences), formatting with the
  fallback preset and project `.clang-format`, and a live settings restart.
- `gusu_rust_analyzer_root_discovery_test` / `gusu_rust_analyzer_integration_test` cover the Rust
  provider's root rules and a real rust-analyzer session (skipped when the tools are absent).
- `gusu_lsp_client_integration_test` / the fake server also cover `textDocument/references`
  parameter shapes, the `null`/empty/error answers, the `--background-index=1` argument and the
  configured `--fallback-style=Google` argument.

## 11. Limits and non-goals

- Semantic tokens are not requested or consumed.
- Document synchronization is full-text; incremental changes are not sent.
- clangd reports diagnostics only for documents the session has open. Diagnostics for headers
  that clangd parsed but no editor opened are not shown.
- A compile database that appears after a document is opened is not watched; reopening the
  document or starting another session picks it up.
- clangd's background index can lag behind the files on disk. Find References returns a
  snapshot and does not refresh it automatically.
- Server trigger-character lists are not consumed; automatic completion uses the editor's
  own `.`, `->`, `::` and identifier-prefix triggers.
- The clangd preferences page (`lsp/cpp/clangd`) edits the settings above; session changes
  apply to newly started sessions, not to a running server.
