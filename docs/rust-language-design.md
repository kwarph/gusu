# Rust Language Support and the Rust IDE Profile

This document is the authority for `.rs` editing in gusu and for the separate Rust IDE
product (`gusu_rust`). Related documents: [`lsp-design.md`](lsp-design.md) (generic LSP
contract), [`syntax-highlighting-design.md`](syntax-highlighting-design.md) (tree-sitter
engine), [`outline-design.md`](outline-design.md), [`folding-design.md`](folding-design.md),
[`ide-feature-isolation.md`](ide-feature-isolation.md) (language/IDE plugin split),
[`services-design.md`](services-design.md) (service host and keyed instances), and
[`rust-debug-design.md`](rust-debug-design.md) (Rust debug perspective and lldb-dap launch).
Rust Run uses the generic run service.

## 1. Scope

- A shared language layer: a Rust editor plugin and a rust-analyzer language-service provider,
  loadable by both `gusu_cpp` and `gusu_rust`.
- A Rust IDE profile: `SuRustWindow`, Rust perspectives, a Rust project view, the
  `apps/gusu_rust` entry point, and per-product plugin deployment.
- Explicit non-goals: a Rust test-runner UI, remote/embedded debug targets, Cargo metadata
  parsing for dependency management, semantic tokens, inlay hints, and a Rust project wizard
  beyond the `gsrustproject` creator.

## 2. Why a separate product

`gusu_cpp` remains the C/C++ IDE. Rust gets its own application identity so its settings,
workspaces, window type and perspectives do not mix with the C++ product. The language plugins
themselves stay profile-neutral: they register file types, editors and language services and
contain no product-level menu, perspective or project type.

Plugin sets:

| Set | Contents | gusu_cpp | gusu_rust |
|---|---|---|---|
| language support | `languages/rust/{rusteditor,analyzer}`, `languages/toml`, `gsgenericeditor`, `gseditorservice` | yes | yes |
| shared services/views | build/run/debug services and consoles, Problems, Search, VCS, diff, Outline, Executables | yes | yes |
| C++ IDE profile | all `plugins/ide/cpp/*` | yes | no |
| Rust IDE profile | `ide/rust/*`, Rust window/perspective/project view | no (Rust project/build stay for compatibility) | yes |

`gusu_cpp` keeps the Rust project creator, Cargo build adapter and Rust toolchain pages so
Cargo projects can open and build there. The Rust window, perspectives and
project view are loaded only by `gusu_rust`.

### 2.1 Deployment layout

Both applications share one prefix. `SuWorkbench::configureResourcePaths()` selects the
`gusu` resource namespace and the application's plugin buckets; `QcwResourcePaths` resolves
them:

```text
<prefix>/bin/{gusu_cpp,gusu_rust}
<prefix>/lib/gusu/plugins/{gusucommon,gusucpp,gusurust}/
<prefix>/share/gusu/{themes,translations}/
```

`gusucommon` holds the profile-neutral language/editor and shared plugins; `gusucpp` and
`gusurust` hold the two IDE profiles. Each plugin's CMakeLists states its directory directly
through `gusu_deploy_plugin()`. Tests locate plugins through `tests/TestPluginPaths.h`, which
searches the `gusucommon`, `gusucpp` and `gusurust` buckets next to `GUSU_PLUGIN_DIR`.

## 3. Syntax highlighting

Rust uses the existing tree-sitter engine. Engine data lives in the language plugin
(`plugins/languages/rust/rusteditor`), not in `gusucore`.

### 3.1 Grammar

Vendored `thirdparty/tree-sitter-rust` v0.24.2 (MIT), ABI 15, compatible with the vendored
runtime 0.26.9 (accepts ABI 13-15). Both `parser.c` and the raw-string `scanner.c` are compiled.
The grammar parses the full Rust item vocabulary without ERROR nodes.

Plugin layout: `plugins/languages/rust/rusteditor` (`gsrusteditor`) contains `SuRustEditor`,
`SuRustEditorCreator`, `SuRustTreeSitter` (language data), `SuRustTreeSitterHighlighter` (value
refinements), `SuRustHighlighter` (lexical fallback), `SuRustSnapshotHighlighter`, and
`SuRustOutlineModel`/`SuRustOutlineProxyModel`.
The curated queries are resources of that plugin. The editor registers the `rust` file type for
`rs`, view type `gusu.SuRustEditor`, and the snapshot provider used by diff/History.

### 3.2 Lexical fallback

`SuRustHighlighter` is the lexical fallback for a size-capped session (above the 128 KiB cap) or
a missing/unavailable grammar or query. It colors line comments, nested block comments,
regular/raw/byte strings (the block state remembers raw-string hash delimiters and string
continuations across lines), character literals versus lifetimes, numbers, keywords, primitive
types, attributes, macros, function definitions/calls, field accesses and uppercase
constants/constructors (Builtin). Like the C/C++ fallback it is deliberately cheap and
approximate: user-defined types in type positions, namespace-like paths and variables that are
not resolved by the grammar stay unclassified. The editor installs `SuViewportHighlighter` for
large files, so the lexer state still advances through every block while only visible blocks get
formats. `suRustHighlightSnapshot` uses the same fallback for diff/History and the fold-preview
tooltip.

### 3.3 Curated, predicate-free highlights

The engine walks query matches without evaluating predicates
(`SuTreeSitterHighlighter` uses `ts_query_cursor_next_match` directly), while upstream
tree-sitter-rust highlights depend on `#match?` for uppercase constants, constructors and type
paths. The plugin ships a curated `treesitter/rust/highlights.scm` and uses the language's
`captureRoles` plus `refineCaptureRoles` for the value-based rules:

| Rust syntax | Capture | Role |
|---|---|---|
| comments, doc comments | `comment`, `comment.documentation` | Comment |
| strings/raw/byte/char/escape | `string`, `escape` | String |
| numbers | `integer_literal`, `float_literal` | Number |
| keywords | anonymous keyword tokens, `keyword` | Keyword |
| `i32`, `u8`, `str`, ... | `type.builtin` | Builtin |
| type names | `type` | Type |
| function definitions/calls/methods | `function` | Function |
| fields | `property` | Field |
| macro invocation/definition | `function.macro` (override) | Macro |
| attributes | `attribute` (override) | Preprocessor |
| lifetimes and labels | `label` (override) | Type |
| parameters and identifiers | `variable` | Variable |

`SuRustTreeSitterHighlighter` maps uppercase identifiers captured as variables or callees to
Builtin (SCREAMING_SNAKE constants, enum variants, constructors); `type_identifier` captures
stay Type from the query. The engine stays predicate-free.

Macro arguments are tree-sitter `token_tree` nodes rather than expressions. The curated query
adds call captures for identifiers followed by a nested `(` token tree (and for turbofish
calls), so a function call inside `assert_eq!` uses the same Function role as a normal call;
indexed identifiers inside a token tree keep their Variable role.

### 3.4 Folds and snapshots

A curated `folds.scm` folds `block`, `declaration_list` (impl/trait/mod bodies),
`field_declaration_list`, `enum_variant_list`, `use_list` and multi-line `block_comment`.
Consecutive `//` lines are grouped by `SuFoldingController` into a paragraph fold at three or
more lines (`(line_comment) @comment` plus `SuTreeSitterLanguage::lineCommentPrefix`). The same engine provides
`suRustHighlightSnapshot(text)` for diff/History and the folded-code preview, and the editor
creator's `highlight()` serves snapshots. Above the cap the snapshot falls back to the lexical
highlighter instead of returning no spans.

### 3.5 Outline: rust-analyzer first, syntax tree as fallback

The Outline requests `textDocument/documentSymbol` from rust-analyzer when it is available and
keeps a tree-sitter answer visible until the semantic answer arrives. This matches the C/C++
Outline and gives the server's view of newer nightly syntax, while a missing or starting server
never blanks the view:

- `SuLspOutlineModel` (`core/editor`) owns the shared request lifecycle: debounce (250 ms),
  token gating, path change, fingerprint comparison (typing inside a body does not rebuild the
  rows), and one retry after `sessionReady`. C/C++ and Rust both derive from it.
- `SuRustOutlineModel : SuLspOutlineModel`, created by `SuRustEditor::createOutlineModel()`.
  On activation and on every edit it rebuilds syntax rows from `SuDocumentSyntax` (300 ms
  debounce); the semantic answer replaces them. If the request fails, the server is unavailable,
  or the answer is empty, the syntax rows stay (`usesSemanticSymbols()` reports which source is
  shown).
- Syntax rows: `mod`, `impl Trait for Type` / `impl Type`, `trait`, `struct`, `enum` (+
  variants), `fn`, `const`, `static`, `type`, `macro_rules!`. Byte offsets are converted with
  `SuSyntaxTree::utf16PositionFromByte()`; semantic rows use the server's UTF-16 ranges via
  `SuTextEditor::positionAt()`.
- Limits shared by both sources: rust-analyzer's `documentSymbol` is source-level, so
  macro-generated and `include!` items are listed by neither the syntax rows nor the semantic
  answer. `#[cfg(...)]` branches are both present,
  `#[cfg(test)] mod tests` is shown. Files above the syntax cap have no syntax rows, but the
  semantic answer still supplies them.
- Parse recovery: a file using syntax the grammar does not parse (for example Rust 2.0
  `macro` definitions and other nightly constructs in `core/src/marker.rs`) can leave the parse
  root, or a top-level chunk, as an `ERROR` node. The walker descends through arbitrary wrapper
  nodes while recovering, so the items tree-sitter can recognize reach the fallback rows; a
  normal parse never enters that path.
- Semantic rows come from rust-analyzer and are the preferred answer (kind/name/range come from
  the server); highlighting and folds remain independent of the server.

## 4. Language service: keyed providers

`SuServices` supports keyed instances in addition to the singleton slot
(see [`services-design.md`](services-design.md) §9.2). Language services register under
`SuLanguageIds` (`"cpp"`, `"rust"`), and consumers ask for the language they edit:

```cpp
SuServices::add<SuLanguageService>(QString { SuLanguageIds::Rust }, std::move(analyzer));
auto* service = SuServices::get<SuLanguageService>(QString { SuLanguageIds::Rust });
```

Keyed and unkeyed slots are separate; an unknown key answers null and never falls back.

## 5. `SuLspSessionService`

The generic session machinery lives in `core/lsp/SuLspSessionService`, so clangd and
rust-analyzer differ only in policy:

| Concern | `SuLspSessionService` (core) | Provider hook |
|---|---|---|
| process, framing, handshake timeout | shared | - |
| document open/change/save/close, versions, 120 ms debounce | shared | - |
| request tokens, response/error dispatch | shared | - |
| diagnostics version gate and clear policy | shared | `acceptsDiagnosticsForClosedPath()` |
| crash restart, shutdown order, status | shared | `serverId()` |
| executable, arguments, environment | - | `serverExecutable()`, `serverArguments()`, `serverEnvironment()` |
| root discovery and session key | - | `discoverRoot()` (returns `SuLspRoot{root, auxiliaryProjectData, projectName}`) |
| initialize options and extra capabilities | shared base capabilities | `extendInitializeParams()` |
| query companion/prewarm (clangd header pair) | shared mechanism when `queryCompanion()` is non-empty | `queryCompanion()` |
| provider-specific notifications/requests | shared common answers | `handleNotificationExtra()`, `handleServerRequestExtra()` |
| code-action command translation | default conversion | `convertCodeActions()` |

clangd keeps its root discovery, compile-database argument, header companion prewarm and
`clangd.applyFix`/`applyTweak` translation. rust-analyzer supplies a Cargo root discovery,
toolchain environment, initialization options and closed-file diagnostics policy.

The shared session behavior is covered by `gusu_lsp_editor_support_test`,
`gusu_lsp_client_integration_test`, `gusu_lsp_crash_test`, `gusu_clangd_integration_test` and
the fake-backend tests.

## 6. rust-analyzer provider

`plugins/languages/rust/analyzer` registers the service under `SuLanguageIds::Rust`.

- Executable: `gusu/lsp/rust-analyzer/executable`; an empty value searches `PATH` for
  `rust-analyzer`. The project Cargo toolchain's `RUSTUP_TOOLCHAIN`/`RUSTC` are supplied through
  the server environment when the build service resolves them.
- Root: the nearest `Cargo.toml` (rust-analyzer discovers the workspace itself) or
  `rust-project.json`, searched from the document directory upward but never above the
  containing project. Inside a project without a marker, the project root is used; outside
  every project, the document's directory is used. Documents opened by navigation into
  `~/.rustup/.../library` or `~/.cargo/registry` inherit the source session.
- One session per Cargo root; lazy start, stop with the last document, one crash restart inside
  60 s (same policy as clangd).
- Settings page `lsp/rust/rust-analyzer`; keys under `gusu/lsp/rust-analyzer/`.
- `checkOnSave` is off by default: a cargo check races gusu's Cargo build for `target/`, and
  rust-analyzer's own diagnostics for open files do not need it.
- `files.watcher: "server"` so Cargo.toml changes do not require client-side
  `didChangeWatchedFiles` support.
- Initialize capabilities: no `workspace.configuration` (configuration goes through
  `initializationOptions`), hierarchical document symbols, workspace-edit document changes,
  completion snippets and completion resolve support.

### 6.1 Completion and auto-import

- rust-analyzer offers an auto-import completion candidate only when the client advertises
  `completionItem.resolveSupport` for `additionalTextEdits`. gusu advertises that support in
  its initialize capabilities and implements `completionItem/resolve`.
- The server returns the candidate with a `data` payload; the `use` edit arrives only after
  `completionItem/resolve`, as `additionalTextEdits`. `SuLspSessionService` sends the accepted
  item back with its payload and parses the `additionalTextEdits`; the editor applies them
  together with the insertion in one undo step and falls back to the plain insertion when the
  resolve fails. The mechanism is shared with clangd, which does not need it.
- `gusu_completion_test` covers the editor apply/fallback,
  `gusu_lsp_client_integration_test` covers the fake-server resolve round trip, and
  `gusu_rust_analyzer_integration_test` covers real rust-analyzer auto-import for `HashMap`.
- Rust diagnostics from `publishDiagnostics` include `version`, `source: rust-analyzer`, the
  diagnostic `code` and `codeDescription`. Syntax errors arrive without a cargo check.
  Semantic diagnostics for the standard library need `rust-src`; without it rust-analyzer can
  publish a `window/showMessage` sysroot warning.

### 6.2 Diagnostics policy

gusu's Problems store is file-keyed, so the Rust provider accepts `publishDiagnostics` for any
`.rs` path under the session root, keeps records after the editor closes, and clears them when
the session stops or the project is removed. Open documents keep the version gate; closed
documents bypass it. clangd accepts diagnostics only for open documents.

## 6.3 Provider implementation

`plugins/languages/rust/analyzer` (`gsrustanalyzer`) registers the service under
`SuLanguageIds::Rust` and provides:

- `SuRustAnalyzerSettings` / page `lsp/rust/rust-analyzer`: executable (empty = PATH),
  extra arguments, optional cargo check on save and its command (`check`/`clippy`).
- `SuRustAnalyzerRootDiscovery`: nearest `Cargo.toml`/`rust-project.json`, bounded by the
  containing gusu project.
- `SuRustAnalyzerService`: starts rust-analyzer with the project Cargo toolchain's
  `RUSTUP_TOOLCHAIN`/`RUSTC` when the build service resolves one; declares workspace folders,
  document-changes workspace edits and completion resolve; sends initializationOptions for
  diagnostics, server-side file watching and check-on-save; accepts `.rs` diagnostics under
  the session root even for files no editor has opened.
- `SuRustAnalyzerProblemsConnector`: owner `rust-analyzer/<path>`, source `rust-analyzer`.

`gusu_rust_analyzer_root_discovery_test` covers the marker/boundary rules and
`gusu_rust_analyzer_integration_test` drives the real server (diagnostics, hover, definition,
document symbols, completion) and returns 77 when rust-analyzer or cargo is missing.

## 7. Rust IDE profile

- `plugins/contracts/SuRustWindowTypes.h`: window id `gusu.SuRustWindow`.
- `SuIdeWindow` (in `plugins/ide/common`, linked by both profile plugins) owns the language-neutral Build/Run/Debug menus,
  main toolbar, navigation history and the configuration combo. `SuCppWindow` and
  `SuRustWindow` keep the shared menu/toolbar/navigation behavior; `SuCppWindow` adds the
  C++ new-file and header/source commands, and the windows select their product's
  perspectives and Build Settings page prefix.
- `gsrustperspective` mirrors the C++ main perspective over the shared views;
  `gsrustdebugperspective` mirrors the C++ debug perspective over the Rust project view.
- `gsrustprojectview` mirrors `gscppprojectview` with Cargo build actions instead of CMake.
- `apps/gusu_rust` initializes `SuWorkbench` with `"gusu_rust"` and the Rust window type, so
  settings, logs and workspaces are separate from `gusu_cpp`.

## 7.1 Product layout

- `plugins/ide/common/gusuidewindow`: `SuIdeWindow` (Build/Run/Debug menus, main toolbar,
  configuration combo, navigation history) linked by both profile window plugins.
- `plugins/ide/rust/window` (`gsrustwindow`): `SuRustWindow` + creator, window id
  `gusu.SuRustWindow`.
- `plugins/ide/rust/perspective` (`gsrustperspective`): the Rust main perspective over the
  shared views, perspective id `gusu.SuRustPerspective`.
- `plugins/ide/rust/projectview` (`gsrustprojectview`): Rust project tree with the window's
  Build actions, view type `gusu.SuRustProjectView`, including the generic VCS decoration.
- `plugins/ide/rust/debugperspective` (`gsrustdebugperspective`): the Rust debug perspective
  (`gusu.SuRustDebugPerspective`).
- `apps/gusu_rust`: `SuWorkbench` with app name `gusu_rust`, display name "Gusu Rust IDE" and
  window type `gusu.SuRustWindow`, so settings, logs and workspaces are separate from
  `gusu_cpp`.
- Deployment: `gusu_rust` lives in `bin/gusu_rust`. `gusu_rust` loads `gusucommon` and
  `gusurust`; `gusu_cpp` loads `gusucommon` and `gusucpp`. The C++ product still gets the Rust
  language support and its project/build/toolchain plugins from `gusucommon`. C++ profile
  plugins never enter `gusurust`.
- Tests: `gusu_rust_window_test` covers creator, perspective/project view and .rs editor
  selection; `gusu_rust_app_help` and `gusu_rust_app_startup` cover the executable.
- Run works through the generic Run service: the Cargo adapter supplies filtered executable
  discovery (build-script outputs are removed), so a Rust binary can be started from
  Executables with the build gate and Run console.
- Rust **Debug** uses the same Executables entry and launch configuration with `lldb-dap`.
  The Rust debug perspective (`gusu.SuRustDebugPerspective`), the lazy first-use debugger
  discovery (LLDB preferred for `rust`) and the real Cargo + lldb-dap test are described in
  [`rust-debug-design.md`](rust-debug-design.md).

## 8. Limits

- Above the syntax cap, or when the grammar/query is unavailable, highlighting uses the lexical
  fallback and folds use the shared brace/comment fallback; the tree-sitter Outline has no
  syntax rows (rust-analyzer still supplies semantic Outline rows).
- The Rust Outline is source-level. `documentSymbol` does not list macro-generated or
  `include!` items; the syntax fallback has the same limit. Both `#[cfg(...)]` branches are
  shown.
- `checkOnSave` is off by default, so rust-analyzer's workspace check does not race gusu's
  Cargo build for `target/`. The server watches files itself (`files.watcher: "server"`).
- Semantic diagnostics for the standard library need `rust-src`; without it rust-analyzer can
  publish a sysroot warning.
- Rust Run and Debug use the generic services and the Cargo artifact catalog. There is no Rust
  test-runner UI, remote/embedded debug target, CodeLLDB/MSVC adapter or rust-analyzer DAP
  session; see [`rust-debug-design.md`](rust-debug-design.md).
- Semantic tokens and inlay hints are not requested or consumed.
