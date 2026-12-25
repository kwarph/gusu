# Debug Views and Layout Design

This document describes how the debugger is split across views and how those views talk to the
editor, the Run console and the perspectives. `docs/debug-design.md` is the authority for the
DAP client, the session model and the launch protocol.

## 1. View split

The debugger UI is split into five views:

| Plugin | View type | Content |
|---|---|---|
| `gsdebugview` | `gusu.SuDebugView` | Single-column `SuTreeView` over `SuDebugModel` and `QcwTreeProxyModel`: threads/frames (plus a dimmed last-session snapshot), Relaunch/Stop/Continue/Pause/Step, status label |
| `gsvariablesview` | `gusu.SuVariablesView` | Multi-column `SuTreeView` over `SuVariablesModel` and `QcwTreeProxyModel`: flat locals/arguments |
| `gsregistersview` | `gusu.SuRegistersView` | Flat `SuTableView` over `SuRegistersModel` and `QcwTableProxyModel` (registers have no hierarchy) |
| `gsbreakpointsview` | `gusu.SuBreakPointsView` | Flat `SuTableView` over `SuBreakpointsModel` and `QcwTableProxyModel`: one `file:line` row per breakpoint |
| `gsdebugconsole` | `gusu.SuDebuggerConsole` | Adapter output, session messages, REPL input and Find |

The Debug view is one tree: threads are root rows and frames are children fetched lazily per
thread. There is no per-thread combo box and no separate frame list. CPU cores are not part of
DAP and have no rows. The view type stays `gusu.SuDebugView` for saved layouts.

There is no Expressions view; the REPL in the Debugger Console covers temporary evaluation.
The Debug, Variables, Registers and Debugger Console views observe
`SuDebugService::sessionStarted`/`sessionEnded` and attach to the current `SuDebugSession`; the
Break Points view binds to the workspace `SuBreakpointManager`. The models are created by the
view creators, matching the "view model belongs to the creator" rule.

The Executables view is the regular launch entry: `Debug`, `Debug Configuration...` and
`Attach to Process...` live there (toolbar and context menu). The Debug view's toolbar keeps
run control and adds `Relaunch` for the last configuration.

## 2. Layout

### 2.1 Debug perspective

`SuCppDebugPerspective` and `SuRustDebugPerspective` build the same layout:

- `Left` column, full height: Project view on top, `LeftBottom` = Executables below it, split
  2:1 (Project : Executables).
- Center column: editors on top; the bottom row is split 1:1 between `Bottom` and `BottomRight`.
  `Bottom` holds Debug (current), Problems, Search Results and History as tabs. `BottomRight`
  is the tool folder: Break Points (current), Debugger Console, Run, Processes and Build
  console. The center column's top row and bottom row split 2:1.
- `Right` column, full height: Variables (current), Registers and Type Hierarchy as tabs.

The sizes are seeded after the perspective is on screen: side columns are 360 px, the left
column is 2:1 (Project : Executables), the center is 2:1 (editors : bottom row), and the bottom
halves are 1:1. The folders' minimum widths keep the side columns at 360 px. `QcwTabFolder`
keeps a host minimum separate from the tab-bar minimum and only raises the effective minimum,
so a font/style/renderer change (a theme switch) does not lower the side columns. The sizes are
never reset to the perspective defaults or to a minimum: user-set side and bottom sizes stay,
and only the editor area absorbs the extra splitter-handle and margin space a new window style
needs. `gusu_debug_perspective_test` and `gusu_rust_debug_perspective_test` check the folders,
default tabs and sizes, including QcwLight/QcwDark switches and the Framed -> Cards window
style.

The `C/C++` and Rust main perspectives keep their own layouts without the Debug view: Left is
Project view above Executables (2:1), Right holds Outline and Type Hierarchy, and the bottom
folder holds Problems, Search Results, Changes, History, Build console, VCS console, Run
console and Processes. Their default sizes are 360 px for the left and right columns, 300 px for
the bottom row and 2:1 for the left column (Project : Executables); the editor area keeps the
rest of the space. The side widths are expressed with `QcwTabFolder::setMinimumWidth(360)`.

### 2.2 Perspective switching

Starting a session switches the originating window to the profile's debug perspective
(`gusu.SuCppDebugPerspective` or `gusu.SuRustDebugPerspective`) as soon as the adapter is
accepted (`sessionStarting`), not after the first stop. When the perspective does not exist in
that window it is created through its perspective creator and opened. A session from another
window does not switch the receiving window.

## 3. Layers

### 3.1 Core (`core/debug`)

- `SuDebugSession` — raw DAP state. Frames are cached **per thread** so the tree can expand any
  thread without losing the selected one; a scope carries `registers` (presentation hint or
  the legacy "Registers" name), which is how the Variables and Registers views split the same
  scope list.
- `SuDebugService` — session lifecycle plus `originWindowId()`, `lastRequest()`, `relaunch()`
  and the output category: `output(category, text)`. Categories are DAP's `console`, `stdout`,
  `stderr`, `telemetry`; the adapter process's own stderr uses the private `adapter` category.
- Projections (owned by the views, not by the session; `docs/debug-design.md` §7 keeps the raw
  values in the session):
  - `SuDebugModel` — threads as roots, frames as lazy children, navigation roles.
  - `SuVariablesModel` — flat locals/arguments (`QcwTreeModel`), lazy children; globals
    filtered by `presentationHint`, pointer/reference wrappers collapsed.
  - `SuRegistersModel` — flat register table (`QcwTableModel`), no children.
  - `SuBreakpointsModel` — flat table over `SuBreakpointManager`: one row per breakpoint,
    `workspace/path:line` in the first column, checkable enabled state.
- `SuDebugLaunchDialog` — persists the launch request in `gusu/debug/launch`; shared by the
  Executables view and the Debug view's Relaunch.

### 3.2 Views and session lifetime

The Debug, Variables, Registers and Debugger Console views observe
`SuDebugService::sessionStarted`/`sessionEnded` and attach to the current `SuDebugSession`; the
Break Points view follows the workspace manager. The service owns the session; the views own
only their projections.

When a session ends the Debug view does not blank the tree: `SuDebugModel::finishSession()`
disconnects from the `SuDebugSession` before the service deletes it and keeps the rows that are
shown (the last stop's threads/frames) as a dimmed snapshot. The status label says
`Session ended: <program name>` (or `PID <n>` for an attach session) and its tooltip carries the
program path, arguments and working directory. Run control is disabled, `Relaunch` stays
enabled for the last request, and the next `sessionStarted` replaces the snapshot. Variables
and Registers clear with the session: only the Debug view keeps a snapshot, because it is the
view that identifies the session.

## 4. Output routing

- The debuggee's `stdout`/`stderr` go to a page of the per-window Run console
  (`gusu.SuRunConsoleHost`), titled `<program name> (Debug)` for a launch or
  `Attached Process (Debug)` for an attach, and look like a normal run page. The page is
  output-only (the input row is hidden) and its Stop/Run Again actions follow the debug
  session: Stop calls `SuDebugService::stopSession()`, Run Again calls `relaunch()`.
- Adapter output, evaluate results, session status and errors go to the **Debugger Console**
  view, which has the REPL input and Find. The Debugger Console never receives the debuggee's
  `stdout`/`stderr`.
- The adapter process's own stderr is tagged `adapter`, so it never reaches the Run console
  (which takes only `stdout`/`stderr`).
- GDB prints its own breakpoint/loader diagnostics on **stdout** (`No source file named ...`,
  `Breakpoint N ... pending.`, `No symbol table is loaded.`, `Function "..." not defined`), so
  category alone cannot separate them from the program's output. `SuDebugServiceImpl` routes
  `stdout`/`stderr` to the Debugger Console until the debuggee exists, using both
  `sessionStarted` and the DAP `process` event (GDB 15 starts the inferior on launch, before
  `configurationDone` is answered), and keeps the known GDB diagnostic prefixes out of the
  program page during a session.
- No new service is involved: the Run host is the UI aggregator for process output. A normal
  Run has no debug session and its process output keeps its category.

## 5. Navigation and selection

- A stopped event expands the current thread, selects the current frame and reveals the
  source at its line (centred), applies the `debugExecution` decoration and the
  `debug-stackframe-active` gutter mark. Steps do the same, so the editor always follows the
  debugger.
- Frame rows: selecting updates scopes/variables and (when the file is already open) the
  execution line; double-click opens and reveals the file. Expanding another thread fetches its
  stack without changing the selected one.
- Variables rows: double-click resolves the variable's declaration through the language service
  at the first whole-word occurrence of its name on the stopped line; when the name is not on
  that line, or the language service cannot answer, it stays on the stopped line.
- Break Point rows: double-click (or Enter) opens the breakpoint's file and line.
- The breakpoint gutter stays the owner of the toggle; the Break Points view edits the same
  `SuBreakpointManager`.
- When a session ends, the dimmed snapshot remains selectable for inspection; the next session
  replaces it.

## 6. View details

### 6.1 Debug view

- Toolbar: Relaunch, then Continue (F5), Pause, Step Over (F10), Step Into (F11), Step Out
  (Shift+F11), Stop (Shift+F5), with separators between groups.
- Continue is green only while a debuggee session exists and Stop is red only while it is
  active; both fall back to the fixed idle gray between sessions, matching Run Again/Stop in the
  Run console in both themes.
- Status: `No debug session`, `Starting debugger...` with a tooltip for adapters that load
  symbols, `Running`, `Stopped at breakpoint`, `Stopped at entry`, `Stopped: <reason>`,
  `Error: <message>`, and `Session ended: <program name>` for the retained snapshot.
- The status widget is exposed through `statusBarWidget()`; the view uses the shared
  `SuTreeView` base (expand/collapse, column configuration, saved expansion state). Sorting is
  disabled so the session order is kept.
- Expanding a thread whose stack has not been fetched sends `stackTrace` for that thread; the
  placeholder row is replaced when the response arrives.

### 6.2 Variables and Registers

- Variables shows one flat `name | value | type` tree; `Arguments`/`Locals` have no parent rows.
  A same-frame stop merges rows by variable name and emits `dataChanged` instead of clearing
  the tree, keeping expansion, selection and scroll position. A full rebuild happens on a
  session or top-frame/function change.
- The expanded name paths (`entry`, `entry/groupId`) survive a full rebuild while stepping in
  the same function; moving to another frame/function starts folded.
- DAP pointer/reference rows are shown as `*this`/`*ptr`, with the target type in the Type
  column; the synthetic `value` wrapper is collapsed. The DAP `globals` scope is filtered out.
- Registers is a flat `SuTableView` fed by `SuRegistersModel`; it takes the adapter's register
  scope and has no hierarchy. Both views follow the same `SuDebugSession`.

### 6.3 Break Points

- The list is a flat table, not a per-file tree: one row per breakpoint with the workspace
  display path and line (`gusu/apps/gusu_cpp/main.cpp:20`) in the Breakpoint column, the
  Condition and Hit Count columns next to it and the enabled check box on the row. This makes
  the number of breakpoints countable at a glance.
- The view is a `SuTableView` over `SuBreakpointsModel` (a `QcwTableModel`) and a
  `QcwTableProxyModel`, following Problems: the base supplies Copy, Export to CSV, Adjust
  Columns and per-column filters, while the breakpoint actions (Enable/Disable, Edit
  Breakpoint..., Remove, Remove All) sit after a separator in the toolbar and are also in the
  context menu.
- The model keeps its file-name/line order; header sorting starts disabled so the merged
  `file:line` text does not order `:12` before `:5`.
- The condition/hit-condition dialog edits both strings; the same manager supplies the editor
  gutter.

### 6.4 Debugger Console

- It is a `SuConsole` with the shared Find bar, Clear/Stop actions and a bottom REPL input
  line. Stop is wired to `SuDebugService::stopSession()`.
- It shows adapter output, session started/ended, stopped/continued status, errors, and
  evaluation results (`= value : type`). Debuggee stdout/stderr is excluded (see §4).
- Enter evaluates the text in the selected frame; Up/Down walk the command history.
- Errors stay in the console; there is no Problems panel for debugger state.

### 6.5 View bases

The Debug and Variables trees are `SuTreeView` over `QcwTreeModel` and `QcwTreeProxyModel`;
Registers and Break Points are `SuTableView` over `QcwTableModel` and `QcwTableProxyModel`.
All five debug views are borderless, the trees use a 16 px indentation, and
filter/expand/column actions come from the shared bases rather than hand-built widgets.

## 7. Testing

- `gusu_debug_view_test` drives the real plugins with the fake adapter: view types and bases,
  threads/frames, lazy per-thread stacks, Variables pointer wrapping and in-place updates,
  Registers, Break Points models and condition editing, Debugger Console filtering and
  evaluation, the Run console debug page, end-of-session snapshot and Relaunch.
- `gusu_debug_perspective_test` builds the real `C/C++ Debug` and `C/C++` perspectives in a
  window and checks every view's folder, the default tabs, the centre split ratios, the side
  column sizes and their preservation across theme and window-style switches.
- `gusu_rust_debug_perspective_test` checks the Rust debug perspective layout.
- `gusu_debug_gdb_service_test` uses the real `gdb -i=dap` and checks that the debuggee's stdout
  arrives with the `stdout` category (the Run console's input).
- `gusu_debug_execution_line_test` covers the execution-line decoration; the editor and plugin
  tests cover the gutter, breakpoint anchoring and navigation.
