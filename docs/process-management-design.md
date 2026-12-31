# Process Management and Run stdin

This document covers the active process list shared by Build, Run, Debug and language servers,
and the line-oriented stdin input in normal Run pages.

## 1. Goals and scope

The active process list gives one place to see **what gusu is running** and to intervene. The
list shows only active processes, not a history:

| Kind | Registered by | Stop behavior |
|---|---|---|
| Build | `SuProcessRunner` metadata from `SuBuildServiceImpl` | graceful termination through the runner; the build job then completes through its normal result path |
| Run | `SuProcessRunner` metadata from `SuRunServiceImpl` | graceful termination through the runner |
| Debug | `SuProcessRunner` metadata from `SuDapClient` (the adapter, not the debuggee) | graceful adapter termination; immediate kill for Kill; the debug service ends the session |
| Language Server | `SuLspClient` registration | graceful `terminate()`; immediate `kill()` for Kill |
| Git network | `SuProcessRunner` metadata from `SuGitCommand` for fetch/pull/push | runner process-tree termination; the VCS result reports the command as canceled only via the service's own cancel path |
| Other | any producer that sets a process label | producer callback |

Processes view Stop/Kill invoke the producer callback captured at registration; they do not set
the feature's job-level cancel flag. For example, stopping a build there terminates its process
while the build job ends through its normal result path rather than as a canceled job. The
feature's own Stop action (the Build console or Build menu Stop, the Run console Stop) calls the
service's cancellation path.

Short-lived helper commands (compiler/toolchain scans, query Git commands, `rustc --version`) are
not registered. Network-facing Git commands (fetch/pull/push) are long-running and register as
`Other` (label `<Fetch|Pull|Push> — <repository>`), because a slow network can otherwise make the
operation look as if it disappeared. External applications opened through `Open With > System
Editor` are not children and are not listed.

The debuggee itself is not a row: the DAP adapter owns it, and stopping the adapter/session is the
intervention point.

## 2. Registry

`SuProcessRegistry` (`core/common`) is a process-wide active list:

```cpp
enum class SuProcessKind { Build, Run, Debug, LanguageServer, Other };
enum class SuProcessState { Running, Stopping };

struct SuProcessInfo {
    QString id;
    SuProcessKind kind;
    QString label;
    QString program;
    QStringList arguments;
    QString workingDirectory;
    qint64 pid;
    QDateTime startedAt;
    QString originWindowId;
    SuProcessState state;
};

QString addProcess(const SuProcessInfo&, std::function<void(bool force)> stop);
void removeProcess(const QString& id);
void setState(const QString& id, SuProcessState);
void requestStop(const QString& id, bool force);
QList<SuProcessInfo> processes() const;
```

- Producers register **after the child started** and remove on finish/destruction.
- `requestStop(id, false)` is the graceful path; `true` is immediate.
- The registry never owns a process and never guesses a service: the producer captures the stop
  callback (`SuProcessRunner` uses its own `requestTerminate`/`kill`; `SuLspClient` uses
  `terminate`/`kill`).
- Entries are ordered by start time and live only as long as the process.

## 3. Runner integration

`SuProcessRunner::Command` carries optional `processLabel`, `processKind` and `originWindowId`.
A non-empty label registers the process on the `QProcess::started` signal (PID is available
there); the runner removes it in `deliverFinished()` and in its destructor. `requestTerminate()`
and `kill()` move the registry state to `Stopping`.

Build, Run and the DAP adapter set the metadata:

- Build: `Build — <project>` / `Rebuild — <project>` / …
- Run: `Run: <target>`, with the origin window id
- Debug: `Debug adapter: <program file name>` (for example `Debug adapter: lldb-dap`; the
  adapter process, not the debuggee)
- Git network: `Fetch — <repository>` / `Pull — <repository>` / `Push — <repository>`; the same
  commands stream their output to the VCS console (`gsvcsconsole`).

`SuLspClient` owns a plain `QProcess`; it registers directly on `started` with kind
`LanguageServer`, the program file name as label, and its own terminate/kill callback. It
removes the entry on `finished` and in its destructor; a process that fails to start was never
registered.

## 4. Processes view

A shared view plugin `gsprocessesview` (`gusu.SuProcessesView`) projects the registry:

- Columns: Process, Type, PID, Started; tooltip carries the command line and working directory.
- Active rows only; a new build/run appears at the bottom and disappears on exit.
- Toolbar/context menu: **Stop** (graceful) and **Kill** (immediate), enabled for a selected row.
- The view is in the bottom console folder of the C++ and Rust main perspectives, and in the
  debug perspectives' tool folder. It is shared by both IDE products.

The view is a `SuTableView` over `SuProcessesModel`; it stores no process of its own.

### 4.1 Status bar indicator

`SuWindow` installs two permanent `SuProcessStatusWidget` instances in the status bar (not
per-view status widgets, so they stay visible while editing):

- the language-server widget shows only `LanguageServer` processes as `Language servers (N)`
  with no busy bar, because these are long-running and have no progress to report;
- the other-process widget shows every other kind with the busy `QProgressBar` plus
  the single process label or `N processes` (and `No processes` when empty);
- both widgets stay visible even when their process family is empty, and the busy bar hides
  only while the other-process list is empty;
- each tooltip lists its own process family and the click hint;
- clicking either button (or the other widget's progress area) calls
  `SuWindow::revealViewOfType(Processes)`.

Every window has its own widget but they all consume the same process-wide registry.

## 5. Run stdin

`SuProcessRunner` provides `stdinOpen` and `write()`; `SuDapClient` uses them, and Run uses them
for normal pages:

- `SuRunServiceImpl` sets `stdinOpen = true` for every normal Run.
- `SuRunService::writeInput(runId, bytes, error)` writes through the job's runner; unknown,
  finished or closed runs return false.
- Each normal Run page (`SuRunConsole`) has a bottom `QLineEdit` with a `>` prompt:
  - visible/enabled only while the run state is `Running`;
  - when it becomes visible (run starts or the page is shown) it takes focus, without stealing
    focus from a hidden or inactive run page;
  - Enter encodes the text plus `\n` with the configured tool output encoding (`System` by
    default) and sends those bytes; an unrepresentable character shows an error and sends
    nothing;
  - the console echoes the entered line because a pipe is not a terminal and the child does not
    echo it (the `>` is the input-row prompt);
  - the field is disabled/cleared on Stopping/Finished and on page reuse;
  - debug pages keep it hidden because their stdin belongs to the DAP adapter.

This is line-oriented stdin. Programs using `std::cin >> value`, `readLine()` or a guess-number
loop work. A real terminal is a non-goal: `isatty()`, curses, password prompts and terminal
control sequences are not supported. Ctrl+D (close stdin) and Ctrl+C (SIGINT) are not provided;
the input pipe closes when the process exits.

## 6. Tests

- `gusu_process_runner_test`: writes a line to `/bin/sh`'s stdin and checks the echoed result.
- `gusu_run_service_test`: `writeInput()` while Running; the child prints the received line; a
  write after finish fails.
- `gusu_run_console_test`: the active page shows/enables the input field, Enter reaches the
  child, the local echo appears and the field disables on finish.
- `gusu_process_registry_test`: runner metadata becomes a registry entry; the registry stop
  callback terminates it; the entry disappears on finish.
- `gusu_processes_view_test`: plugin/view creation, registry rows, Stop/Kill callbacks.
- `gusu_process_status_widget_test`: the two filtered widgets stay visible when idle, their
  label/count texts and tooltips stay separate, the language-server widget has no busy bar,
  and both click signals work.

## 7. Non-goals

- Process history or a finished-process list.
- Managing debuggee processes separately from the DAP adapter.
- Terminal emulation, PTY allocation, Ctrl+D/Ctrl+C, or interactive TUIs.
- Shell command construction: commands continue to be program + argument arrays.
