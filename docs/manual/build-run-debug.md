# Build, run and debug

## Build configurations

The IDE supports CMake, Meson, Make and Cargo projects. A project can have one or more build
configurations (for example Debug and Release). Use the main toolbar's configuration selector or
the **Build** menu to choose the active configuration. The current configuration is part of
build/run/debug command labels and artifact discovery.

Python projects have no build configurations and expose no Build menu, configuration selector or
build settings page. See [Python projects](#python-projects) below.

Open the project's build-system page from **Build > Build Settings** or the toolbar gear. The
page contains system-specific fields such as the build directory, generator, compiler toolchain,
parallel jobs, extra arguments and Make-only options.

Each configuration also has ordered **configure**, **build**, **install** and **clean** steps. The
default is one system step per action; custom process steps can be inserted and reordered. Build
actions expand to the right sequence: Build runs configure then build, Rebuild runs clean then
configure then build.

**Clean** removes only the active configuration's build output. For a Cargo project that is the
active profile under `target/` (`target/debug` for Debug, `target/release` for Release), so other
profiles and the target directory remain.

The **Global** preferences can save modified editors before a build and can build the project
before a Run or Debug launch. A build refuses to start if saving fails, and a second build request
while one is active is rejected rather than silently cancelling the first.

**Global > Tool output encoding** decodes build, run and toolchain output, and encodes stdin text
sent to a running program. **System Default** follows the machine's locale; choose a legacy
encoding such as GBK when a Windows tool writes its output in the console code page. The setting
does not change the encoding of the project's source files.

## Language toolchains

C/C++ toolchains are discovered from GCC, Clang, MinGW and MSVC installations and can also be
entered manually. Select the default toolchain on the C/C++ page and per build system. Rust
toolchains are discovered from `rustup toolchain list` and manual rustc entries; the selected
toolchain supplies rustc and `RUSTUP_TOOLCHAIN` to Cargo, rust-analyzer and the debugger.

A missing compiler, build program or debugger is reported as a discovery/status problem; it does
not prevent the IDE from opening files.

## Python projects

The Python product uses the project interpreter instead of a build configuration. Choose it in
the **Python** selector on the main toolbar. **Preferences > Python > Interpreter**
manages the machine-wide interpreter list and offers Re-detect and Add Interpreter; the project
selection itself is stored in the project as `build/python/defaultToolchain`.

The Python editor's top-right toolbar and context menu offer **Run Current File** and
**Debug Current File**. They save a modified buffer, use the selected interpreter and run in the
Run console; debugging starts `debugpy` through the same interpreter. **Run** in the Run menu
(`Ctrl+F5`) has the same current-file meaning in the Python product, while **Shift+F5** stops the
window's runs. There is no Debug/Release choice.

Saved **Python run configurations** support a script path or a module name, arguments, working
directory, environment and an interpreter override. Add, edit, remove, run and debug them in the
**Run Configurations** view (docked below the project tree in both Python perspectives), or open
saved configurations from the **Run** menu. **Run > Run Configurations...** reveals the view.

The Project view in the Python product enables the **Python caches and environments** filter by
default, hiding `__pycache__`, `*.pyc`, `*.pyo`, `.venv`, `venv`, `.mypy_cache`, `.ruff_cache`
and `.pytest_cache`.

## Executables view

The C/C++ and Rust products' **Executables** view lists build artifacts from CMake File API,
CTest metadata and the build
system's artifact list, grouped by project, configuration and application/test. A filter bar
narrows the list, and **Show Tests** is off by default. Select an executable and choose Run,
Debug or Run Configuration, or double-click it to run.

**Run Configuration...** edits the arguments, working directory and environment shared by Run
and Debug for that target. The values are stored in the project's run settings and are reused by
Run Again and Debug Relaunch.

## Run

Run starts the selected executable, using the configured arguments/working directory/environment
and the build-before-launch gate. Output goes to the **Run** console. Each run gets a page; the
console host keeps a bounded number of pages, allows Run Again and Stop, and has a line-oriented
stdin input at the bottom for normal Run pages. Control sequences, Ctrl+D and Ctrl+C are not
interpreted by that input. Closing a page or window while a run is active asks the normal close
question.

**Ctrl+F5** runs the current target/fallback (`Run Current File` in the Python product) and
**Shift+F5** stops the window's active run. Build, Run and Debug outputs remain visible while
processes run.

## Debug

Debug launches the target under GDB (C/C++), lldb-dap (Rust, or C/C++ when selected) or debugpy
(Python). The
adapter is discovered from the machine's debugger lists; the C/C++ and Rust debugger preference
pages allow selecting a default or a manual adapter path. Launch configurations can also be
inspected and edited from the Executables view; Python run configurations are edited in the
**Run Configurations** view.

The Debug perspective provides:

- **Debug**: threads, call stack and run control (continue, step, stop);
- **Variables**: locals/arguments and expanded values, with pointer/reference expansion;
- **Registers**;
- **Break Points**: line and function breakpoints, conditions and the enabled state;
- **Debugger Console**: adapter output and REPL input.

Click the gutter to set a source breakpoint. Breakpoint anchors follow lines as the file is
edited. Starting a debug session switches to the product's Debug perspective. A debuggee's own
output goes to the Run console; adapter output and REPL traffic stay in the Debugger Console.
The Run console does not feed the debuggee's stdin during a debug session: DAP has no channel for
it in this preview, so the input row is hidden. Programs that read stdin can be exercised with
**Run**; debugging them with interactive input is not supported yet.

## Processes and status

The **Processes** view lists active Build, Run, Debug and language-server processes with PID and
start time. Stop requests graceful termination; Kill terminates immediately. The status bar shows
separate language-server and process widgets; clicking either reveals the Processes view. Closing
a window or the application terminates the processes it owns.

## Language servers

The C/C++ editor uses clangd, the Rust editor uses rust-analyzer and the Python editor uses the
selected type checker (basedpyright, pyright, pyrefly or ty). Configure their executable,
arguments and (for clangd) formatting fallback on the **Language Service** preferences pages.
Changes apply to new server sessions; restart a running server from the Processes view to apply
them immediately. The clangd background index is on by default because cross-file references
depend on it; disable it for very large trees if indexing costs too much. The Rust analyzer's
cargo check on save is off by default to avoid racing the IDE's own build.
