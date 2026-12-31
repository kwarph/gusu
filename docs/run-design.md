# gusu Run Service and Run Console Design

Audience: gusu core, build, C/C++ profile and view plugin developers.

Related documents: `docs/build-system-design.md`, `docs/console-design.md`,
`docs/process-management-design.md`, `docs/services-design.md`, `docs/ide-feature-isolation.md`,
`docs/view-reveal-design.md`, `docs/debug-design.md` and `AGENTS.md`.

This document covers two features that are deliberately kept separate:

1. **Executable collection and classification** - knowing which executable files the open
   projects have produced, grouped by build configuration (Debug/Release/...).
2. **Run** - starting one of those executables, owning its process, and showing its output in a
   per-window Run console host.

Build produces the files and owns the process path for builds. Run is a consumer of build
results, not a second build system and not a debugger.

The Python profile is the exception in the user interface: it has no build phase and starts
source scripts or modules from saved run configurations instead of build artifacts. The shared
Run service and Run console still own the process and its output; see §5.11.

## 1. Goals and non-goals

### Goals

- Show the executable files that exist under each open project's build directories.
- Classify them by build configuration, so Debug and Release binaries are not mixed.
- Refresh the list after a build and on explicit request without blocking the GUI.
- Start a selected executable with a well-defined working directory, arguments and environment.
- Keep stdout/stderr of every run, with one console page per run, in one Run host tab per window.
- Stop a run, close its page, and close the window without leaving orphan processes.
- Support several runs at the same time. Build and run remain independent services.
- Keep the process layer in `core`/a provider plugin and the presentation layer in view plugins.

### Non-goals

- Debugging, breakpoints, launch under a debugger and reverse debugging; those belong to the
  Debug module (`docs/debug-design.md`).
- A terminal. stdin is a line-oriented pipe with a bottom input row on a normal run page; there
  is no PTY or curses support (`docs/process-management-design.md` §5).
- A CTest test runner, coverage, profiling and remote run. Test binaries are listed after
  `Show Tests` and run directly without the test runner's arguments or environment.
- Auto-run after build.
- Persisting run output or processes across application restarts.
- Collecting executables from locations that are not build outputs. The CMake File API reports
  configured output paths; the filesystem fallback only scans build directories.
- Windows process-tree termination. Unix runs use a process group; on Windows only the direct
  child is terminated.

## 2. Existing platform

The Run feature builds on these facts:

- `SuBuildService` is an application/workspace-scoped service provided by `gsbuildservice`.
  It resolves a project's adapter and active configuration, runs configure/build/clean/install
  commands, and emits `stateChanged`, `output`, `diagnostic`, `progress` and `finished`.
- Build directories are `<project>/build/<configuration-id>` by default (Cargo uses
  `<project>/build` because it adds its profile directory itself); the active configuration is
  read from `build/activeConfiguration` and defaults to `debug`.
- A CMake build may place executables anywhere under the build directory (`build/debug/`,
  `build/debug/bin/`, or a multi-config `build/debug/Debug/`).
- `SuConsole` in `core/common` is a read-only, append-only `QcwView` with a find bar and a
  top-right Stop/Clear toolbar. `SuBuildConsole` is a thin wiring subclass.
- `docs/console-design.md` describes one Run host tab per window whose content is a tab folder
  with one `SuRunConsole` page per process. The host uses a local `QcwTabFolder` with
  docking/moving disabled.
- QCW docking supports a splitter folder below an existing folder
  (`QcwTabFolderContainer::createFolder(reference, qcw::BottomDockArea)`), and
  `QcwWindow::viewOfType()` / `revealViewOfType()` bring a view forward in any perspective.
- `SuPerspective` names the initial folders (`Left`, `Right`, `Bottom`, `LeftBottom`,
  `BottomRight`); restored perspectives rebuild their folders from saved state.

## 3. Architecture and ownership

```text
CMake adapter (optional File API metadata)     build directory scanner (fallback)
                    \                                  /
                     \                                /
                      SuBuildService
                   (build + artifact cache)
                       /            \
                      /              \
          SuExecutablesView     SuRunService (process lifecycle)
          (list/classification)        |
                                      | run-id-scoped output/state
                                      v
                           SuRunConsoleHost (one per window)
                             QcwTabFolder (local, ordered pages)
                             +-- SuRunConsole (run A)
                             +-- SuRunConsole (run B)
```

Ownership rules:

| Layer | Owns | Does not own |
|---|---|---|
| `SuBuildService` | build jobs, artifact cache | views, process of a run |
| `SuBuildArtifactScanner` | nothing; pure scan function | project objects, UI |
| `SuExecutablesModel` (view creator) | rows built from artifacts | filesystem state, run processes |
| `SuRunService` | processes, run ids, run states | console pages, windows |
| `SuRunConsoleHost` (per window) | tab pages, output display | process lifecycle |
| `SuIdeWindow` | Run menu and commands | process or console internals |

The dependency direction is:

```text
commands / views -> services -> adapters / filesystem
```

No plugin links another plugin. The view and console plugins know stable view-type ids and
service contracts only.

### 3.1 Why artifact collection belongs to Build

"An executable produced by this project" is a build result. The build service already knows:

- which project is open and where its build directory is;
- which configurations exist and which one is active;
- which build-system adapter is responsible;
- when a build has finished.

Putting the artifact catalog in the build service means the executable view does not re-read
project settings or re-implement configuration resolution, and builds and artifact discovery use
the same directory, generator, build type and environment rules. The run service stays
independent: it only receives a path and launch parameters.

## 4. Executable collection and classification

### 4.1 Records

`core/build/SuBuildTypes.h` declares the artifact kinds and records:

```cpp
enum class SuBuildArtifactKind
{
    Executable,
    SharedLibrary,
    StaticLibrary,
    Bundle,       // macOS .app; kind is still executable for launch purposes
    Other
};

struct SuBuildArtifact
{
    QString projectName;
    QString targetName;          // CMake target name, or file base name in the fallback
    QString path;                // absolute path to the file
    QString configurationId;     // "debug", "release", "relwithdebinfo", ...
    QString configurationLabel;  // "Debug", "Release", ...
    QString buildType;           // CMake build type when known
    QString buildDirectory;
    SuBuildArtifactKind kind { SuBuildArtifactKind::Other };
    bool isTest { false };       // registered as a test by the build system
    QStringList testNames;       // test names using this artifact; empty when not a test
    qint64 size { 0 };
    QDateTime modifiedAt;
    QString discovery;           // "cmake-file-api", "meson-introspect" or "scan"
};
```

`configurationId` is the identity used for grouping; `configurationLabel` is presentation and
must not be used as a key. The type does not assume only debug and release exist: a project can
define `asan`, `coverage`, `relwithdebinfo`, or another id. Debug/Release are the defaults and
the first two groups when they exist.

### 4.2 Configuration enumeration

The build service exposes a configuration catalog:

```cpp
virtual QList<SuBuildConfiguration>
configurationsForProject(const QString& projectName, QString* error = nullptr) const = 0;
```

The implementation resolves, in this order, and de-duplicates by normalized id:

1. the active configuration (`build/activeConfiguration`);
2. `debug` and `release` (the defaults used by the build engine);
3. every declared configuration under `build/configuration/<id>/` in the project settings;
4. existing child directories of `<project>/build/` that look like a configured build
   directory (`CMakeCache.txt`, `build.ninja`, `Makefile`, `CMakeFiles/` or
   `meson-private/coredata.dat`).

Step 4 is what makes an old build tree visible even if the project file never declared the
configuration. A build directory configured outside `<project>/build` is only found when it is
declared in project settings or is the active configuration; this is a documented limitation,
not a heuristic that scans the whole disk.

Each configuration is resolved with the same rules the Build menu uses: a private request
resolution keyed by configuration id supplies the build directory, generator, build type and
environment, and the public `requestForProject(project, action)` wrapper uses the active
configuration. The artifact catalog and Build therefore agree on every configuration field.

`SuBuildConfiguration::displayName` is filled with a stable label:

| id | label |
|---|---|
| `debug` | Debug |
| `release` | Release |
| `relwithdebinfo` | RelWithDebInfo |
| `minsizerel` | MinSizeRel |
| other | `<Capitalized id> (<build type>)`, or the capitalized id when no build type is configured |

### 4.3 Discovery: adapter metadata first, filesystem scan as fallback

#### Build-system hooks

`SuBuildSystem` has optional hooks for metadata and preparation:

```cpp
// SuBuildSystem
virtual bool prepareBuildDirectory(const SuBuildRequest& request, QString* error = nullptr);
virtual QList<SuBuildArtifact> artifacts(const SuBuildRequest& request) const;
virtual bool artifactsAreAuthoritative() const;
virtual QHash<QString, QStringList> testExecutables(const SuBuildRequest& request) const;
```

Defaults: `prepareBuildDirectory()` returns true, `artifacts()` returns an empty list and
`artifactsAreAuthoritative()` is false, so adapters without metadata keep working through the
fallback scanner. The build service calls `prepareBuildDirectory()` after creating the build
directory and before the first build command. `testExecutables()` maps executable paths to the
test names the build system registered; an empty map means the build system has no test
metadata and every artifact stays `isTest == false`.

#### CMake File API

CMake can report targets and their artifact paths per configuration. The CMake adapter writes
a File API query in `prepareBuildDirectory()`:

- `<build>/.cmake/api/v1/query/client-gusu/query.json` with
  `{"requests":[{"kind":"codemodel","version":2}]}`;
- after configure, reads the newest `<build>/.cmake/api/v1/reply/codemodel-v2-*.json`, follows
  the codemodel entry, and reads the target JSON files.

The codemodel provides:

- the configuration list (`codemodel.configurations[]`);
- for each configuration, the targets with their `jsonFile` references;
- per target JSON: name, type (`EXECUTABLE`, `SHARED_LIBRARY`, `STATIC_LIBRARY`, ...) and the
  artifact paths for that configuration.

The parser therefore iterates `configurations[] -> targets[] -> jsonFile`, not a single flat
target list. This is why a multi-config generator (`Ninja Multi-Config`, multi-config IDE generators) yields
`Debug/app`, `Release/app`, ... with the right configuration and no path guessing. Artifact
paths are relative to the top-level build directory and are resolved against it before the
existence check. A multi-config reply can contain several configurations; the build service
merges the per-configuration plans and de-duplicates by `configurationId + canonical path`.
The adapter returns records only for files that exist; a target that has not been built is
simply absent from the list. This metadata distinguishes executables from shared libraries and
reports multi-config artifacts correctly.

#### Meson introspection

The Meson adapter reads the JSON files Meson writes under `meson-info/` and starts no
`meson introspect` process. `intro-targets.json` supplies target type, name and output paths
for existing executable and shared-library files; `intro-tests.json` supplies the registered
test names. Records use `discovery == "meson-introspect"`.

#### Cargo

The Cargo adapter scans the target directory itself (`<project>/build`) and filters Cargo's
build-script executables and the compiler plumbing under `<profile>/build/` that is not a
registered test harness. Artifacts keep `discovery == "scan"`; the Cargo fingerprint registry
supplies test names. The adapter reports itself authoritative, so "no runnable targets" does
not re-introduce the unfiltered scan.

#### Filesystem fallback

When the adapter returns no artifacts and is not authoritative (no File API reply, an older
build tree, a Make project), scan each configuration's build directory:

- recurse with a depth limit of 64 and prune `CMakeFiles/`, `.git/`, `.cache/`, `Testing/`,
  `CMakeScratch/`, `CMakeTmp/`, `_deps/` and `CMakeFiles/*` probe binaries;
- consider regular files with the executable bit set; on Windows require `.exe` or `.com`;
- read the first bytes and require a native executable signature (ELF, PE, Mach-O) so shell
  scripts and generated CMake scripts are not listed;
- exclude shared/static library suffixes (`.so`, `.so.*`, `.dylib`, `.a`, `.lib`, `.dll`,
  `.pdb`) and object files (`.o`, `.obj`);
- canonicalize paths and de-duplicate; file symlinks are followed, directory symlinks are not;
- map the file to the scan root's configuration id; if the first path segment names a known
  configuration subdirectory (`Debug/`, `Release/`, `RelWithDebInfo/`, `MinSizeRel/`), use that
  subdirectory as the configuration;
- target name = file base name (without `.exe` on Windows).

The fallback stops after 100,000 entries and returns the entries found so far. It cannot prove
that a file is a project target; it relies on pruning and on native binary signatures.

#### Merge rule

For each configuration:

1. take the adapter's existing artifacts;
2. if the adapter returned nothing and is not authoritative, append fallback scan results;
3. if the adapter returned some artifacts, do not scan that configuration (this avoids listing
   helper binaries the adapter correctly identified as libraries or utilities).

Test metadata is applied to artifacts from either path. The snapshot is de-duplicated by
`configurationId + canonical path` and sorted by configuration rank (Debug, Release,
RelWithDebInfo, MinSizeRel, then other ids), target name and path. The `discovery` field records
the source for diagnostics and tests.

#### Test executables

Test binaries are build artifacts too, but a project like gusu has dozens of test
executables, and running one directly bypasses the test runner's arguments, environment and
working directory. The catalog therefore keeps them and marks them; the view hides them by
default and offers an explicit **Show Tests** switch. No information is lost, and the default
list stays a list of runnable applications.

- `isTest` is filled from the build system's test registry, not from a path or a name
  heuristic. For CMake, the adapter reads the generated `CTestTestfile.cmake` files, matches
  each test command's executable path to artifact paths, and fills `testNames`. Only a **bare**
  command counts: `add_test(NAME app_test COMMAND app_test)` marks `app_test`, while an
  application smoke test such as `add_test(NAME app_help COMMAND app --help)` does not mark the
  application binary because the command carries arguments. A binary used by both an
  application and a bare test command is marked as a test. A test whose command is a
  wrapper/launcher stays unmatched because the command is the wrapper.
- For Meson, `intro-tests.json` supplies the registered test names mapped to their executable
  paths.
- For Cargo, `SuCargoTestRegistry` reads the fingerprint directories Cargo writes for each
  compiled unit. A test unit is named `test-<kind>-<target>` and shares its unit hash with the
  executable; both the `deps/<target>-<hash>` layout and the
  `build/<pkg>/<hash>/out/<target>-<hash>` layout are recognised. The Cargo target name fills
  the single `testNames` entry (the individual Rust test functions are not run from here).
- Multi-config builds are read per configuration, so `Debug/app_test` and `Release/app_test`
  are marked independently.
- A test that cannot be registered (a build system without test metadata such as Make, a bare
  executable in a build directory) stays `isTest == false`. "test" is not inferred from a
  `tests/` directory or a `_test` suffix: both would misclassify legitimate tools.
- Test artifacts are not part of the default Run target. They are hidden by default; the
  **Show Tests** action (default off, persisted in `gusu/run/executables/showTests`) reveals
  them under a `Tests (N)` group. Running one explicitly from the view is allowed; the view
  tooltip notes that the test runner's environment/arguments are not applied.

### 4.4 Cache and refresh

The build service keeps a per-project snapshot:

```cpp
virtual QList<SuBuildArtifact> artifactsForProject(const QString& projectName) const = 0;
virtual void refreshArtifacts(const QString& projectName = {}) = 0;  // empty = all open projects

signals:
    void artifactsChanged(const QString& projectName,
                          const QList<SuBuildArtifact>& artifacts);
    void artifactRefreshFailed(const QString& projectName, const QString& message);
```

Rules:

- The cache is process-local; nothing is persisted.
- `artifactsForProject()` returns the last snapshot and never scans.
- `refreshArtifacts()` runs the expensive part on a worker thread and emits on the GUI thread.
  Adapter discovery (`artifacts()`, `testExecutables()`) and the fallback filesystem scan both
  run there; only configuration resolution stays on the GUI thread. A large CMake File API
  reply (one JSON per target) therefore does not delay window restore. A generation counter per
  project drops a stale result when a newer refresh or a project removal wins.
- Refresh triggers:
  - a build finishes (success or failure) for that project;
  - a project is added, opened, removed, renamed or relocated;
  - the executable view creator attaches to the build service or the user presses Refresh;
  - the active configuration changes through the Build configuration selector or the Build
    Steps page.
- A refresh that cannot resolve configurations or an adapter keeps the previous snapshot and
  emits `artifactRefreshFailed`; an empty result is a valid snapshot.
- The service sorts the snapshot and de-duplicates it, but does not group it into UI rows or
  decide which artifact is the "main" executable. That belongs to the view and the run commands.
- Test marking is part of the snapshot. A missing test registry is not an error; it only means
  `isTest` stays false for every artifact in that project.

Project removal clears the project's snapshot and emits an empty list. Closing a project keeps
the build service's cache while the project object exists; the executable view lists only open
projects, so its creator removes closed projects from the model.

### 4.5 Artifact collection tests

- `gusu_artifact_scanner_test`: Debug/Release grouping, a library excluded, a script excluded
  by signature, a `CMakeFiles/` probe pruned, and multi-config Debug/Release classification.
- `gusu_cmake_metadata_test`: File API query/reply parsing with executable and library
  targets, and CTest bare-command versus argument-command matching.
- `gusu_build_artifact_test`: configuration enumeration order, async worker discovery, CTest
  test marking and snapshot caching.
- `gusu_build_artifact_cmake_test`: real CMake configure/build, File API artifacts and CTest
  metadata.

## 5. Executable list view

### 5.1 Placement decision

The executable list is an independent view docked below ProjectView, not a splitter inside
ProjectView, because:

- each QCW view has its own creator, model, toolbar, close/floating behaviour, and saved
  layout entry; fusing a second model into `SuProjectView` would make that view own two
  unrelated data sets;
- the executable list must be hideable/movable/floating independently; a nested splitter
  inside ProjectView cannot be detached or shown in another window;
- QCW provides a vertical splitter folder, so the "splitter" requirement is satisfied without
  custom widget code;
- view-reveal and session restore work on the existing view infrastructure;
- tests can cover the model and the view without standing up the project tree.

A composite view would mix the project model's lazy loading and expansion state with the
artifact model and make layout persistence ambiguous.

### 5.2 Layout

All four profile perspectives create a named folder, `LeftBottom`, below `Left`:

```cpp
auto* left = getFolder(SuNamedFolders::Left);
auto* executablesFolder = createNamedFolder(SuNamedFolders::LeftBottom, left,
                                            qcw::BottomDockArea);
```

`SuPerspective` provides a protected `createNamedFolder(name, reference, area)` helper and the
matching entry in `SuNamedFolders`, so a profile perspective can add a folder without knowing
the container internals. The folder:

- uses `EmptyFolderAction::Hide` through the helper;
- splits the left column 2:1 (`ProjectView` on top, `Executables` below); the splitter sizes
  are persisted by QCW;
- is created in `SuCppPerspective::createInitialLayout()`,
  `SuCppDebugPerspective::createInitialLayout()`, `SuRustPerspective::createInitialLayout()`
  and `SuRustDebugPerspective::createInitialLayout()`, each of which adds the `Executables`
  view tab.

A restored perspective rebuilds the nested splitter from saved state. A saved perspective
without this folder has no Executables tab until `Reset Perspective` (or a fresh window);
restored layouts are not rewritten silently.

### 5.3 View composition

Plugin `gsexecutablesview` under `plugins/executablesview`:

- `SuExecutablesView : SuTreeView` - tree with the shared tree actions (filter, Expand All /
  Collapse All, column configuration) plus its own top-right launch, Refresh and Show Tests
  actions;
- `SuExecutablesModel : QcwTreeModel` - rows, stable roles, incremental update;
- `SuExecutablesProxyModel : QcwTreeProxyModel` - text filter over target and path, plus the
  `Show Tests` gate;
- `SuExecutablesViewCreator : QcwViewCreator` - single instance per window, owns the
  process-wide model (one model; every view gets its own proxy), like ProjectView and Problems.

The creator:

- subscribes to `SuBuildService::artifactsChanged` and `artifactRefreshFailed`;
- subscribes to `SuProjectManager` add/remove/open/close/rename to add or remove root rows;
- on `doCreate()`, fills the model from `artifactsForProject()` for every open project;
- on first attachment to the build service, asks the build service to refresh;
- on view Refresh, calls `refreshArtifacts()` for all open projects.

The model is process-wide because the artifact catalog is workspace-wide. Per-view sorting and
filtering belong to the proxy. Selection is per view.

### 5.4 Rows and roles

Default tree shape (`Show Tests` off):

```text
Project A                         (project root)
  Debug                           (configuration group)
    app                           (application executable)
    tool
  Release
    app
Project B
  Debug
    tool
```

With `Show Tests` on:

```text
Project A
  Debug
    app
    tool
    Tests (2)                     (test group)
      app_test
      tool_test
  Release
    app
```

- Project rows show the project name.
- Configuration rows show the display label and the build directory in the tooltip.
- Executable rows show `targetName`; the tooltip carries the absolute path, configuration,
  size and last-modified time. Test rows also list their test names and note that the test
  runner's environment/arguments are not applied.
- Application executables are direct children of their configuration. Test artifacts are
  filtered out by default; when `Show Tests` is on they are collected under a `Tests (N)`
  group so a project with many test binaries stays readable.
- Only `kind == Executable` artifacts are offered to the model; libraries, bundles and other
  kinds remain in the build-service snapshot but are not listed.

Roles (`SuExecutablesModel::Role`, starting at `Qt::UserRole + 100`):

```cpp
enum Role
{
    ProjectRole = Qt::UserRole + 100,
    ConfigurationIdRole,
    ConfigurationLabelRole,
    PathRole,
    TargetRole,
    KindRole,
    IsTestRole,
    TestNamesRole,
    IsTestsGroupRole,
    ArtifactRole          // QVariant::fromValue(SuBuildArtifact)
};
```

The `ArtifactRole` lets the Run action construct a `SuRunRequest` without re-reading the
filesystem.

The model builds rows in artifact catalog order: projects by name, configurations by catalog
rank (Debug, Release, RelWithDebInfo, MinSizeRel, then other ids), applications by target name,
then the `Tests` group. The view enables sorting on the first column and the creator sorts it
ascending, so rows display in label order within each parent.

The model updates groups incrementally:

- if a project's artifact list changes, keep the existing project and configuration items;
- remove and rebuild the executable children of a configuration from the new snapshot;
- expand project and configuration rows by default on first creation; preserve a user's
  collapsed state across refreshes;
- start a `Tests` group collapsed.

A configuration whose only artifacts are tests is hidden while `Show Tests` is off.

### 5.5 Actions

Top-right toolbar (icon-only, like Outline/Problems), in this order:

| Action | Behaviour |
|---|---|
| Run | Runs the selected executable after building its project; disabled when the selection is not an executable or the run service is unavailable |
| Run Configuration... | Edits the arguments, working directory and environment the selected executable's Run and Debug share (see §5.9) |
| Debug | Debugs the selected executable with its launch configuration after building its project; disabled without a debug service or selection |
| Debug Configuration... | Edits the launch configuration and starts debugging |
| Refresh | Calls `SuBuildService::refreshArtifacts()` for all open projects |
| Show Tests | Checkable, default off; reveals or hides `isTest` artifacts and the `Tests` groups; persisted in `gusu/run/executables/showTests` |

The toolbar keeps the launch actions in the order Run, Run Configuration..., Debug, Debug
Configuration..., then Refresh, Show Tests and the standard Expand All/Collapse All actions.

Context menu:

- Run
- Run Configuration...
- Debug
- Debug Configuration...
- Attach to Process...
- Open Containing Folder
- Copy Path
- Refresh (view-level)
- Show Tests
- the standard Expand All/Collapse All/Filter entries from `SuTreeView`

Double-click and Enter run the selected executable through the same build-then-run path. The
Run action:

1. requires a run service and a selected executable;
2. builds the owning project through `SuBuildGate` in the artifact's configuration;
3. checks that the artifact file still exists and is runnable: a native artifact needs the
   executable bit, while a `Script` artifact needs its `runnerProgram` and the script file (a
   missing file is reported in the status bar and triggers an artifact refresh);
4. loads the target's launch configuration (§5.9);
5. builds a `SuRunRequest` from the artifact:
   - project name/directory, target name;
   - for a native artifact the executable path is the artifact path; for a `Script` artifact it
     is `runnerProgram` and the arguments start with `runnerArguments` plus the script path;
   - configuration id/label and build directory;
   - arguments, environment and working directory from the launch configuration; an empty
     working directory means the project directory;
6. calls `SuRunService::start(request, this, &error)`.

`Debug` uses `SuDebugLaunchDialog::lastRequest()` for the adapter switches, fills the program
from the artifact and the arguments/environment/working directory from the shared launch
configuration, fills `adapterScope` and the project's `debug/debugger` override from the
project, then builds and calls `SuDebugService::startSession()`. A `Script` artifact also fills
`interpreter` (the DAP `python` field), `adapterProgram`/`adapterArguments` and disables the
native `stopAtMain` breakpoint; the direct adapter wins over the debugger store. `Debug Configuration...`
prefills `SuDebugLaunchDialog` from the same values, writes the accepted arguments/environment/
working directory back to the shared launch configuration, and then builds and starts the
session; when the program has no owning project it starts without a build. `Attach to Process...`
asks for a pid and starts an attach session without a build.

The view does not own the process or the console; the service and the Run host do.

### 5.6 "Current project" scope

The Executables view shows all open projects, grouped, because:

- the view is workspace-wide and is docked next to a ProjectView that itself shows all open
  projects;
- multiple projects are common in one workspace and hiding them would make the view wrong
  after switching selection;
- "current project" is not a workspace-level fact (two windows can show different projects).

Project and configuration groups are expanded on first show; a `Tests` group starts collapsed.
There is no per-window current-project filter; a strict single-project mode belongs in the
proxy (`ProjectRole` filter), not in the catalog.

The Run menu's window fallback (Ctrl+F5) skips artifacts with `isTest == true`. Tests are
reachable by enabling `Show Tests` and selecting one explicitly.

### 5.7 Empty and error states

- No open projects: empty tree; Run disabled.
- Open projects but no artifacts: empty tree; Run stays disabled until an artifact exists.
- Refresh failure: the previous snapshot stays visible; the view creator logs the project and
  message as a warning.
- Artifact disappears: Run reports "The executable no longer exists" in the status bar and
  triggers an artifact refresh for the project.

### 5.8 View tests

- `gusu_executables_model_test`: project/configuration/executable rows, Debug before Release,
  configuration id and artifact roles, the `Tests (N)` group, the `Show Tests` proxy gate, a
  tests-only configuration hidden while tests are off, and clearing projects.

### 5.9 Launch configuration (run and debug)

A target's arguments, working directory and environment are one configuration shared by Run and
Debug, so an executable is configured once. `SuLaunchConfiguration` (core/run) stores it in the
project INI:

- `run/<target>/arguments` (string list), `run/<target>/workingDirectory` (empty = project
  directory) and `run/<target>/environment` (KEY=VALUE lines); an empty target name uses the
  shared `run/default/` entry. A missing entry is an empty configuration.
- `Run Configuration...` in the Executables view edits the three fields for the selected
  artifact (`SuRunConfigurationDialog`). OK writes them; a malformed environment line is
  reported and keeps the dialog open; a write failure is reported instead of silently lost.
- The Run action fills `SuRunRequest.arguments/environment/workingDirectory` from it.
- The Debug actions start from the same values: `SuDebugLaunchDialog` is prefilled with them
  and writes them back on OK. The dialog's own persisted entry (`gusu/debug/launch`) holds the
  full launch request, including the stop-at-main and stop-on-entry switches; the adapter and
  debugger choice come from the Debugger preferences page or the project's `debug/debugger`
  override. A debug launch without the dialog (plain Debug) uses the stored launch
  configuration too.

The argument field uses double quotes and backslash escapes; `suJoinArguments` and
`suSplitArguments` are exact inverses, so an argument containing spaces or quotes survives the
dialog unchanged.

### 5.10 Build before launch

`SuBuildGate` (core/build) sequences a build and a launch for the Run and Debug entry points; it
never starts the process itself.

- The Executables view's Run, Debug and Debug Configuration, and the window's default Run,
  build the owning project in the artifact's configuration.
- The Run console's Run Again builds the page's project in the page's configuration; the Debug
  view's Relaunch and the Run console's debug-page Run Again build the project in its active
  configuration.
- Attach, and programs with no owning project, start without a build.
- A successful build is required before the process starts. A failed build or a request that
  cannot start reports its message and starts nothing.
- A build already running for the same project is joined instead of duplicated; otherwise a
  fresh build starts even when the project was built before.
- One request is pending at a time. A second launch replaces the first completion, and
  `cancel()` drops it without a callback.
- The workspace default `gusu/build/buildBeforeRun` (with the project override
  `build/buildBeforeRun`, default on) disables the pre-launch build and starts with the
  existing binary.
- Before a build, the build service saves the project's dirty editors itself, subject to
  `gusu/build/saveBeforeBuild` (see `docs/build-system-design.md`).

### 5.11 Interpreted run configurations (Python)

The Python profile bypasses the artifact/Executables surface entirely. `SuPythonWindow` is
constructed with the profile's Build UI disabled, so it creates no Build menu, no toolbar
configuration selector and no Build Settings entry point. The Build service still exists
internally for language services that consult it, but Python Run and Debug do not pass through
`SuBuildGate`.

The interpreter is chosen in the main toolbar. The selector lists the machine-wide
`SuInterpreterStore` entries plus **Auto (project environment)** and writes the active project's
`build/python/defaultToolchain`. Python has no Debug/Release build configurations.

`SuPythonRunConfiguration` (in `gusuPythonCommon`) is the script/module target model:

- script path or module name;
- arguments, working directory and KEY=VALUE environment;
- optional interpreter id override (empty uses the project selection).

`SuPythonRunConfigurationStore` keeps the list in the project INI under
`run/python/configurations` (JSON). `SuPythonExecution` is the single launcher:
`runRequest()` and `debugRequest()` turn a configuration into a `SuRunRequest` or
`SuDebugLaunchRequest`, and `runEditorFile()` saves a modified editor, resolves its owning
project and runs or debugs that file. A module run passes `-m <module>`;
`SuDebugLaunchRequest::moduleName` becomes the DAP `module` field. Python debugging always uses
`<selected interpreter> -m debugpy.adapter`, sends the interpreter as DAP `python`, and disables
`stopAtMain`.

The UI surfaces are:

- the Python editor's top-right **Run Current File** / **Debug Current File** actions and the
  same two context-menu entries;
- the Run menu's primary action (`Run Current File`, `Ctrl+F5`), `Debug Current File`
  (`Shift+F9`), `Run Configurations...`, and the saved configurations listed under a separator;
- the **Run Configurations** view in both Python perspectives, with Run, Debug, Run Current
  File, Debug Current File, Add, Edit and Remove; the Add/Edit dialog edits every field above.

The Python perspective replaces the Executables view with Run Configurations and does not install
the Build console. Run configurations have no before-launch build step. `gusu_python_run_config_test`
covers project storage, interpreter resolution, script/module requests, real script and module
runs and editor save-before-run; `gusu_python_window_test` checks the profile surfaces and Run
menu entries.

## 6. Run service

### 6.1 Scope and protocol

`SuRunService` is application/workspace-scoped, like `SuBuildService`. It is a `QObject` +
`SuService` contract in `core/run` whose implementation is `SuRunServiceImpl` in
`plugins/runservice`, registered Eager by that plugin.

```cpp
enum class SuRunStream { Stdout, Stderr };
enum class SuRunState { Starting, Running, Stopping, Finished };

struct SuRunRequest
{
    QString projectName;
    QString projectDirectory;    // used for the default working directory
    QString targetName;          // display name; may equal the file base name
    QString executablePath;      // absolute
    QString configurationId;
    QString configurationLabel;
    QString buildDirectory;
    QString workingDirectory;    // empty = project root, then executable directory
    QStringList arguments;
    QMap<QString, QString> environment;  // additions/overrides on the system environment
};

struct SuRunInfo
{
    QString runId;
    QString originWindowId;      // empty when started without a window
    QString projectName;
    QString targetName;
    QString executablePath;
    QString configurationId;
    QString configurationLabel;
    QString workingDirectory;
    QStringList arguments;
    QMap<QString, QString> environment;
    QDateTime startedAt;
};

struct SuRunOutput
{
    QString runId;
    SuRunStream stream { SuRunStream::Stdout };
    QString text;                // decoded with the tool output encoding
    qint64 sequence { 0 };
    QDateTime timestamp;
};

struct SuRunResult
{
    QString runId;
    QString projectName;
    QString executablePath;
    int exitCode { 0 };
    bool crashed { false };
    bool canceled { false };
    qint64 durationMs { 0 };
    QString message;
};
```

```cpp
class GUSU_EXPORT SuRunService : public QObject, public SuService
{
    Q_OBJECT
public:
    explicit SuRunService(QObject* parent = nullptr);
    QString serviceName() const override;

    /// Starts a run and returns its id; empty id + error on a synchronous validation failure.
    virtual QString start(const SuRunRequest& request,
                          QWidget* origin,
                          QString* error = nullptr) = 0;

    /// Requests termination of one run. Unknown or finished ids are ignored.
    virtual void terminate(const QString& runId) = 0;

    /// Terminates every active run of the window @p origin belongs to.
    virtual void terminateForWindow(QWidget* origin) = 0;

    /// Writes @p data to a running run's stdin. Returns false when the run is unknown,
    /// finished, or its input pipe is closed; @p error receives the reason.
    virtual bool writeInput(const QString& runId, const QByteArray& data, QString* error = nullptr) = 0;

    virtual bool isRunning(const QString& runId) const = 0;

    /// Number of active runs started from @p origin's window; 0 when no window is found.
    virtual int activeRunCountForWindow(QWidget* origin) const = 0;

signals:
    void started(const SuRunInfo& info);
    void stateChanged(const QString& runId, SuRunState state);
    void output(const SuRunOutput& output);
    void finished(const SuRunResult& result);
};
```

`origin` follows the search service convention: a view answers its `owningWindow()`, any other
widget uses its top-level window, and the active window is the last resort. The service stores
the resolved window id in `SuRunInfo`; it never stores a `QWidget*` or a window pointer.

### 6.2 Execution semantics

- One `SuProcessRunner` per run id; several runs may be active at once.
- `runId` is a UUID generated by the service. The caller does not supply it.
- Direct program + argument list; no shell and no string concatenation.
- Working directory, in order: request value -> `projectDirectory` -> executable's directory.
  Invalid working directory fails the start synchronously.
- Environment: system environment plus request overrides. The request's environment comes from
  the target's launch configuration (§5.9); the runner merges it over the system environment.
- stdout and stderr stay separate (`QProcess::SeparateChannels`) and are reported through
  `SuRunStream`. The console presents them in arrival order. Merging channels is not the
  service's decision.
- stdin stays open as a pipe; `writeInput()` writes bytes to the running child. Terminal input
  is not provided.
- The process runs on the GUI thread through `QProcess`; reads are non-blocking.
- State sequence: `started` is emitted, then `Starting` -> `Running` -> (`Stopping`) ->
  `Finished`. A process that fails to start ends in `Finished` with `message` explaining the
  failure. `finished` is emitted once; output for a finished run is ignored.
- `start()` validates:
  - non-empty executable path;
  - the file exists, is a regular file and is executable;
  - the working directory exists and is a directory.
  A validation failure returns an empty run id and leaves no process/job behind.

### 6.3 Termination and process trees

`terminate(runId)`:

1. marks the job `canceled`, emits `Stopping`, and sends a graceful termination request;
2. if the process is still running after a grace period (default 3 s), kills it;
3. emits `finished` with `canceled = true` and the actual exit code/status.

Cancellation is timer-based and must not block the GUI thread; unlike the build runner's
`cancel()`/`waitForFinished(1000)` path, Run uses the runner's asynchronous
`requestTerminate(graceMs)`.

Process-tree handling is platform-specific:

- Unix: start the child in its own session/process group and signal the group (SIGTERM, then
  SIGKILL), so helper processes and `sh -c` children do not survive;
- Windows: only the direct child is terminated.

If a run is not canceled and the main process exits, its children are not forcibly killed:
they are no longer part of that run. This is a deliberate difference from termination.

### 6.4 Service lifecycle

- `initialize()`/`start()` are no-ops; there is no state to restore.
- `stop()` and destruction kill every active run and wait briefly for each. They must not leave
  a child process that outlives the application.
- `terminateForWindow(origin)` is the window-level Stop command: it resolves the window id and
  terminates every active run whose `originWindowId` matches. The Run host's per-page Stop uses
  `terminate(runId)` instead.
- `activeRunCountForWindow(origin)` enables the Run menu's Stop command while that window has
  active runs.
- A project removal does not kill a running process; the process is already independent. The
  console page stays until the run ends or the user closes it.

### 6.5 Process runner reuse

The generic `SuProcessRunner` lives in `core/common` with a neutral channel enum, separate
stdout/stderr, asynchronous `requestTerminate(graceMs)`, synchronous `terminate()` for the build
path, process-group termination on Unix, a `write()` method for request/response protocols and
a `started` signal. Build and Run both use it; the build service maps its `SuBuildStream` and
result states, and the run service maps `SuProcessRunner::Channel`/`Status` to
`SuRunOutput`/`SuRunResult`.

A runner command that carries a label registers the active process in `SuProcessRegistry` with
its kind and origin window id. The run service sets the label to `Run: <target>` and the kind
to Run, so the Processes view can stop or kill an active run. The registry removes the entry
when the process ends.

### 6.6 Standard input

`SuRunServiceImpl` opens the child's stdin (`Command::stdinOpen = true`) and
`SuRunService::writeInput(runId, bytes, error)` writes through the job's runner. The Run console
uses it from the page's bottom input row: Enter encodes the line plus a newline with the
configured tool output encoding (the Global page's setting; `System` by default) and sends those
bytes. When the encoding cannot represent a character, the error is shown and nothing is sent.
The page locally echoes the line because the child's stdin is a pipe rather than a terminal.
Input is enabled only while the run is Running, takes focus when shown, and is hidden on debug
pages, whose stdin belongs to the DAP adapter. See `docs/process-management-design.md` §5.

### 6.7 Service tests

- `gusu_run_service_test`: success with separated stdout/stderr and exit code, synchronous
  validation failure for a missing executable, stdin delivery through `writeInput`, timer-based
  cancellation, and destruction terminating an active run.
- `gusu_process_runner_test`: separated channels, non-blocking cancel, failed start reporting
  and stdin writing.

## 7. Run console host

### 7.1 View shape

`SuRunConsoleHost : QcwView` in `plugins/console/runconsole` (view type
`gusu.SuRunConsoleHost`), one instance per window, tab title "Run". The content is:

```text
+--------------------------------------------------+
| [Run Again] [Stop] [Clear] [Close Page] [Word Wrap] (top-right)|
+--------------------------------------------------+
| run A | run B | run C |                           |  QcwTabFolder
+--------------------------------------------------+
| output of the selected run                        |  SuRunConsole (SuConsole)
| ...                                               |
+--------------------------------------------------+
| > [input row on a normal run page]                |
+--------------------------------------------------+
```

A local `QcwTabFolder` is used with MRU, tab movement, detaching, dropped tabs and
maximize/minimize disabled: the pages are not perspective views, so the folder is only the
host's ordered page bar, and an index in `mPages` always matches the tab index. This matches
`docs/console-design.md`.

`SuRunConsole : SuConsole` is one page. It is a `SuConsole` wired to one run id, constructed
without its own top-right toolbar. The host owns Run Again/Stop/Clear/Close Page/Word Wrap; the inner
pages keep the find bar, context menu and output policy. Run Again builds a `SuRunRequest` from
the selected page's `SuRunInfo` (executable, arguments, working directory, environment and
configuration), so it re-runs the page without going through the Executables view. Each tab
carries a fixed-color status dot: green while the page's process is active, gray otherwise.

`SuConsole` supports an embedded mode, so its UI is built explicitly:

```cpp
explicit SuConsole(QWidget* parent = nullptr);
void setupUi(bool withToolBar = true);
```

`SuBuildConsoleCreator` calls `setupUi(true)`; `SuRunConsoleHost` builds each `SuRunConsole`
page with `setupUi(false)`. A console without its own toolbar does not offer a Stop action that
does nothing (the host adds page-level actions instead).

### 7.2 Page lifecycle and reuse

The host subscribes to the run service and filters:

- `started(info)` with `info.originWindowId == owningWindow()->id()` creates a page;
- `output`/`stateChanged`/`finished` for a run id the host knows update that page;
- events for another window or an unknown run are ignored.

The service ensures the host exists and reveals it before it emits `started` (see §7.7), so
the `started` signal normally has a consumer.

Page title:

- base title = `targetName` (fallback file name);
- append the configuration label when it is non-empty, e.g. `app (Debug)`;
- duplicate titles get ` (2)`, ` (3)`, ... from a small host-local `uniqueTitle()` helper.
  `QcwWindow::makeNewViewName()` counts all QCW tab panes process-wide and is the wrong
  counter for pages inside one host.

Reuse key: `(project, canonical executable path, configurationId, working directory,
arguments, environment)`. It reuses only a **finished** page whose key matches. Reuse clears the
old output, updates the run id and rewrites the header. A run with the same key while one is
running always creates a new page ("app (2)"). If several finished pages match, the last-created
one is reused. The host is per window; reuse never crosses windows.

On `started`, the page is cleared and a short header is written, for example:

```text
$ /home/me/proj/build/debug/bin/app --flag
[working directory: /home/me/proj]
```

The host writes these presentation lines; the service only reports the process channels. On
`finished`, append `[exit code N]`, `[crashed, exit code N]` or `[terminated]`, followed by the
result message when one is present.

Finished pages are kept for inspection. When more than ten finished pages accumulate, the
oldest is removed, preferring a page that is not displayed; an active page is never
removed. The debuggee page counts as a finished page after its session ends.

### 7.3 Toolbar and page actions

Host top-right toolbar (icon-only; the tab context menu also offers Run Again):

| Action | Behaviour |
|---|---|
| Run Again | Green play icon. Enabled while a page exists and the run service is available; starts the selected page's stored `SuRunInfo` request again (executable, arguments, working directory, environment, configuration). A finished page is reused; an active one gets a new page. For a debug page it calls `SuDebugService::relaunch()` |
| Stop | Red stop icon while the current page's run is active and enabled; gray and disabled otherwise. Calls `terminate(runId)`, or stops the debug session on a debug page, and disables immediately |
| Clear | Clears only the current page's text; never stops the process |
| Close Page | Same as the tab close button |
| Word Wrap | Checkable; mirrors and writes `gusu/editor/wordWrap` for every run page |

The tab context menu also offers Run Again.

Run Again for a normal run page builds the page's project first through `SuBuildGate`; it
starts directly when the page has no project name or the build service is unavailable, and it
reports a missing or non-executable program in the status bar. For a debug page it calls
`SuDebugService::relaunch()`, which performs the same build-before-relaunch sequencing.

Each tab carries a filled status dot: green while that page's process is active, gray after it
finished. The tab is not detachable and tab order is stable (no MRU), so a page index always
matches the host's page list.

Tab close button per page:

- finished page: close without prompting;
- active page: warning "The program is still running. Terminate it and close the page?" with
  **Cancel** as the default; if accepted, call `terminate(runId)` and remove the page;
- if the run finishes while the prompt is open, it is no longer active and no second terminate
  is sent.

Host `canClose(callback)` (used for tab close, perspective close and window close):

- no active pages: `callback(true)`;
- otherwise ask "N running program(s) will be terminated. Close the Run console?" with
  **Cancel** as the default;
- on acceptance, stop every active debug session and call `terminate(runId)` for every active
  run, then `callback(true)`;
- on refusal, `callback(false)`;
- the destructor requests termination for every active run page it owns, without prompting.
  The debug session itself belongs to `SuDebugService`.

### 7.4 Output and state

- `output` is appended to the matching page only; the page follows the output only when the
  viewport was already at the bottom (`SuConsole` policy).
- stdout and stderr are decoded by separate stateful decoders with the configured tool output
  encoding, so a multi-byte character split across process chunks is preserved; the setting is
  captured when the run starts.
- `stateChanged` updates the page's active flag, the tab's green/gray status dot, the input
  row and the host's Stop action color/enablement.
- `finished` appends the result marker, marks the page finished, records finish time and
  enables reuse.
- If a page is removed while its run is active, the run id is forgotten; subsequent output is
  ignored, but termination was already requested.
- `clear` on a page during a run is allowed; subsequent output appends again.
- Output is plain text; ANSI escape sequences are not interpreted.

### 7.5 Reveal and restore

- The C/C++ and Rust main perspectives add the Run host tab to the bottom folder next to
  Build, Problems, Search Results, Changes, History, the VCS console and Processes. The debug
  perspectives place it in the bottom-right tool folder next to the Debugger Console, Break
  Points, Processes and the Build console; the layout is described in
  `docs/debug-views-design.md`.
- `SuRunService::start()` resolves the origin window, finds or creates that window's Run host
  (through `QcwViewCreator` and the `gusu.SuRunConsoleHost` view type), and calls
  `window->revealView(host)` without stealing focus. This mirrors the search service's
  "ensure the panel" path; the service owns no view state and caches no widget pointer.
- The host restores from saved state with no pages: output and processes are not persisted.
  The restored tab shows an empty placeholder ("No runs in this session").
- If the user closed the host tab, the next run recreates it. This is the reason the service,
  not only the perspective, ensures the view exists.

### 7.6 Debuggee pages

A debug session is not a `SuRunService` run, but its debuggee is still a program whose output
belongs in the Run console. The host therefore also subscribes to `SuDebugService`:

- `sessionStarted` (or an output event that arrives before it while the session is active)
  creates or reuses one page for the session in the originating window. A
  launch session is titled `<program name> (Debug)` and gets the same `$ program` /
  working-directory header as a normal run; an attach session is titled
  `Attached Process (Debug)` with an `[attached to process N]` header.
- `output(category, text)` appends only `stdout`/`stderr`; the adapter's own messages, evaluate
  results and errors are the Debugger Console's job.
- `sessionEnded` appends `[debug session ended]`, marks the page inactive and turns its tab dot
  gray; the next session reuses the page (old output cleared, unless the page was already
  created by early output).
- Stop on that page calls `SuDebugService::stopSession()` instead of `SuRunService::terminate()`;
  Run Again calls `relaunch()`; closing the page or the host while the session is active asks the
  same confirmation and stops the session.
- The page's input row is hidden because the debuggee's stdin belongs to the DAP adapter; the
  page is output-only like a normal run page without an active input.

### 7.7 Placement of the host creation

The service provider creates or finds the host view. This is a deliberate, documented
exception to "a service does not own views", matching `SuSearchResultsService`:

- the service never stores the `QcwView*` or `QcwWindow*`;
- it asks `QcwWindow::viewOfType()` first and creates only when missing;
- it uses the host view type contract and a placement helper (bottom folder, then the
  Problems folder, then the Build console folder, then the shared folder);
- all run state and output remain in the service; the host owns only its pages.

A window-level `ensureRunConsole()` helper called by every Run entry point would duplicate
placement code in the IDE window and in the executables view. The provider-side helper keeps
the placement in one place.

### 7.8 Host tests

- `gusu_run_console_test`: page creation and reuse, tab folder features and status dot, Run
  Again through the build gate, result markers, and stdin input/echo with the input row enabled
  only while running; the host's Word Wrap toolbar action reaches its run pages.
- `gusu_debug_view_test`: the debuggee page receives `stdout`, shows the `(Debug)` title, and
  Relaunch starts the session again.

## 8. Commands and menu

### 8.1 Ids

`core/run/SuRunActionIds.h`:

```cpp
struct SuRunActionIds
{
    static constexpr QLatin1String Run { "gusu/Run/run" };
    static constexpr QLatin1String Stop { "gusu/Run/stop" };
    static constexpr QLatin1String RefreshExecutables { "gusu/Run/refreshExecutables" };
    static constexpr QLatin1String ShowTests { "gusu/Run/showTests" };
    static constexpr QLatin1String OpenContainingFolder { "gusu/Run/openContainingFolder" };
    static constexpr QLatin1String CopyPath { "gusu/Run/copyPath" };
};
```

`SuIdeWindowActionIds` owns `RunMenu { "gusu/Run" }`; `SuCppWindowActionIds` keeps a
compatible alias.

### 8.2 Menu and shortcuts

`SuIdeWindow` creates a `Run` menu after `Build` and before `Navigate`:

| Command | Shortcut | Handler |
|---|---|---|
| Run | `Ctrl+F5` | current view handler first, then the window fallback |
| Stop Run | `Shift+F5` | `SuRunService::terminateForWindow(this)` |
| Refresh Executables | none | `SuBuildService::refreshArtifacts()` |

The window fallback for Run and Stop:

- Run is enabled when the run service is available and an active project exists. The current
  view's command handler wins when present; otherwise the window uses the active project and
  picks the first executable artifact with `isTest == false` in the snapshot order, builds its
  project with the artifact's configuration, and starts it with the window as origin. If no
  non-test executable exists, it shows "No executable is available for <project>. Build the
  project first." in the status bar.
- Stop is enabled while the window has active runs and terminates all of them.
- The window fallback starts the executable with the project directory as working directory and
  no argument/environment overrides; per-target arguments and environment are applied by the
  Executables view's Run/Debug actions (or come from a stored page in Run Again).

`SuExecutablesView` registers a `QcwCommandHandler` for `SuRunActionIds::Run`
(`QcwView::commandHandlers()`), enabled only for a selected executable. This reuses the same
menu action object and keeps the view in charge of its own selection. The view also adds its
own Run button to its top-right toolbar; that button uses the same action.

There is no "Run Last" command and no per-project default run target; the per-target launch
configuration covers arguments, working directory and environment, and the window fallback
picks the first non-test artifact.

## 9. Source map

| File | Purpose |
|---|---|
| `core/build/SuBuildTypes.h` | artifact kinds/records, configuration types |
| `core/build/SuBuildArtifactScanner.h/.cpp` | fallback scan, native executable detection, snapshot sort |
| `core/build/SuBuildService.h` | configuration, artifact and refresh API and signals |
| `core/build/SuBuildSystem.h` | `prepareBuildDirectory()`, `artifacts()`, `artifactsAreAuthoritative()`, `testExecutables()` |
| `core/build/SuBuildGate.h/.cpp` | build-then-launch sequencing |
| `plugins/buildservice/SuBuildServiceImpl.*` | configuration catalog, artifact cache, async refresh |
| `plugins/ide/cpp/build/cmake/SuCmakeFileApi.*`, `SuCmakeTestRegistry.*` | CMake File API and CTest metadata |
| `plugins/ide/cpp/build/meson/SuMesonIntrospect.*` | Meson targets and tests |
| `plugins/ide/rust/build/cargo/SuCargoTestRegistry.*` | Cargo test fingerprints |
| `core/run/SuRunTypes.h` | run request/info/output/result/state types |
| `core/run/SuRunService.h/.cpp` | run service contract |
| `core/run/SuRunActionIds.h` | stable Run command ids |
| `core/run/SuLaunchConfiguration.h/.cpp` | shared per-target arguments/working directory/environment |
| `core/run/SuDebugService.h` | debug session output consumed by the Run host |
| `core/common/SuProcessRunner.h/.cpp` | shared process execution, stdin, process-group termination, registry |
| `core/common/SuConsole.h/.cpp` | console base with find bar and optional toolbar |
| `plugins/runservice/SuRunServiceImpl.*`, `SuRunServiceProvider.*` | process manager and service registration |
| `plugins/executablesview/SuExecutablesModel.*`, `SuExecutablesProxyModel.*`, `SuExecutablesView.*`, `SuExecutablesViewCreator.*`, `SuRunConfigurationDialog.*` | Executables view plugin |
| `plugins/console/runconsole/SuRunConsoleHost.*`, `SuRunConsole.*`, `SuRunConsoleHostCreator.*` | Run host and pages |
| `plugins/contracts/SuRunViewTypes.h` | `gusu.SuRunConsoleHost`, `gusu.SuExecutablesView` |
| `core/workbench/SuPerspective.h/.cpp`, `core/contracts/SuNamedFolders.h` | named folder helpers and `LeftBottom` |
| `plugins/ide/cpp/perspective/SuCppPerspective.cpp`, `plugins/ide/cpp/debugperspective/SuCppDebugPerspective.cpp`, `plugins/ide/rust/perspective/SuRustPerspective.cpp`, `plugins/ide/rust/debugperspective/SuRustDebugPerspective.cpp` | Executables and Run host placement |
| `plugins/ide/common/SuIdeWindow.*` | Run menu, Stop/Refresh commands, window fallback |
| `plugins/contracts/SuCppWindowActionIds.h`, `core/contracts/SuIdeWindowActionIds.h` | Run menu id |
| `tests/gusu_artifact_scanner_test.cpp`, `tests/gusu_cmake_metadata_test.cpp`, `tests/gusu_build_artifact_test.cpp`, `tests/gusu_build_artifact_cmake_test.cpp`, `tests/gusu_build_gate_test.cpp`, `tests/gusu_process_runner_test.cpp`, `tests/gusu_executables_model_test.cpp`, `tests/gusu_run_configuration_dialog_test.cpp`, `tests/gusu_run_service_test.cpp`, `tests/gusu_run_console_test.cpp` | artifact, view, gate, runner, configuration and console tests |
