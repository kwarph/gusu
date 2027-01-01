# Debug Module Design

This document is the authority for gusu's debugger backend: the DAP client, the session model,
breakpoints, the launch protocol and failure semantics. The split of the debugger across views
and the perspective layout are described in `docs/debug-views-design.md`; the Run console that
hosts debuggee output is described in `docs/run-design.md`.

## 1. Goals and non-goals

Goal: a C/C++ and Rust debugger that feels native to gusu without reimplementing reference C/C++ IDE.
The scope is:

- launch a local executable and attach to a local process;
- line, conditional and hit-count breakpoints with persistence;
- continue/pause/step in/over/out;
- threads, call stack, scopes and variables;
- a debug console with expression evaluation;
- a Debug perspective and editor integration.

Non-goals: remote debugging, memory view, disassembly, reverse debugging, multiple targets,
pretty-printer ecosystems and a DSF-style service graph. Exception breakpoints and interactive
inferior stdin are also outside the current product: the Break Points view edits source line
breakpoints (with condition and hit condition), and DAP has no channel for the debuggee's
stdin. These are product boundaries, not missing pieces of the client protocol.

## 2. Why DAP, not GDB/MI or a DSF port

reference C/C++ IDE's desktop debugger is DSF-GDB speaking GDB/MI directly; that design is powerful but
large (service model, MI command objects, separate thread/stack/variable services). Copying it
would cost more than the rest of gusu's debugger and would tie the product to GDB.

The Debug Adapter Protocol (DAP) is a smaller, process-oriented contract and has adapters for
GDB, LLDB and hardware probes. gusu implements one DAP client and one UI model; the adapter
process is replaceable. It also matches the project's existing pattern of talking to external
tools through `SuProcessRunner` and framed JSON.

Default adapter:

```text
gusu (SuDapClient) --DAP/stdio--> gdb -i=dap -q
```

The debuggee is passed to the adapter in the DAP `launch` request, not on the adapter command
line.

`gdb -i=dap` needs GDB 14 or newer. The adapter command is configurable
(`gusu/debug/adapter`, `gusu/debug/adapterArguments`) so `cdt-gdb-adapter`, `lldb-dap` or a
probe-specific adapter can be used without code changes. Without that explicit override, the
Debugger preferences page's default entry for the project type's scope
(`gusu/debug/<scope>/default`, scope `cpp`/`rust`) supplies the adapter unless Project
Properties > Debugger overrides it with a project `debug/debugger` entry. The debugger list
itself is machine-wide (`gusu/debug/<scope>/debuggers`). LLDB needs a separate `lldb-dap` /
`lldb-vscode` binary and is listed as not DAP-capable when only `lldb` exists. The Debugger
page's automatically detected entries are read-only in the details panel; a manual entry is
created with Add when the path or working directory needs editing. The page also recognizes
versioned adapters (`lldb-dap-18`, `lldb-vscode-14`), prefers the one matching the debugger's
own version, searches `/usr/lib/llvm-*/bin`, and on macOS falls back to `xcrun -f`; a manual
`lldb-dap-N` path is therefore not required on Ubuntu/Debian.

When a scope has no valid default entry yet, the first debug start scans the installed
debuggers, fills `SuDebuggerStore` and chooses a DAP-capable default (Rust prefers LLDB; other
scopes take the first DAP-capable entry in scanner order).

## 3. Layers

### 3.1 `core/debug`

- `SuDebugTypes.h` — `SuDebugLaunchRequest`, `SuDebugAdapterConfig`, breakpoint and session
  value types shared by the client, service and UI. The request carries `adapterScope` and
  `debuggerId` for project and workspace debugger selection.
- `SuDapClient` — one adapter connection: framed JSON transport, request/response correlation,
  event dispatch and the initialize/launch/attach state machine. It owns a `SuProcessRunner`;
  it has no widgets and no project knowledge.
- `SuDebugService` — application-level host interface (provided by `gsdebugservice`, deriving
  `SuService`): start/stop sessions, owns `SuDebugSession` objects, broadcasts state for the UI.
  It exposes `originWindowId()`, `lastRequest()` and `relaunch()` for routing and relaunch.
- `SuBreakpointManager` owns the workspace list; `SuDebugSession` owns the raw
  threads/stack/scopes/variables state (stacks cached per thread, scopes flagged `registers`).
  `SuDebugLaunchDialog` persists the launch configuration and is shared by the Executables view
  and Relaunch. The item-model projections (`SuDebugModel`, `SuVariablesModel`,
  `SuRegistersModel`, `SuBreakpointsModel`) live with the views, not with the session; the tree
  projections are `QcwTreeModel`s and the register/breakpoint ones are flat tables.

### 3.2 Framing

DAP and LSP share `Content-Length: N\r\n\r\n<body>` framing. The debug client uses
`SuLspFrameParser` as a protocol-neutral incremental parser (its name is independent of the
protocol); the client never parses headers itself. The parser has a configurable body limit
(64 MiB by default) and marks itself broken when a frame exceeds it.

### 3.3 Transport

`SuProcessRunner` starts the adapter in its own process group on Unix and provides stdout,
stderr, `write()`, cancellation and exit status. The client consumes `Stdout` frames, forwards
`Stderr` as `adapter`-category output, and treats adapter exit as session termination. Pending
requests are matched by `seq`; there is no second command queue.

## 4. DAP client state machine

```text
Stopped -> Starting -> Initializing -> Configuring -> Running -> Terminated
                  \-> Failed (adapter start, protocol or adapter exit)
```

1. `start(adapterConfig)`: start the adapter process.
2. Send `initialize` with `clientID=gusu`, `clientName=gusu`, `adapterID=gusu-dap`,
   `linesStartAt1=true`, `columnsStartAt1=true`, `pathFormat=path`,
   `supportsRunInTerminalRequest=false`, `supportsStartDebuggingRequest=false` and
   `supportsVariableType=true`.
3. Store the returned capabilities. A `GDB`-named adapter is launched in
   configuration-before-launch mode (`SuDapClient::configurationBeforeLaunch()`): GDB sends
   `initialized` right after the initialize response, and GDB 15 starts the inferior as soon as
   it receives `launch`. The client first preloads the symbol file with a `repl` evaluate
   (`file "<program>"`), holds the `initialized` event until that answer arrives, and emits
   `initialized(capabilities)`. The service applies all breakpoints in that slot. Only after the
   breakpoint requests finish does the service call `SuDapClient::launch()`; the client sends
   `launch` and, when the adapter supports it, `configurationDone` immediately. GDB 18 delays
   the `launch` response until `configurationDone` (the request is sent without waiting), while
   GDB 15 answers `launch` immediately and may report a `stopped` event before the
   `configurationDone` response; both orderings work. The preload is best effort: a rejected
   evaluate still continues with the configured breakpoints.
4. For other adapters the client sends `launch`/`attach` as soon as the initialize response
   arrives, without waiting for `initialized`: `lldb-dap` sends `initialized` only after the
   launch request, so waiting would deadlock. The service sets `deferConfiguration` for these
   adapters; the client emits `launchAccepted` after the launch/attach request, the service
   applies breakpoints and sends `configurationDone`, and the client keeps the session in
   Configuring until that answer. GDB also returns the capability object directly in the
   initialize response body (the client accepts both that and `{ "capabilities": ... }`).
5. Dispatch `stopped`, `continued`, `output`, `terminated`, `exited` and `capabilities` events.
   Other DAP events are ignored. A `stopped` event uses its `threadId` to choose the stopped
   thread. Frame id 0 is a valid frame id.
6. `stop()` sends `disconnect` with `terminateDebuggee=true` when possible, then terminates the
   adapter after a grace period. The client treats adapter exit as session termination.

Debug frame reveal only opens paths that exist as files. LLDB can report synthetic source names
such as `libc.so.6__lldb_unnamed_symbol_27700` for frames without source; the editor service and
the generic/C++ editor creators refuse non-file paths, including paths from saved layouts.

The adapter process sets `DEBUGINFOD_URLS` to an empty value unless `gusu/debug/useDebuginfod`
is true. Many distributions export it, and a slow or unreachable debuginfod server makes
LLDB/GDB wait many seconds before the first stop; keeping symbol lookup local is the default.
The Debugger preferences page exposes the opt-in.

On Windows, official LLVM `lldb-dap` builds (19+) can hang before the DAP handshake while their
embedded Python initialises `sys.stdout` through `BufferedWriter.tell()` on a pipe (LLVM issues
#121722 and #147039). The service launches Windows `lldb-dap`/`lldb-vscode` adapters with
`PYTHONUNBUFFERED=1`, which skips that buffered `tell()` path without changing the DAP transport.
LLVM 20's official Windows LLDB binaries also load Python 3.10 dynamically (`python310.dll`);
the Windows CI job installs Python 3.10 for the CTest step because `windows-latest` only
preinstalls newer Python versions.

`SuDebugService` emits `sessionStarting` after the adapter process is accepted and before
`sessionStarted`; the Debug view shows `Starting debugger...` and enables Stop during this
window. This matters for `lldb-dap`, which can spend several seconds loading modules/symbols
after `launch` before it emits `initialized` and reaches the first stop; GDB normally starts
faster.

Responses are matched by `seq`; an error response carries `message` / `body.error.showUser` and
is reported without throwing. Events are emitted as signals; the service/model layer decides
what they mean. There is no second command queue: requests are sent as soon as the adapter
process is running.

## 5. Launch and attach

`SuDebugLaunchRequest`:

```cpp
enum class Mode { Launch, Attach };
Mode mode;
QString program;
QString moduleName;    // interpreted languages: DAP launch's `module` field (debugpy)
QStringList arguments;
QString workingDirectory;
QMap<QString, QString> environment;
bool stopOnEntry; // loader entry, off by default
bool stopAtMain;  // default true: setFunctionBreakpoints("main")
qint64 processId; // Attach
QString adapterScope;  // toolchain provider id ("cpp"/"rust"/"python")
QString debuggerId;    // project debug/debugger entry within adapterScope
QString interpreter;   // interpreted languages: DAP launch's `python` field
QString adapterProgram; // direct DAP adapter (wins over the debugger store)
QStringList adapterArguments;
```

DAP `launch` arguments map directly to `program` (or `module` when `moduleName` is set),
`args`, `cwd`, `env`, `stopOnEntry` and (when set) `python`;
`attach` sends both `pid` and `processId`. DAP does not standardize attach arguments, and
GDB's DAP (also `cdt-gdb-adapter`) rejects a request that only carries the DAP's `processId`
(`attach requires either 'pid', 'target', or 'coreFile'`), so the client sends both and each
adapter ignores the key it does not know. Environment is merged over the adapter process
environment by the adapter, not by a shell. No command string is ever passed through `/bin/sh`.

The Python product builds these requests from `SuPythonRunConfiguration` (see
`docs/run-design.md` §5.11): scripts use `program`, modules use `moduleName`, and both set the
interpreter and the direct `debugpy.adapter` command. Relaunch accepts either form.

`stopAtMain` is a DAP function breakpoint (`setFunctionBreakpoints` with `main`) sent before
`configurationDone`, not `stopOnEntry`. A normal launch therefore stops on the first line of
`main`, while a user breakpoint in a static initializer still wins because GDB stops at the
first hit. The launch dialog defaults to this mode and keeps loader entry as an explicit
option. The main breakpoint is sent only when the adapter advertises
`supportsFunctionBreakpoints`.

GDB 15's DAP launch implementation has no `stopOnEntry` field (it was added in GDB 16), so the
loader-entry option is ignored by GDB 15; newer GDB, lldb-dap and other adapters implement it.
The client still sends the standard field.

The service resolves the adapter in this order:

1. an explicit `gusu/debug/adapter` key (with `gusu/debug/adapterArguments`);
2. a project `debug/debugger` id within `request.adapterScope`;
3. the Debugger page's default entry for `request.adapterScope`;
4. lazy detection of the scope's debuggers, persisting the list and choosing a default;
5. the built-in `gdb -i=dap -q` fallback.

It starts one `SuDapClient` and one `SuDebugSession` per session. The protocol allows several
sessions, but the service owns one active session at a time; `startSession()` rejects a second
request while a session is already active. The origin widget and its window id are kept for
routing and relaunch, and `relaunch()` refuses a request whose last mode was Attach or whose
program was empty.

## 6. Breakpoints and run control

`SuBreakpoint` holds path, line, optional condition and hit condition, enabled state, a stable
id and an `anchorText` snapshot. `SuBreakpointManager` owns the workspace list (QcwSettings),
keeps one breakpoint per path/line, publishes changes, and is the single owner shared by the
editor gutter and the Break Points view.

The Break Points view edits a breakpoint through one `Edit Breakpoint...` dialog. The condition
and the DAP `hitCondition` are independent strings, passed to the adapter verbatim (`5` stops on
the fifth hit, `>= 3` stops on the third hit and every subsequent one); clearing one keeps the other.
A breakpoint with either string shows the conditional icon in the table and the gutter, and the
gutter tooltip names both. Both strings persist with the breakpoint, so they survive a restart.
The table's Breakpoint cell uses the workspace display path from
`SuProjectManager::displayPathFor()` and appends `:line` (for example
`gusu/apps/gusu_cpp/main.cpp:20`), so same-named files from different projects remain
distinguishable; a file outside every project keeps its path.

### 6.1 Edit-time anchoring

A breakpoint is a source position, not a fixed line number. While a file is open, the editor
keeps one `QTextCursor` per breakpoint at that breakpoint's block start. Qt moves those cursors
when text is inserted, removed, moved or restored by undo/redo, and every
`QTextDocument::contentsChanged` writes the cursor's new block number back through
`SuBreakpointManager::setLine()`. The gutter mark and the Break Points view follow the manager
change; an active session receives the updated `setBreakpoints` through the existing
`changed()` path.

Semantics:

- lines inserted/removed above the breakpoint move it with its source line;
- editing the breakpoint's own line keeps the breakpoint on that line;
- deleting the breakpoint's block leaves the cursor on the block that took its place; a line
  beyond the new block count keeps its stored number but has no gutter mark until the document
  grows;
- two breakpoints that collapse onto one line keep one row (the store allows one per path/line;
  the moving one is removed).

`anchorText` is refreshed on save and when a move changes the line. It is a snapshot for
reopening a file after external changes, but it does not participate in breakpoint resolution:
live editing maps the breakpoint by text cursor and never searches by text, so a reworded line
does not drag its breakpoint elsewhere. `SuDocument::aboutToReload()` / `reloaded()` let the
editor drop and rebuild its cursors during a full document replacement.

On launch/configuring, when the adapter advertises `supportsConfigurationDoneRequest`:

- send one `setBreakpoints` per source with the enabled line/conditional breakpoints; a source
  whose last breakpoint was removed still receives an empty list so the adapter clears it;
- send `setFunctionBreakpoints` with `main` when `stopAtMain` is set and the adapter supports
  function breakpoints;
- for a GDB launch, send `launch()` after all `setBreakpoints` (and the main breakpoint)
  responses; the client then sends `configurationDone` immediately;
- otherwise send `configurationDone` after all `setBreakpoints` (and the main breakpoint)
  responses.

Breakpoint edits during an active session are resent through the same path. The client does not
send `setExceptionBreakpoints`.

Run control is one request each (`continue`, `pause`, `next`, `stepIn`, `stepOut`) while the
session is stopped; the Debug view enables the actions from the session state. A `stopped` event
with a `threadId` selects that thread; the tree represents the stopped thread, not per-thread
stop states.

## 7. Threads, stack, variables

- `threads` is requested after every stop. The session selects the stopped thread (or the first
  thread), then requests its `stackTrace` with `startFrame=0` and `levels=20`.
- Stacks are cached per thread so the threads tree can expand any thread without losing the
  selected one; run control and scopes follow the selected frame's thread.
- Frame id 0 is a valid frame (GDB uses it for the top frame), so the client must not treat 0 as
  "no frame".
- `scopes` is requested for the selected frame. The DAP `presentationHint` is kept on
  `SuDebugScope`: `locals`/`arguments` feed the Variables view, `registers` feeds the Registers
  view, and `globals` is deliberately left out of the Variables list so file statics and globals
  do not appear among a frame's locals.
- `variables` are fetched lazily per scope/variable reference, with `variablesReference=0` as a
  leaf. GDB DAP exposes a pointer or reference as one synthetic child named `value` (for example
  `const Entry &` -> `value : const Entry`, `MainWindow * const` -> `value : MainWindow`); the
  session collapses that wrapper so the Variables view shows the target's fields directly. The
  model renders the pointer row as `*this` / `*ptr`, and its Type column shows the target type
  (`MainWindow`, not `MainWindow * const`). Before the wrapper is fetched that type is derived
  from the declaration; when the `value` child arrives, the row takes that child's exact
  value/type, so the row reads as the dereferenced object rather than as the pointer.
- Models are invalidated on resume; stale responses are dropped by session generation.

The UI owns the `QAbstractItemModel` projections; `SuDebugSession` owns the raw DAP values.

Within one top frame, a stop updates the Variables model **in place** instead of clearing it:
the scopes briefly arrive empty during the stop/selection transition, and the model keeps the
old rows and values until the new variable lists arrive. Rows are matched by DAP variable name;
value/type/reference changes become `dataChanged`, so only the changed cells repaint and the
expanded rows, selection and scroll position survive. The new reference is fetched lazily for
branches that were already expanded, and a collapsed branch keeps its placeholder. Once every
current scope has its variable list, root rows absent from their union are removed; a local
that really went out of scope disappears without turning the update into a full rebuild.

The view also keeps expanded name paths (`entry`, `entry/groupId`) for the current thread and
frame, so a full rebuild still reopens them progressively as lazy children arrive. Moving to
another frame/function starts folded; a same-function loop iteration keeps the state.

## 8. Console and evaluation

DAP `output` events are category-tagged and routed by owner:

- `stdout` / `stderr` belong to the debuggee. The Run console host shows them in a page titled
  `<program name> (Debug)`, exactly like a normal run page; this is the "debugger process and
  application process are separate" requirement.
- `console`, `telemetry`, errors and evaluate results belong to the debugger and go to the
  **Debugger Console** view (`SuConsole` + REPL input + Find).
- The adapter process's own stderr is tagged `adapter` by `SuDapClient` so it is not mistaken
  for the debuggee's stderr. `OutputEvent.output` and the older `text` key are both accepted.
- GDB prints its breakpoint/loader diagnostics on **stdout** (`No source file named ...`,
  `Breakpoint N ... pending.`, `No symbol table is loaded.`, `Function "..." not defined`).
  `SuDebugServiceImpl` retags `stdout`/`stderr` as `console` until the debuggee exists: it uses
  the DAP `process` event as well as `sessionStarted`, because GDB 15 starts the inferior on
  `launch` before `configurationDone` is answered. It also retags the known GDB prefixes during
  a session, so they reach the Debugger Console instead of the program page.
- `SuDapClient` advertises `supportsVariableType`, so GDB fills `Variable.type` for locals and
  registers; it is what the Variables/Registers Type column shows.

The Debugger Console input sends `evaluate` with the adapter's expression context and `frameId`
when stopped. DAP leaves `repl` to the adapter: lldb-dap evaluates an expression, while GDB
(and `cdt-gdb-adapter`) runs the text as a GDB CLI command, so `SuDapClient` picks `watch` for a
GDB-named adapter (`evaluateContextForProgram`) and `k+9` evaluates instead of failing with
`Undefined command`.

Debugger errors are shown in the Debug view's status label and the Debugger Console; they are
not compiler diagnostics and do not create Problems entries. DAP has no inferior-stdin channel,
so interactive stdin is not supported.

## 9. UI and plugins

- `gsdebugservice` registers `SuDebugService` Eager. Five view plugins split the UI:
  `gsdebugview` (`gusu.SuDebugView`: threads/frames tree, run control, Relaunch, status),
  `gsvariablesview` (`gusu.SuVariablesView`), `gsregistersview` (`gusu.SuRegistersView`),
  `gsbreakpointsview` (`gusu.SuBreakPointsView`) and `gsdebugconsole`
  (`gusu.SuDebuggerConsole`). `docs/debug-views-design.md` describes their layout and
  interaction.
- The Executables view is the regular launch entry (`Debug`, `Debug Configuration...`,
  `Attach to Process...`). The Debug view's tool bar keeps `Relaunch` for the last configuration.
- Starting a session switches the originating window to the profile's debug perspective
  (`gusu.SuCppDebugPerspective` or `gusu.SuRustDebugPerspective`) as soon as the adapter is
  accepted; it is the perspective that carries the debug views.
- Launch configuration is shared with Run: `SuLaunchConfiguration` stores a target's arguments,
  working directory and environment in the project INI (`run/<target>...`), and the debug
  dialog persists the other request fields (program, stop-at-main, stop-on-entry) in
  `gusu/debug/launch`. Project/artifact defaults reuse the Run service's artifact list, but the
  debug module does not depend on Build internals.
- Debug, Debug Configuration, and Relaunch go through `SuBuildGate`: the owning project is
  built in the artifact's configuration (Relaunch uses the active configuration) before the
  adapter starts. Attach and programs outside the workspace skip the build.
- Breakpoints are drawn with owner-keyed gutter marks and click dispatch under the
  `breakpoints` owner: the owner paints filled/hollow tokens and the click handler toggles the
  line. The Break Points view edits the same manager.
- The stopped frame's source line is shown with a `debugExecution` full-width decoration and a
  `debug-stackframe-active` gutter mark. A stop, step or breakpoint hit opens and reveals the
  line through SuEditorService; selecting another frame updates the decoration, double-clicking
  always reveals. Double-click in Variables opens the variable's declaration when the identifier
  can be resolved on the stopped line (otherwise it stays there); double-click in Break Points
  opens the breakpoint's line.

## 10. Failure and lifecycle rules

- Adapter missing/failed to start: one error is reported, the session ends, and no adapter
  process is left behind.
- Adapter crash/exit: the session ends; the console keeps the last output; there is no automatic
  restart. When the debuggee exits, the adapter's `terminated` event closes the session and shuts
  the adapter down; the user does not need to press Stop.
- The debug service is application-scoped. Closing the originating window does not end its
  session; Stop or application shutdown does. Application shutdown destroys the service, which
  destroys the adapter client and terminates its process.
- A second `startSession()` while a session is active is rejected with an error; there is one
  active session at a time.
- Malformed or oversized frame: stop the session and report, never grow the buffer.
- On Unix, all process termination goes through `SuProcessRunner`'s process group, so helpers
  die too; on Windows only the direct child is terminated.
- Adapter events not listed in §4 are ignored. A `capabilities` event merges the reported
  capabilities.

## 11. Testing

- `gusu_dap_client_test`: a fake Python adapter speaking DAP over stdio; verifies framing,
  initialize/initialized ordering, launch and attach, request/response correlation, output and
  stopped events, error responses, deferred configuration, the GDB configuration-before-launch
  ordering, the symbol preload and adapter termination.
- `gusu_dap_gdb_test`: real `gdb -i=dap` smoke test of the configuration-before-launch ordering
  and the symbol preload; skips when GDB is missing or older than 14.
- `gusu_debug_plugin_test`: real `gsdebugservice` with a fake adapter: session lifecycle,
  breakpoints, the main function breakpoint, configurationDone, attach, GDB configuration
  before launch, project debugger selection and the editor gutter anchors.
- `gusu_debug_session_test`: threads/frames/scopes/variables, per-thread stack cache, frame
  selection across threads, pointer/reference wrapping, evaluation, step/continue and
  generation-based invalidation.
- `gusu_debug_gdb_service_test`: real GDB debuggee covering stop at entry, stop at main, a
  source breakpoint with a preloaded file, Debugger Console evaluation and debuggee `stdout`
  category; skips when GDB
  is missing or older than 14.
- `gusu_debug_lldb_service_test`: real `lldb-dap` launch through the Debugger page selection
  path; skips when LLDB is unavailable.
- `gusu_debugger_preferences_test`, `gusu_debug_launch_dialog_test` and
  `gusu_debug_execution_line_test`: detection/selection, persisted launch values and the
  execution-line decoration.
- `gusu_debug_view_test` and `gusu_debug_perspective_test`: the five view plugins, their
  models, console routing, Run console debug page and the debug perspective layout.
