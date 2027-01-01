# Rust Debug Design

This document describes Rust debugging: a Cargo-built Rust binary is debugged with LLVM's
`lldb-dap` through the generic Debug service, the Executables view and the shared run/debug
launch configuration. The Rust IDE has a Debug perspective, and the debugger is discovered on
the first debug start without opening Preferences first.

Non-goals: a Rust test runner UI, CodeLLDB/MSVC, remote or embedded targets, and using
rust-analyzer as a DAP adapter. rust-analyzer is the language service; it supplies
diagnostics, symbols and navigation, not a debug session. Rust Debug uses the Cargo artifact
catalog, not rust-analyzer's experimental runnables.

## 1. Shared debug entry

- `SuExecutablesView` is the regular debug entry for every profile. Its Debug action or
  Debug Configuration dialog builds a `SuDebugLaunchRequest` from the selected artifact and
  the per-target `SuLaunchConfiguration` (arguments, environment, working directory), runs
  the generic build gate, then calls `SuDebugService::startSession()`.
- `SuExecutablesView::startDebug()` fills `adapterScope` from the project creator's
  `toolchainProviderId()`; `SuRustProjectCreator` returns `rust`, and the project setting
  `debug/debugger` can pin one entry.
- `rust/build/debugger` is registered by `SuRustToolchainProvider` with the same
  `SuDebuggerPreferencesPage`/`SuDebuggerScanner` pair as C/C++. LLDB is paired with
  `lldb-dap` (or `lldb-vscode`) by the scanner.
- `SuDebugServiceImpl` starts the selected DAP adapter when its entry has `dapSupported` (an
  LLDB entry runs `lldb-dap`), clears `DEBUGINFOD_URLS` unless opted in, sends
  `stopOnEntry`/the `main` function breakpoint and drives the generic DAP client.
- The debug service, DAP client, breakpoints, Variables/Registers/Break Points/Debugger
  Console views and the Run console are language-neutral and deployed to `lib/gusu/plugins/gusucommon`.

The Rust profile adds the debug perspective and the first-use debugger choice on top of these
shared pieces.

## 2. Debug flow

1. The user starts a target from the Executables view. The view builds a
   `SuDebugLaunchRequest` with `adapterScope = rust`, the selected artifact and the per-target
   launch configuration.
2. The shared build gate runs before the session; a failed or cancelled build does not start
   debugging.
3. `SuDebugServiceImpl` resolves the debugger: an explicit adapter override wins, then a
   project override, then the workspace default; when none resolves and the request has no
   explicit id, the lazy first-use discovery runs.
4. The service starts the selected DAP adapter (`lldb-dap` for an LLDB entry), clears
   `DEBUGINFOD_URLS` unless opt-in, and sends `stopOnEntry`/`stopAtMain`.
5. The origin window switches to `SuRustWindow::debugPerspectiveType()`.

## 3. Debug perspective

`plugins/ide/rust/debugperspective` (`gsrustdebugperspective`) mirrors
`gscppdebugperspective`:

- perspective id `gusu.SuRustDebugPerspective`, declared in `SuRustPerspectiveTypes`;
- left column: Rust ProjectView on top, Executables below (the regular debug entry);
- right column: Variables, Registers and Type Hierarchy;
- bottom row: Debug (with Problems, Search Results and VCS History), and a bottom-right tool
  folder with Break Points, Debugger Console, Run console, Processes and Build Console;
- plugin deployed with `gusu_deploy_plugin(... "lib/gusu/plugins/gusurust")`, so only the Rust
  product loads it;
- `SuRustWindow::debugPerspectiveType()` returns the debug perspective id.

The layout is intentionally identical to the C++ debug perspective; only the project view
type differs, so saved sessions never mix the two products' views.

## 4. First-use debugger discovery

With no `gusu/debug/adapter` override, `startSession()` resolves a valid project
`debug/debugger` id first, then the workspace default. When neither resolves and the caller
supplied a scope but no explicit `debuggerId`, the service scans the standard debugger kinds
once, stores the result in `SuDebuggerStore` for that scope, chooses a default and uses it:

- for `rust`, prefer a DAP-capable LLDB entry (`lldb` + `lldb-dap`); otherwise take the first
  DAP-capable entry; if no DAP-capable entry exists, the service falls back to `gdb -i=dap`;
- for other scopes, use the first DAP-capable entry in scanner order;
- write the chosen id as `gusu/debug/<scope>/default` so the Debugger page shows the same
  selection and the user can override it.

The scan runs lazily at the first debug start, not at application startup, so Rust startup
stays fast. An explicitly configured adapter, a valid project override and an existing
workspace default all take precedence over discovery. The adapter clears `DEBUGINFOD_URLS`
unless `gusu/debug/useDebuginfod` is enabled.

## 5. Launch request

The launch request uses the shared fields:

| Field | Value |
| --- | --- |
| `mode` | Launch |
| `program` | Cargo artifact path (`target/<profile>/<bin>`) |
| `arguments`/`environment` | per-target `SuLaunchConfiguration`, shared with Run |
| `workingDirectory` | launch configuration, else the project directory |
| `stopOnEntry` | from the debug dialog; `true` stops in the loader |
| `stopAtMain` | default `true`; the service adds a function breakpoint at `main` |
| `adapterScope` | `rust` |
| `debuggerId` | project setting `debug/debugger`, else the discovered default |

Debugging a Cargo test harness from the Tests group uses the same request with the harness
path; a dedicated test runner stays out of scope.

## 6. Tests

- `gusu_rust_debug_perspective_test`: loads the Rust project view, perspective and debug
  perspective plugins, creates the debug perspective and checks the named-folder layout and
  every view placement.
- `gusu_rust_debug_window_test`: creates a real `SuRustWindow`, starts a session with the
  window as origin and checks that it switches to `gusu.SuRustDebugPerspective`; skipped (77)
  when lldb/lldb-dap is missing.
- `gusu_rust_debug_test`: skipped (77) when `cargo` or `lldb-dap` is missing. Builds a small
  Cargo binary, leaves the rust debugger store empty, starts a session with
  `adapterScope = rust` and no explicit debugger, then checks:
  - the service discovered an LLDB entry and the session starts;
  - a line breakpoint at `main.rs:7` stops with that Rust source frame (path and line);
  - step over reaches the adapter and the session settles;
  - stopping the session ends it.
  On Windows the Step Over checks are skipped: Cargo's default MSVC toolchain emits PDB debug
  info, which LLDB supports only partially, and LLVM 20's `lldb-dap` crashes when stepping such
  a Rust binary. The C/C++ lldb-dap test still covers stepping on Windows.
- `gusu_rust_window_test` covers the window/perspective/project view wiring.

## 7. Limits and non-goals

- There is no Rust test-runner UI. A Cargo test harness is debugged through the same
  Executables request with the harness path.
- CodeLLDB and MSVC adapters, remote/embedded targets and rust-analyzer as a DAP adapter are
  not supported.
- Rust Debug uses the Cargo artifact catalog, not rust-analyzer's experimental runnables.
- `lldb-dap` is paired with LLDB by the debugger scanner. When no DAP-capable debugger is
  installed, the service falls back to `gdb -i=dap`.
