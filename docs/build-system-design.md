# Build System Design

The service protocol, discovery and lifecycle are defined in
[`services-design.md`](services-design.md); this document covers build internals.

The engine is `SuBuildServiceImpl` in `plugins/buildservice/`. The process runner is the shared
`SuProcessRunner` in `core/common/`, also used by Run. `core/build/` keeps the `SuBuildService`
interface, the data and adapter SPI, Build Steps, settings resolution, artifact helpers and the
output/diagnostic mapping. The build service provider registers an eager `SuBuildService`, and
`SuBuildProblems` maps diagnostics into the process-level Problems store `SuProblemManager`.

## 1. Scope

The build system covers the path from a build request in an IDE profile to visible build
output, diagnostics and a finished result. It includes:

- build configurations and their persistence;
- toolchain discovery and selection;
- build-system adapters for CMake, Meson, Make and Cargo projects;
- target selection and build artifacts where the build system can expose them;
- build process lifecycle, cancellation, environment and working directory;
- separate stdout and stderr capture;
- output parsing and diagnostics;
- build console and Problems integration;
- build commands/menu contribution per IDE profile;
- incremental/regeneration rules;
- testing and observability.

It deliberately does not include:

- remote or distributed builds;
- a build graph editor;
- package management;
- a debugger implementation;
- a generic task runner unrelated to project builds;
- installers or deployment packaging.

Run and debug integration is a consumer of build results and artifacts rather than part of the
build service. `SuBuildGate` sequences "build the owning project, then launch" for Run and Debug
entry points; see §17.

## 2. Terms and Naming

These terms are used consistently in code and documentation:

| Term | Meaning |
| --- | --- |
| Toolchain | A compiler family and its configuration: GCC, Clang, MSVC, cross compilers. |
| Build system | The project-level build definition: CMake, Meson, Make, or Cargo. |
| Native build tool | The tool a build system invokes: Make, Ninja, etc. |
| Build configuration | A named set of values used for one build: build type, generator, directory, arguments, environment, target, and toolchain. |
| Build request | One user-requested action: configure, build, rebuild, clean, install. |
| Build job | The build-service-side execution of one request, identified by a build id. |
| Build phase | A stage inside one job: preparing, configuring, building, cleaning, installing. |
| Diagnostic | A structured compiler/linker/build-system problem, not raw output. |

Interface names never use a leading `I`. Use `BuildSystem`, `ToolchainProvider`,
`ProcessRunner`, `BuildService`, `BuildOutputParser`, not `IBuildSystem`,
`IToolchainProvider`, etc. The `Su` prefix is used for gusu types, not for interface
markers.

## 3. Scope by Layer

The build subsystem is split between the application/core layers and IDE profiles.

| Layer | Owns |
| --- | --- |
| `SuWorkbench` / application | One build service for the process/workspace, provided by `gsbuildservice`. |
| Core build library | Service interface, configuration and step model, settings resolution, parser/SPI types, artifact scanner, build gate, command ids and diagnostics mapping. |
| Build service plugin | `SuBuildServiceImpl`: request resolution, job execution, command queue, output/parser ownership, cancellation and artifacts. |
| C/C++ IDE profile | CMake/Make/Meson adapters, GCC/Clang toolchain provider, C/C++ project creators and pages. |
| Rust IDE profile | Cargo adapter, Rust toolchain provider and Rust project creator. |
| Shared IDE window | `SuIdeWindow` builds the Build menu, main-toolbar configuration selector and build commands used by both C++ and Rust windows. |
| Console view plugins | Generic build/run output rendering. |
| Problems store (core/app) | Shared process-local diagnostic store (`SuProblemManager`). |
| Problems view plugin | `SuTableView` projection over the shared Problems model. |
| Other IDE profile | No Build menu unless that profile window contributes a build capability. |

The application has one workspace per process. Therefore, for gusu's model:

```text
application scope == workspace scope
```

The build engine is application/workspace scoped, not window scoped. A profile window owns its
Build menu (through `SuIdeWindow`) and delegates commands to the shared service. A second window
observes the same build state and output.

### 3.1 Repository placement

```text
core/
  build/                           build contracts and core build logic
    SuBuildService.{h,cpp}         application-facing QObject service interface
    SuBuildTypes.h                 configuration, request, state, output, diagnostic, result
    SuBuildSystem.h                build-system adapter interface
    SuBuildDescriptors.h           system/toolchain descriptors and tool specs
    SuBuildToolchainProvider.h     language toolchain provider interface
    SuBuildOutputParser.{h,cpp}    generic diagnostic parser (GNU-style + MSVC shapes)
    SuBuildProblems.{h,cpp}        diagnostic -> Problems record
    SuBuildSteps.{h,cpp}           step model, default lists, JSON codec
    SuBuildSettings.{h,cpp}        setting-key resolution
    SuBuildSettingsPage.{h,cpp}    build-system preferences page
    SuBuildStepsPage.{h,cpp}       Build Steps page
    SuBuildGate.{h,cpp}            build-before-launch sequencing
    SuBuildArtifactScanner.{h,cpp} filesystem artifact scan
    SuCompilerStore/Entry/Scanner  machine-wide compiler lists
    SuBuildActionIds.h             stable command ids
  common/                          SuProcessRunner, SuProcessRegistry,
                                   SuProcessStatusWidget, SuConsole, SuProblemManager
  project/                         SuProject, settings, SuProjectBuildFileSync,
                                   SuProjectSettingsDialog
  workbench/                       SuWorkbench, SuWindow, SuIdeWindow interfaces
  run/                             SuRunService, SuDebugService, SuDapClient

plugins/
  buildservice/                    SuBuildServiceImpl + service provider
  console/buildconsole/            Build console
  console/runconsole/              Run console
  problemsview/                    shared Problems model + view
  processesview/                   Processes view
  ide/common/                      SuIdeWindow (Build/Run/Debug menus, main toolbar)
  ide/cpp/build/{cmake,make,meson}/ adapters, parsers and project pages
  ide/cpp/toolchain/               C/C++ toolchain provider + Tool Chains page
  ide/cpp/{projectcmake,projectmake,projectmeson}/ project creators
  ide/cpp/{window,perspective,debugperspective,projectview}/
  ide/rust/build/cargo/            Cargo adapter, rustc-aware output parser + pages
  ide/rust/toolchain/              Rust toolchain provider + Tool Chains page
  ide/rust/{project,window,perspective,debugperspective,projectview}/
  languages/cmake, languages/meson  build-file sync backends
```

`core/build/` is part of the `gusucore` library. The dependency direction is
`workbench -> build -> project/contracts`, never the reverse. Build-system adapters and
toolchain providers are plugins so C/C++ and Rust profiles can each supply their own.

## 4. Architecture

```text
                         +-----------------------------+
                         |        SuWorkbench          |
                         |  owns build service         |
                         +--------------+--------------+
                                        |
                         +--------------v--------------+
                         |    SuBuildServiceImpl       |
                         | state, jobs, events         |
                         +--+--------+--------+--------+
                            |        |        |
              +-------------+        |        +------------------+
              |                      |                           |
    +---------v---------+  +---------v---------+       +---------v---------+
    | BuildSystem        |  | ToolchainProvider |       | ProcessRunner     |
    | adapter            |  | C/C++ / Rust      |       | QProcess + tree   |
    +---------+----------+  +-------------------+       +-------------------+
              |
    +---------v--------------------+
    | CMake / Meson / Make / Cargo |
    | adapter implementations      |
    +------------------------------+

              build service events
                       |
          +------------+------------+
          |                         |
  +-------v--------+        +-------v--------+
  | Console view   |        | Problems view |
  | generic        |        | generic       |
  +----------------+        +---------------+
```

The build service is UI-independent. Build-system adapters never create widgets. Console and
Problems are event consumers and never start processes.

## 5. Ownership and Lifetime

The `gsbuildservice` plugin creates `SuBuildServiceImpl` while plugins load, before any
window is opened. It is exposed through the application service table (`SuBuildService`).

Lifetime rules:

- one service per process, application/workspace scoped;
- one active build job for the whole workspace at a time; a request that arrives while it runs is
  rejected without touching the active job (§7.2);
- a build continues if a window is closed;
- application shutdown stops the active job and terminates its process;
- service destruction terminates and reaps the child process.

The service is an application-owned object rather than a global static, so tests can create an
isolated instance.

`SuBuildService` is the application-facing interface provided by `SuBuildServiceImpl`. Windows
and views depend on this interface rather than the concrete engine:

```cpp
class SuBuildService : public QObject, public SuService
{
public:
    virtual bool build(const SuBuildRequest& request, QString* error = nullptr) = 0;
    virtual void cancel(const QString& buildId) = 0;
    virtual SuBuildState stateForProject(const QString& projectName) const = 0;

    virtual SuBuildRequest requestForProject(const QString& projectName, SuBuildAction action,
                                             QString* error = nullptr) const = 0;
    virtual SuBuildRequest requestForProject(const QString& projectName,
                                             const QString& configurationId,
                                             SuBuildAction action, QString* error = nullptr) const = 0;
    virtual QList<SuBuildConfiguration> configurationsForProject(const QString& projectName,
                                                                 QString* error = nullptr) const = 0;
    virtual QList<SuBuildArtifact> artifactsForProject(const QString& projectName) const = 0;
    virtual QStringList buildCommandPreview(const QString& projectName,
                                            const QString& configurationId,
                                            SuBuildAction action, QString* error = nullptr) const;
    virtual void refreshArtifacts(const QString& projectName = {}) = 0;

signals:
    void stateChanged(const QString& projectName, const QString& buildId, SuBuildState state);
    void output(const SuBuildOutput& output);
    void diagnostic(const SuBuildDiagnostic& diagnostic);
    void progress(const SuBuildProgress& progress);
    void finished(const SuBuildResult& result);
    void artifactsChanged(const QString& projectName, const QList<SuBuildArtifact>& artifacts);
    void artifactRefreshFailed(const QString& projectName, const QString& message);
    void errorOccurred(const QString& projectName, const QString& message);
};
```

`configurationsForProject()` lists the active configuration first, then the default
debug/release configurations, configurations declared under `build/configuration/<id>/`, and
existing configured build trees under `<project>/build/`. `requestForProject()` resolves the
active configuration or an explicit configuration id; Run/Debug gates that start from an artifact
use the explicit form so a selected release artifact rebuilds the release configuration. `artifactsForProject()`
returns the cached snapshot, and `refreshArtifacts()` rescans it off the GUI thread. The
interface has no `I` prefix.

## 6. Domain Model

Build data types are declared in `core/build/SuBuildTypes.h`; adapter and toolchain SPI types are
in `core/build/SuBuildSystem.h`, `SuBuildDescriptors.h` and `SuBuildToolchainProvider.h`. They are
shared across plugins.

### 6.1 Build configuration

```cpp
enum class SuBuildAction
{
    Configure,
    Build,
    Rebuild,
    Clean,
    Install,
};

struct SuBuildConfiguration
{
    QString id;                         // stable id, e.g. "debug"
    QString displayName;                // user-facing, e.g. "Debug"
    QString buildSystemId;              // "cmake", "cargo", ...
    QString buildDirectory;             // absolute or project-relative
    QString buildType;                  // Debug/Release, translated by the adapter
    QString toolchainId;                // "cpp", "rust", ...
    QStringList targets;                // empty means default/all
    QStringList buildArguments;         // native build tool arguments
    QMap<QString, QString> environment;
    int parallelJobs { 0 };             // 0 means tool default
    QVariantMap options;                // adapter-specific: generator, features, ...
    SuBuildSteps steps;                 // configure/build/install/clean lists, default = one System step each
};
```

A project may have several named configurations. One configuration is active at a time.

The step lists are the per-configuration Build Steps (the reference IDE's Build Settings): one list
per action, with the build system's own command as the System step and user commands in list
order. They are stored under `build/configuration/<id>/steps` and resolved with the other
build settings; the build service expands them instead of a fixed
configure/build/clean/install sequence, and user command output does not go through the
diagnostic parser. See [`build-steps-design.md`](build-steps-design.md).

The project creator exposes the build-system adapter id (for example through
`buildSystemId()` or project metadata). The build service must not infer the adapter from a
project type string; a creator can change its implementation while keeping the project type
stable.

### 6.2 Toolchain

A toolchain is a separate, language-oriented provider, not a field set on the build system.
The build system adapter consumes the resolved `SuBuildRequest::tools` and
`SuBuildRequest::toolchainOptions`; it does not know whether the project is C/C++ or Rust.

```cpp
struct SuToolchainDescriptor
{
    QString id;                         // "cpp", "rust"
    QString displayName;
    QString languageId;
    QList<SuBuildToolSpec> tools;       // cc/c++ or rustc
    QList<SuBuildSettingField> options; // sysroot, target, toolchain file
    QList<SuCompilerKind> compilerKinds; // GCC/Clang/MinGW/MSVC (Tool Chains page)
};
```

The machine-wide compiler/toolchain lists live in `gusu/toolchain/<providerId>/entries`
(`SuCompilerEntry`): `cpp` for the C/C++ Tool Chains page and `rust` for the Rust Tool Chains
page. A build system's `defaultToolchain` option selects one entry. For a C/C++ entry the build
service fills `request.tools` (`cc`/`c++`) and `request.toolchainOptions`
(`toolchainFile`/`sysroot`/`target`); for a Rust entry it fills `rustc` and the `toolchain`
option. Toolchain discovery is separate from build-system execution. CMake consumes the toolchain
as `-DCMAKE_C_COMPILER:FILEPATH`, `-DCMAKE_CXX_COMPILER:FILEPATH`,
`-DCMAKE_TOOLCHAIN_FILE:FILEPATH`, `-DCMAKE_SYSROOT` and `-DCMAKE_*_COMPILER_TARGET`; Make and
Meson consume `CC`/`CXX` (Meson appends sysroot/target flags to `CFLAGS`/`CXXFLAGS`); Cargo
consumes `RUSTUP_TOOLCHAIN` and `RUSTC`.

### 6.3 Build request and identity

```cpp
struct SuBuildRequest
{
    QString buildId;                    // unique per job, assigned by the build service
    QString projectName;
    QString projectDirectory;
    SuBuildConfiguration configuration;
    QMap<QString, QString> tools;       // tool id -> resolved absolute path
    QVariantMap toolchainOptions;       // provider options (compiler paths, sysroot, ...)
    SuBuildAction action;
};
```

`buildId` is required in every event. It prevents late output from a cancelled process from
being attributed to a newer build of the same project.

### 6.4 State and phases

```cpp
enum class SuBuildState
{
    Idle,
    Queued,
    Preparing,
    Configuring,
    Building,
    Cleaning,
    Installing,
    Succeeded,
    Failed,
    Canceled,
};

enum class SuBuildPhase
{
    Preparing,
    Configuring,
    Building,
    Cleaning,
    Installing,
};

enum class SuBuildStream
{
    Stdout,
    Stderr,
    System,
};
```

`System` is produced by the build service for command echo, phase transitions and service
messages. It is not compiler output. `Queued` is part of the state enum but the service never
emits it: requests are not queued.

### 6.5 Output events

```cpp
struct SuBuildOutput
{
    QString buildId;
    QString projectName;
    SuBuildPhase phase;
    SuBuildStream stream;
    QString text;
    qint64 sequence;
    QDateTime timestamp;
};
```

Output is streamed as chunks, not as one final string. Consumers decide whether to append
chunks directly or assemble lines.

### 6.6 Diagnostics

```cpp
enum class SuBuildSeverity
{
    Info,
    Note,
    Warning,
    Error,
};

struct SuBuildDiagnostic
{
    QString buildId;
    QString projectName;
    QString path;
    int line { 0 };
    int column { 0 };
    int endLine { 0 };
    int endColumn { 0 };
    SuBuildSeverity severity { SuBuildSeverity::Error };
    QString code;
    QString message;
    QString source;                     // compiler / linker / cmake / parser id
    QString category;                   // optional grouping label
};
```

Diagnostics are emitted as complete output lines are consumed. The parser keeps an incomplete
line buffer per stream until the next chunk completes it; each matching line produces one
diagnostic.

### 6.7 Progress and result

Python is the first interpreted project adapter (`SuPythonBuildSystem`, id `python`): it sets
`SuBuildSystemDescriptor::hasBuildStep = false` so Configure/Build/Rebuild/Clean/Install with no
commands finish successfully with "Nothing to ..." instead of failing. Its artifacts are
`SuBuildArtifactKind::Script` entries; `runnerProgram`/`runnerArguments` name the interpreter
that starts the script and `debugAdapterProgram`/`debugAdapterArguments` name the DAP adapter
(Python: `<interpreter> -m debugpy.adapter`). This adapter is kept internal in the Python
product, which exposes no Build menu, build settings page or Debug/Release selector; the profile
uses Python run configurations and the main-toolbar interpreter selector instead (see
`docs/run-design.md` §5.11). Other interpreted languages are expected to reuse this shape rather
than adding a second run path. The interpreter list lives in
`SuInterpreterStore` (`gusu/toolchain/<provider>/interpreters`); a toolchain provider with
`entriesAreInterpreters = true` makes the selected entry available as
`request.tools[<providerId>]` and `toolchainOptions["interpreter"]`.

```cpp
struct SuBuildProgress
{
    QString buildId;
    QString projectName;
    SuBuildPhase phase;
    int completed { 0 };
    int total { 0 };
    QString label;
};

struct SuBuildResult
{
    QString buildId;
    QString projectName;
    bool success { false };
    bool canceled { false };
    int exitCode { 0 };
    QString message;
    qint64 durationMs { 0 };
};
```

## 7. Build Manager

`SuBuildServiceImpl` is the only component allowed to start a build process. Its responsibilities:

- validate a request;
- resolve the project and its configuration;
- reject a request while another job is active;
- save modified editors under the project root for Configure/Build/Rebuild/Install when
  `saveBeforeBuild` is enabled;
- resolve the build-system adapter, tools and toolchain, and run the adapter's preflight validation;
- assign a build id;
- expand the configuration's Build Steps into the command queue;
- own the adapter's diagnostic parser for the job;
- route process output through the parser and broadcast output/diagnostics/state;
- cancel the process and publish the result;
- refresh the artifact snapshot after a build.

### 7.1 State machine

```text
Idle
  -> Preparing
  -> Configuring | Building | Cleaning | Installing   (one state per queued command)
  -> Succeeded | Failed | Canceled
```

A Build job moves from `Configuring` to `Building`; Rebuild runs `Cleaning` (when the build tree
is configured), then configure, then build. `Clean` is a separate job and does not require a
preceding configure; against an unconfigured build tree it succeeds with "Nothing to clean."
`Install` runs the install step list under the `Installing` state; the default Build menu
contributes Configure, Build, Rebuild, Clean and Stop, not Install.

### 7.2 Queue and concurrency

- one active job for the whole workspace;
- there is no queue: a request that arrives while a build is active is rejected, `build()`
  returns false and `errorOccurred()` names the running project's job;
- the active job and its process are left untouched;
- CMake reconfigures triggered by a save and the Run/Debug build gates use the same `build()`
  path, so they cannot cancel or replace another project's build.

Each event carries `buildId` and `projectName`, so consumers attribute output and results to a
specific job rather than to whichever build happens to be active.

### 7.3 Cancellation

`cancel(buildId)` ignores an unknown id; an empty id cancels the active job. It marks the job
canceled and calls `SuProcessRunner::terminate()`, which sends a graceful termination request,
waits up to one second, then kills. If the runner is not running, the job finishes immediately.
The runner drains buffered output before its finished callback, and the job ends
in `Canceled`.

On Unix the child runs in its own session/process group, so termination reaches helper processes.
On Windows termination affects the direct child only; a Job Object is not used.

## 8. Build Systems and Toolchains

### 8.1 BuildSystem adapter

```cpp
class SuBuildSystem
{
public:
    static constexpr QLatin1String Category { "BuildSystem" };
    virtual ~SuBuildSystem() = default;

    virtual QString buildSystemId() const = 0;
    virtual SuBuildSystemDescriptor descriptor() const = 0;
    virtual QList<SuBuildCommand> configureCommands(const SuBuildRequest& request) const = 0;
    virtual QList<SuBuildCommand> buildCommands(const SuBuildRequest& request) const = 0;
    virtual QList<SuBuildCommand> cleanCommands(const SuBuildRequest& request) const = 0;
    virtual QList<SuBuildCommand> installCommands(const SuBuildRequest& request) const = 0;
    virtual QString defaultBuildDirectory(const QString& projectDirectory,
                                          const QString& configurationId) const;
    virtual bool validate(const SuBuildRequest& request, QString* error = nullptr) const;
    virtual bool isConfigured(const SuBuildRequest& request) const;
    virtual bool prepareBuildDirectory(const SuBuildRequest& request, QString* error = nullptr);
    virtual QList<SuBuildArtifact> artifacts(const SuBuildRequest& request) const;
    virtual bool artifactsAreAuthoritative() const;
    virtual QHash<QString, QStringList> testExecutables(const SuBuildRequest& request) const;
    virtual QList<SuBuildTarget> targets(const SuBuildRequest& request) const;
    virtual bool invalidateConfiguration(const SuBuildRequest& request, QString* reason = nullptr) const;
    virtual std::unique_ptr<SuBuildDiagnosticParser> createDiagnosticParser(
        const SuBuildRequest& request) const;
};

Q_DECLARE_INTERFACE(SuBuildSystem, SuBuildSystem_iid)
```

The adapter is a pure interface in `core/build/SuBuildSystem.h`. A plugin class implements
`QcwPlugin` and this interface together (see `SuCppCMakeBuildSystem`); the build service selects
one by plugin category `BuildSystem` and `buildSystemId()`. Adapters return command lists and
never start processes. `validate()` runs after tools/toolchain are resolved and can reject a
request with a user-facing reason (Make uses it for a missing Bear when compile-commands
generation is enabled). `invalidateConfiguration()` lets an adapter detect generator, compiler
or toolchain-file changes and clear its cache before configure. The build service owns the
process runner, output, cancellation and result reporting, so every adapter shares one execution
path.

Diagnostics parsing belongs to the adapter (option A, `docs/services-design.md` §7.1): the
service owns the returned `SuBuildDiagnosticParser` for one job and falls back to the generic
`SuBuildOutputParser` when the adapter returns nullptr.

### 8.2 CMake adapter

Configure command shape:

```text
cmake -S <source> -B <build>
      [-G <generator>]
      [-DCMAKE_BUILD_TYPE=<type>]
      [-DCMAKE_TOOLCHAIN_FILE:FILEPATH=<file>]
      [-DCMAKE_C_COMPILER:FILEPATH=<cc>]
      [-DCMAKE_CXX_COMPILER:FILEPATH=<c++>]
      [-DCMAKE_SYSROOT=<sysroot>]
      [-DCMAKE_C_COMPILER_TARGET=<target> -DCMAKE_CXX_COMPILER_TARGET=<target>]
      [-DCMAKE_EXPORT_COMPILE_COMMANDS=ON]
      [-DCMAKE_MAKE_PROGRAM=<ninja|make>]
      [<configureArguments>]
```

Build command shape:

```text
cmake --build <build>
      [--config <configuration>]
      [--target <targets...>]
      [--parallel <N>]
      [-- <buildArguments>]
```

Clean is `cmake --build <build> --target clean [--config <configuration>]`; install is
`cmake --install <build> [--config <configuration>]`. Rebuild uses the Build Steps order: the
clean list (when the build tree is configured), then configure, then build.

The File API codemodel reply is the artifact source: the adapter writes the query before
configure, reads existing executable artifacts from the reply, and the build service falls back
to its filesystem scanner when the reply is absent or malformed. The adapter does not override
`targets()`, so it exposes no target list; commands use the configuration's `targets` list.
`compile_commands.json` produced by CMake is consumed by the language-server side, not by the
build service.

Test metadata comes from the CTest files CMake generates: `SuCmakeTestRegistry` scans
`CTestTestfile.cmake` under the build directory and maps each generated `add_test()` entry whose
command is a bare executable to that file's test names. A test whose command passes arguments is
an application under test and does not mark the main binary as a test. The build service marks
matching artifacts `isTest` and carries the names into the Executables view.

CMake's native tool (Make, Ninja) is an implementation detail of the generator. When the
generator selects Ninja or Make, the resolved tool path is passed as `CMAKE_MAKE_PROGRAM`; the
native tool is not a separate top-level build system.

### 8.3 Meson adapter (`gscppmesonbuild`)

Meson follows the CMake adapter contract: `hasConfigureStep = true`, and the same Build Steps,
artifact cache, Problems and preview paths. The adapter declares `meson` as its required tool
(environment override `MESON`) and `ninja` as an optional tool (`NINJA`); it never starts a
process itself.

Configure command shape:

```text
meson setup [--reconfigure] [--backend <backend>]
            --buildtype <plain|debug|debugoptimized|release|minsize|custom>
            [--default-library shared|static|both] [--werror]
            [--wrap-mode <mode>] [--native-file <file>] [--cross-file <file>]
            <buildDirectory> <projectDirectory> <configureArguments>
```

`--reconfigure` is passed when `meson-private/coredata.dat` exists. The product build type maps
as `Debug -> debug`, `Release -> release`, `RelWithDebInfo -> debugoptimized`,
`MinSizeRel -> minsize`; an empty value defaults to `debug`, and other ids are passed through
lowercased so a project can use `plain` or `custom`. `--backend` is only passed on a fresh setup
because Meson cannot switch backends during reconfigure.

Build, clean and install:

```text
meson compile -C <buildDirectory> [--jobs N] [targets...] [buildArguments...]
meson compile -C <buildDirectory> --clean
meson install -C <buildDirectory> --no-rebuild
```

`buildArguments` are appended after the targets; they are arguments `meson compile` accepts
(`-v`, `--ninja-args=...`). Install deliberately does not rebuild, matching `cmake --install`:
the Build action is the step that compiles.

Toolchain mapping: the selected C/C++ tool chain fills `CC`/`CXX` (an explicit configuration
environment value wins), and `sysroot`/`target` are appended to `CFLAGS`/`CXXFLAGS` so the
project's own flags are not discarded. Meson-native/cross builds use the dedicated
`nativeFile`/`crossFile` options instead of the CMake toolchain file.

Metadata and tests: `SuMesonIntrospect` reads `meson-info/intro-targets.json`,
`intro-tests.json` and `intro-compilers.json`. A target `filename` entry that is an existing
executable becomes a `SuBuildArtifact` (`discovery = "meson-introspect"`), and a registered test
whose `cmd` is a bare executable maps that file to its test names exactly like CTest does for
CMake. A test that passes arguments is an application under test and does not mark the main
binary as a test. This is Meson's test metadata path, since Meson produces no CTest file.

Invalidation: a changed C/C++ compiler (compared with `intro-compilers.json`) or a changed
backend clears Meson's configuration state (`meson-private`, `meson-info`, `meson-logs`,
`meson-uninstalled`, `build.ninja`, `.ninja_deps`, `.ninja_log` and `compile_commands.json`) and
lets the normal configure command recreate it. Only Meson-owned state is removed, never the
build directory itself: a user may configure the project directory as the build directory. A
build-type/option change is applied with `--reconfigure`; the cache is not cleared.

Options page: `parallelJobs`, `buildArguments`, `defaultToolchain`, `backend`,
`defaultLibrary`, `werror`, `wrapMode`, `nativeFile`, `crossFile`, `configureArguments`.
Build Steps live at `cpp/build/systems/meson/steps`.

### 8.4 Make adapter (`gscppmakebuild`)

A plain Make project has no built-in configure step (`hasConfigureStep = false`); the Makefile
*is* the configuration. `make` is the required tool (names `make`/`gmake`, environment override
`MAKE`); `bear` is an optional auxiliary tool (environment override `BEAR`). The adapter
declares no test metadata.

Configure is a no-op unless the project opts into compile-commands generation. With the
`exportCompileCommands` option on and Bear resolved, an explicit Configure runs:

```text
bear [bearArguments] -- make [-f <configured Makefile>] [-j N] [BUILD_TYPE=<Debug|Release>] [targets...] [buildArguments...]
```

This performs a real build (Bear has to observe the compiler invocations) and writes
`compile_commands.json` in the make working directory; `bearArguments` can pass `--append` or
`--output=<file>`. The Bear form is deliberately restricted to the explicit Configure action:
Build/Rebuild return no configure command, so enabling the option does not compile the project
twice on every build. `validate()` rejects Configure with an actionable message when Bear is
missing, and the tool path is editable in the Make preferences page. Compiler diagnostics from
the Bear-wrapped build keep source `compiler`, not `make`.

Working directory: `SuBuildSystem::defaultBuildDirectory` selects, in order, an existing
`build/<configuration-id>/`, `build/<Configuration>/`, `<Configuration>/` or
`<configuration-id>/` directory that contains a Makefile; otherwise it falls back to the project
directory. The generated project layout is `build/debug` and `build/release`; classic IDE-style
`Debug`/`Release` directories are recognized, and a project with only a root Makefile keeps
building in the project root. An explicit project `buildDirectory` setting wins.

Existing-project recognition accepts a root `GNUmakefile`/`Makefile`/`makefile`, the
`Debug`/`Release` (or lowercase) configuration directories, and `build/*/` configuration
directories, so an imported project does not have to match the gusu-generated layout. The
Makefile reader does not evaluate includes, conditionals or pattern rules; targets and artifacts
remain best-effort there.

Command shapes:

```text
make [-f <configured Makefile>] [-j N] [BUILD_TYPE=<Debug|Release>] [targets...] [buildArguments...]
make [-f <configured Makefile>] clean
make [-f <configured Makefile>] install
bear [bearArguments] -- make ...          (Configure, only when enabled)
```

The `makefile` option is only passed with `-f` when set; an empty option lets make use its own
discovery. `clean`/`install` commands are only returned when the Makefile declares that target;
otherwise the action has no command and the service rejects it with the "no build command"
preflight message instead of running an undefined rule. (`Clean` on an unconfigured build tree
completes with "Nothing to clean." before command construction.) `buildArguments` carries flags
such as `-k` or `--no-print-directory`.

Toolchain mapping: the selected tool chain sets `CC`/`CXX`, with `sysroot`/`target` appended to
the compiler command (`CC="/path/cc --sysroot=... --target=..."`) so a Makefile's own
`CFLAGS ?=` defaults survive; an explicit environment value wins. This is the Make equivalent
of the CMake/Meson toolchain injection.

Metadata: `SuMakefile` is a small read-only model (no conditionals/functions/includes
evaluation) that resolves simple `=`, `:=`, `?=`, `+=` assignments with `$(VAR)` expansion,
collects explicit rule targets (so `targets()` can expose `all`, `clean`, `install`, ...), and
returns the usual output variables (`TARGET`, `PROGRAMS`, `BIN`, ...). Artifacts are the
existing executable files among those candidates plus a non-recursive scan of the working
directory; `discovery = "makefile"`. There is deliberately no build-graph reconstruction.

Diagnostics: `SuMakeOutputParser` extends the generic GNU parser with make's own shapes
(`Makefile:4: *** ...`, `make: *** [Makefile:4: all] Error 1`, `make: *** No rule ...`), with
source `make`; ordinary compiler output keeps source `compiler`.

Options page: `parallelJobs`, `buildArguments`, `defaultToolchain`, `makefile`,
`buildTypeVariable` (default `BUILD_TYPE`; empty disables), `exportCompileCommands` (default off),
`bearArguments`; tools are `make` and optional `bear`. Make has no standard build-type flag, so the
configuration's `buildType` is passed as `NAME=<Debug|Release>` under that configurable variable;
the Makefile decides how to map it to flags. The build directory is shared unless the Makefile
itself uses a per-configuration output directory, so switching configurations may require a Clean
or configuration-specific object paths.
Build Steps live at `cpp/build/systems/make/steps`; the Configure tab's System step expands to
the Bear command when enabled and to no command otherwise.

### 8.5 Cargo adapter

The Rust/Cargo plugin (`gscargobuild`) declares `cargo` as its required tool and has no
configure step. It builds with:

```text
cargo build --manifest-path <project>/Cargo.toml --target-dir <buildDirectory>
            [--release | --profile <profile>] [--jobs N] [--features a,b]
            [--target <triple>] [--locked] [--offline] [extra build arguments]
```

`clean` uses `cargo clean --target-dir <buildDirectory> --profile <active-profile>`, plus
`--target <triple>` when the Cargo page sets one. The active profile follows the build command:
`buildType` Debug maps to Cargo's `dev`, Release and MinSizeRel to `release`, and the Cargo
page's `profile` option overrides the build type. Cleaning only that profile mirrors C/C++ Clean,
which removes only the active configuration's build directory; the target directory,
`CACHEDIR.TAG` and other profiles stay. `install` uses `cargo install --path <project>` with
`--root <buildDirectory>` when a build directory is configured. The Cargo page also adds
features/target/locked/offline build options, and `buildType` selects `--release` when no
explicit profile is set.

The Cargo adapter's default build directory is `<project>/target`, not the core
`<project>/build/<configuration-id>` default. Cargo appends its own profile directory
(`debug`, `release` or a custom profile) below `--target-dir`; using the core default would
produce `target/debug/debug` and `target/release/release`. With the adapter default the standard
configurations produce `target/debug` and `target/release`, and an explicit project
`buildDirectory` wins. `target` is also Cargo's conventional directory, so existing Rust
`.gitignore` files cover it and it does not collide with a project's generic `build/` tree.

The adapter returns false from `SuBuildSystem::serviceCreatesBuildDirectory()`, so the build
service does not pre-create the target directory. Cargo creates it and writes `CACHEDIR.TAG`
there; `cargo clean` refuses to delete a target directory without that file, so a
service-created directory would make every Clean fail. Clean on a directory that does not
exist yet succeeds with `Removed 0 files`.

Cargo has no CTest-style test file. `SuCargoTestRegistry` reads Cargo's own fingerprint
metadata instead: a test unit is named `test-<kind>-<target>` and shares the unit hash with
its executable. Both layouts are recognised:

- fingerprint directory: `<target-dir>/<profile>/.fingerprint/<pkg>-<hash>/test-...` with the
  harness in `<target-dir>/<profile>/deps/<target>-<hash>`;
- build directory: `<target-dir>/<profile>/build/<pkg>/<hash>/fingerprint/test-...` with the
  harness in `.../out/<target>-<hash>`.

`SuCargoBuildSystem::artifacts()` reuses `SuBuildArtifactScanner`, removes Cargo's build-script
workspace (`build_script_build`/`build-script-build` executables), and keeps a `build/**`
executable only when the fingerprint registry named it as a test. The registry maps the harness
path to the Cargo target name, which `testExecutables()` hands to the build service so the
artifact becomes `isTest` and the Executables view groups it under Tests. The filtered list is
authoritative (`artifactsAreAuthoritative()`), so a crate with no runnable targets does not
fall back to the unfiltered scanner. This is Cargo metadata, not a `tests/` or `_test` name
heuristic.

### 8.6 Rust toolchain provider

The Rust plugin (`gsrusttoolchain`) contributes the optional `rustc` tool; an empty path uses the
rustup default. The Rust Tool Chains page stores its entries in `gusu/toolchain/rust/entries`.
Cargo's `defaultToolchain` option selects an entry, and the build service fills the `rustc` tool
and the `toolchain` option from it. The Cargo adapter forwards the option as `RUSTUP_TOOLCHAIN`
and an explicit rustc path as `RUSTC`. A Rust project creator (`gsrustproject`) declares
`buildSystemId = cargo` and `toolchainProviderId = rust`, so its project page tree contains only
Cargo and Rust.

### 8.7 Toolchain provider

```cpp
class SuToolchainProvider
{
public:
    static constexpr QLatin1String Category { "Toolchain" };
    virtual SuToolchainDescriptor descriptor() const = 0;
    virtual bool validate(const QVariantMap& options, QString* error = nullptr) const;
    virtual QMap<QString, QString> environment(const QVariantMap& options) const;
};
```

The provider declares its tools (with executable names, environment variable and version
argument) and its options. `SuToolDiscovery` follows the spec: environment variable → PATH →
common directories; Detect probes the tool's version argument. Tool paths resolve as project
`tools/<id>` → workspace `gusu/tools/<id>`; an empty build-system tool path triggers discovery,
and a missing required build-system tool is a build-start failure.

Compiler/toolchain selection for a build comes from the machine-wide `SuCompilerStore` entry
selected by `defaultToolchain`; the provider's toolchain options resolve as project
`toolchain/<providerId>/<key>` → workspace `gusu/toolchain/<providerId>/<key>` → default. When
no compiler entry is selected, an empty compiler path is left for the native build system to
auto-detect, which sees the environment (`CC`, `CXX`, `RUSTC`, ...). A configured tool path that
is not executable fails at preflight instead of starting a partial build.

### 8.8 Build-file resource synchronization

`SuProjectBuildFileSync` is a service contract with a host router in `core/project`. The CMake
language plugin (`gscmakeeditor`) registers `SuCmakeProjectSync`; the Meson language plugin
(`gsmesoneditor`) registers `SuMesonProjectSync`. The router dispatches automatic resource-sink
operations and `Add Existing Files...` by path and aggregates the results.

- **CMake**: adds, moves and removes literal source arguments in the nearest `CMakeLists.txt`,
  for a file that defines exactly one target. `target_sources`/FILE_SET forms and the
  `add_executable`/`add_library` family (including the Qt variants) are handled. Variables and
  globs are not guessed; removing the last source, multiple targets and syntax errors are
  refused. Failures are reported in Problems under `cmake-sync/<project>` and cleared by the next
  successful edit.
- **Meson**: edits the nearest `meson.build` when it defines exactly one target with literal
  sources, including sources inside `files()`. Targets that use variables, lists or generated
  sources are refused, as is removing the last source. Failures from the explicit action are
  returned in its result; automatic failures are not reported to Problems.
- **Make**: a plain Makefile has no source-list concept the IDE can own. A `SOURCES = ...`
  variable is a convention, not a target model, so Make projects never participate.

The participation switch is per project and build system (`build/<systemId>/manageBuildFiles`,
shown as `Manage Project Files` in the ProjectView context menu, not in Preferences). When it is
off, automatic synchronization is suppressed while `Add Existing Files...` answers an explicit
user request. New files and ProjectView operations work for CMake, Meson and Make; only
the build-file edit hook is absent for Make.

## 9. Process Execution

`SuProcessRunner` is a core, non-UI component wrapping `QProcess`:

- separate stdout and stderr channels;
- working directory and full environment supplied by the caller;
- Unix session/process-group creation and group signaling; on Windows only the direct child is
  terminated;
- chunked reads on both channels; line assembly belongs to the diagnostic parser;
- optional writable stdin pipe (`stdinOpen`);
- exit code, exit status and start-failure reporting;
- graceful `terminate()` (request, one-second wait, then kill), non-blocking
  `requestTerminate(graceMs)`, immediate `kill()`, and `waitForFinished()`;
- registration in `SuProcessRegistry` when the caller sets a process label.

The build path has no per-command timeout or output-volume limit. The runner never merges stderr
into stdout. The console may render both in one pane, but the event stream preserves the stream
identity.

## 10. Output Pipeline

```text
process stdout/stderr bytes
  -> SuProcessRunner channel callback
  -> per-stream decoder -> SuBuildOutput event (decoded text) -> Build console
  -> adapter parser (per stream, complete lines)
       -> SuBuildDiagnostic -> Problems store
```

Rules:

- each output stream is decoded by its own stateful `SuTextStreamDecoder` with the configured
  tool output encoding (`gusu/tools/encoding` on the Global preferences page; `System` means the
  locale codec). Each job creates its decoders once, so a changed setting applies to the next
  build;
- the parser owns a separate decoder per stream and decodes the same bytes again, so the console
  and the diagnostic parser both preserve multi-byte characters split across process chunks;
- `System` is the default and matches the previous platform-local behavior; legacy encodings
  such as `GBK` are available for tools that emit the console code page on Windows;
- the parser buffers incomplete lines per stream and consumes complete lines;
- ANSI escapes are stripped only for parser matching; the output event keeps them;
- the adapter supplies one parser per job; a null parser falls back to the generic
  `SuBuildOutputParser`;
- a parser keeps state across chunks, and each matching line produces diagnostics;
- raw output reaches consumers regardless of parser results;
- build-owned diagnostics for a project are cleared when a new build enters `Preparing`, never
  editor or language-server problems.

The compiler, debugger and interpreter scanners that probe tool versions use the same setting
through `SuTextEncoding::decodeToolOutput()`. MSVC builds also compile gusu's own C++ sources with
`/utf-8`, so source and narrow-string execution character sets do not depend on the Windows
code page; tool diagnostics are still decoded through the setting above.

### 10.1 Compiler/linker parser

The generic parser recognizes the GNU-style shape:

```text
path:line:column: error|warning|note|fatal error: message
path:line: error|warning|note|fatal error: message
```

It normalizes relative paths against the project directory, maps severity (`error`/`fatal error`
to Error, `warning` to Warning, `note` to Note), sets the source to the parser's configure id
(`cmake` by default) while configuring and `compiler` otherwise, and sets the category to
`configure` or `compile`. Each matching line becomes one diagnostic; a `note:` line is a
separate diagnostic.

It also recognizes MSVC's compiler and linker shapes, with or without MSBuild's `1>` project
prefix:

```text
path(line): error C2065: message
path(line,column): warning C4101: message
object : error LNK2019: message
```

The MSVC error/link code (`C2065`, `LNK2019`, ...) fills `code`; the severity word maps to
Error/Warning/Note and the path/line/column follow the same resolution and source/category
rules as the GNU-style shape. Linker lines have no source line, so they become diagnostics with
`line == 0`.

### 10.2 CMake/Meson/Make/Cargo parsers

CMake uses the generic parser. Cargo uses `SuCargoOutputParser`, which extends the generic
parser with rustc's multi-line shape: a header (`error[E0308]: ...`, `warning: ...`, `note: ...`)
is held until the following `--> path:line:column` line supplies its location. A header without
a location (for example a pathless linker error) becomes a project-level diagnostic; rustc/Cargo
summary lines (`aborting due to ...`, `could not compile ...`, `N warnings emitted`, `build
failed`) are ignored so they do not duplicate the located diagnostics. Meson's parser extends
the generic parser with `ERROR:`, `WARNING:` and `DEPRECATION:` lines attributed to source
`meson`; Make's parser extends it with Makefile and recipe error shapes (`Makefile:4: *** ...`,
`make: *** [Makefile:4: all] Error 1`, `make: *** No rule ...`) attributed to source `make`.
Compiler diagnostics from the Make adapter keep source `compiler`, including when they appear
during a Bear-wrapped Configure.

### 10.3 Progress

`SuBuildProgress` is part of the event model, but the service emits no progress events and does
not parse Ninja/Make progress lines. Success and failure come only from process exit status and
job state.

## 11. Console

The Build console is a generic view plugin (`gsbuildconsole`), not part of the build service. It
is a `SuConsole` subclass with one instance per window (`singleInstancePerWindow()`); it
attaches to the shared `SuBuildService` and consumes its events:

- a new build clears the console when the job enters `Preparing`;
- output chunks are appended as received; the text is not interpreted for ANSI colors;
- the result is marked with `[build succeeded]`, `[build failed]` or `[build canceled]`;
- a rejected request appends `[build not started]` followed by the message;
- the toolbar exposes Stop (cancels the active build through the service) and Clear (clears the
  local text only); the console also has a find bar;
- the view follows the tail while it is scrolled to the bottom, so scrolling back through a
  running build is not interrupted.

The console is not per project: all projects' builds share the window's Build console, and a
build started in one window is visible to every window's console through the shared service. It
does not persist a log file, cap the in-memory text, or replay output emitted before the console
was attached.

## 12. Problems and Status

Problems are process-local and are not persisted to disk. `SuProblemManager` is a
process-level store; `SuProblemsViewCreator` owns one shared `SuProblemsModel : QcwTableModel`.
Every Problems view uses its own `QcwTableProxyModel` over that shared model, so
sorting/filtering is per view and the data is shared.

Producers identify themselves with an owner id, for example:

```text
build/<project>/<buildId>
clangd/<document path>
rust-analyzer/<document path>
cmake-sync/<project>
```

The service supports replace/add/remove by owner, clear by project/file, and queries by file or
project. A new build clears only previous build diagnostics for that project, never editor or
language-server problems. Problems View is a `SuTableView` subclass; it displays severity,
file, line, column, message, code, source and project, and emits a navigation request on
activation. Opening/closing the view does not affect the store. Application shutdown discards
all problems; they are regenerated after the next build or analysis.

The build service provider translates each `SuBuildDiagnostic` into a `SuProblem` owned by
`build/<project>/<buildId>` and adds it to the store. The provider also clears build-owned
problems for a project when a build enters `Preparing`, and clears all problems of a project when
it is removed. The window status bar carries the process indicators described in
[`process-management-design.md`](process-management-design.md); build state and results are
shown in the Build console and diagnostics in the Problems view, rather than in a separate build
status widget.

## 13. Commands and Menu

Build UI is owned by the IDE profile window and delegates to the shared `SuBuildService`.

### 13.1 IDE profile window

`SuIdeWindow`, the common base of `SuCppWindow` and `SuRustWindow`, creates the Build menu:

- creates the menu and registers it with `QcwWindow` under `gusu/Build`
  (`SuIdeWindowActionIds::BuildMenu`; `SuCppWindowActionIds::BuildMenu` aliases the same id);
- inserts it in the menu bar before the Navigate menu, or appends it when there is no Navigate
  menu;
- registers window-scope command handlers that delegate to the shared service: Settings,
  Configure, Build, Rebuild, Clean and Stop;
- places Settings, Configure, Build, Rebuild and Clean on the `gusu/Build` menu target, with
  Settings before Configure and Configure before Build; Stop is in the control group;
- uses the C++/Rust profile's page prefix for the Build Settings dialog.

The menu is present even when no build is possible, but its commands are disabled. This avoids
the menu appearing and disappearing as the current project changes. Configure is named
generically: the C++ window serves CMake, Make and Meson projects and the Rust window serves
Cargo projects, while each adapter decides what its configure step is.

The C++ and Rust project views reach the same QActions without the window touching the view.
They look the Build menu up with `QcwWindow::menu()` when the context menu is about to show and
insert the window's own command actions, so their enabled state and labels match the Build menu.

The menu belongs to `SuIdeWindow`; a profile window that does not derive from it contributes no
Build menu unless it supplies its own.

### 13.2 Command ids

The command ids are stable and shared at the app level:

```text
gusu/Build/settings
gusu/Build/configure
gusu/Build/build
gusu/Build/rebuild
gusu/Build/clean
gusu/Build/stop
gusu/Build/buildTarget
```

The default menu contribution uses Settings, Configure, Build, Rebuild, Clean and Stop.
`gusu/Build/buildTarget` is defined in `SuBuildActionIds` and has no default menu contribution.
The menu target is `gusu/Build`.

### 13.3 Action state

The profile window keeps the menu present and enables actions according to the active project and
build state:

- no active project: Configure/Build/Rebuild/Clean/Stop disabled; Settings disabled;
- with an active project and no running build of that project: Configure/Build/Rebuild/Clean
  and Settings enabled;
- with a running build of the active project: Configure/Build/Rebuild/Clean disabled, Stop
  enabled; a build running for another project leaves these actions enabled and a new request is
  rejected by the service (§7.2);
- the Configure/Build/Rebuild/Clean labels carry the active configuration label, for example
  `Build (Debug)`; the main-toolbar configuration combo switches the active configuration and
  refreshes artifacts;
- Configure runs only the configure step list; Build runs configure then build, so it works on a
  fresh tree. When save-before-build is enabled (the default), Configure/Build/Rebuild/Install
  first save modified editors under the project root. A build system with no configure command
  (Make or Cargo without custom Configure steps) finishes Configure successfully with
  "Nothing to configure.";
- After a configure-phase System command exits successfully, the service asks the adapter's
  `isConfigured()` and fails Configure/Rebuild (and Build before it starts compiling) when no
  usable build tree exists. The reason is written to the Build Console. This keeps a wrapper
  that launches the real tool in the background and exits 0 from being reported as a successful
  configure. CMake's answer requires both the cache's project marker and the generator entry
  point (`build.ninja`, `Makefile`, `.sln` or `.xcodeproj`), not just a partial cache.
- missing tools, an invalid toolchain, an unwritable build directory or a failed save are not
  encoded in action enablement; they are reported when the command runs (§15).

## 14. Persistence

Build configuration is project state and belongs in `.gusu/GusuProject.ini` through the project
settings mechanism. Workspace `QcwSettings` supplies defaults for build options, tool paths and
toolchain options, not for the active configuration or the build directory.

The effective setting keys are:

```text
build/activeConfiguration
build/configuration/<id>/buildDirectory
build/configuration/<id>/buildType
build/configuration/<id>/toolchain
build/configuration/<id>/targets
build/configuration/<id>/steps
build/steps / gusu/build/steps
build/saveBeforeBuild / gusu/build/saveBeforeBuild
build/buildBeforeRun / gusu/build/buildBeforeRun
build/<systemId>/<option>            (project)
gusu/build/<systemId>/<option>       (workspace)
build/<systemId>/manageBuildFiles
tools/<toolId> / gusu/tools/<toolId>
toolchain/<providerId>/<key> / gusu/toolchain/<providerId>/<key>
gusu/toolchain/<providerId>/entries
```

The default build directory is:

```text
<project>/build/<configuration-id>
```

for example `build/debug` and `build/release`. The path contains no build-system or toolchain
prefix; those are properties of the configuration, not of the directory name. A project may
override `buildDirectory` explicitly. `SuBuildSystem::defaultBuildDirectory` lets an adapter
replace the default: the Make adapter returns an existing configuration directory that contains
a Makefile or the project directory, and the Cargo adapter returns `<project>/target` because
Cargo adds the profile directory itself. An explicit project `buildDirectory` setting wins.

Rules:

- the active configuration is per project; when `build/activeConfiguration` is absent it falls
  back to `build/buildType`, then `debug`;
- `steps` resolves as `build/configuration/<id>/steps` (project) → `build/steps` (project) →
  `gusu/build/steps` (workspace) → default; `saveBeforeBuild` and `buildBeforeRun` resolve as
  `build/<name>` (project) → `gusu/build/<name>` (workspace) → default;
- build-system and toolchain options resolve as project `build/<systemId>/<key>` →
  workspace `gusu/build/<systemId>/<key>` → descriptor default, and
  `toolchain/<providerId>/<key>` → `gusu/toolchain/<providerId>/<key>` → default;
- tool paths resolve as project `tools/<id>` → workspace `gusu/tools/<id>` → discovery;
- the active configuration's build directory reads `build/configuration/<id>/buildDirectory`,
  then `build/buildDirectory`, then the adapter default; other configurations use their
  configuration key then the adapter default. `buildType`, `toolchain` and `targets` read the
  configuration key, then the project-wide `build/<field>`, then the default build type for the
  id, the creator's toolchain provider id, or an empty list;
- relative build directories resolve against the project directory;
- configuration changes do not silently rewrite a stored build directory;
- a missing build directory is created at build start, and an unwritable directory is a
  preflight failure;
- build outputs are written under the configured build directory; the build service writes no
  log file into the project.

### 14.1 Build & Run preferences

Preferences are plugin-contributed, not centrally enumerated. There is no generic `build` page:
parallel jobs, extra build arguments and the default compiler toolchain are fields of each
build-system page.

Each build-system plugin contributes its global page and project page under
`<projectType>/build/systems/<systemId>` (for example `cpp/build/systems/cmake`,
`rust/build/systems/cargo`). The C/C++ compiler list is the workspace-only
`cpp/build/toolchains` page (`SuCompilerPreferencesPage`); the Rust list is
`rust/build/toolchains`. Build pages use the generic `SuBuildSettingsPage` renderer and the
plugin's `SuBuildSystemDescriptor`:

- tools: `gusu/tools/<toolId>` (workspace) / `tools/<toolId>` (project);
- build-system options: `gusu/build/<systemId>/<key>` (workspace) /
  `build/<systemId>/<key>` (project). These include `parallelJobs`, `buildArguments`,
  `defaultToolchain`, and each adapter's own options (§8);
- compiler/toolchain lists: one JSON list at `gusu/toolchain/<providerId>/entries`
  (`SuCompilerEntry`), machine-wide; `defaultToolchain` stores an entry id. The `ToolchainChoice`
  combo is rebuilt from that list every time the page loads (`loadSettings()` runs on each
  show), because the Tool Chains page can write the list while the build page is open.
  A stored id whose entry has disappeared stays visible as its raw id instead of silently
  falling back to the first compiler. Detection belongs to the Tool Chains page: a fresh profile
  that opens a build page before visiting Tool Chains shows only the system default;
- the build service fills `SuBuildRequest::tools`/`toolchainOptions` from the selected entry;
  the adapters turn them into their command-line or environment form (§6.2);
- for build-system tools, an empty path falls back to `SuToolDiscovery` (environment variable →
  PATH → common directories); an empty compiler field leaves the native build system to detect
  the compiler;
- save-before-build and build-before-run are Global preferences
  (`gusu/build/saveBeforeBuild`, `gusu/build/buildBeforeRun`);
- build-system options are rendered in a `<system> Settings` QGroupBox below the tool groups;
  boolean options are checkboxes with their label on the right, and the CMake
  `exportCompileCommands` option is pinned after the other options.

The project `Properties...` dialog collects page factories from `SuProjectPreferences`. A
plugin checks the project's creator (`buildSystemId`, `toolchainProviderId`) and returns
`nullptr` when the project does not use it, so a Cargo project never shows the CMake page and a
C++/CMake project never shows Cargo/Rust pages. Each plugin page has one "Override the workspace
defaults" switch for its whole section.

The CMake page contributes cmake/ninja/make tools, generator, exportCompileCommands,
configureArguments and `configureAfterSave` (a configure triggered by a CMake save, see
`docs/project-cmake-sync-design.md` §8); the C/C++ Tool Chains page manages the compiler entries
(c/c++, toolchain file, sysroot, target). `manageBuildFiles` is a project switch in the
ProjectView context menu, not a Preferences page (§8.8).

Changing the generator, a compiler or the toolchain file cannot reuse an existing
`CMakeCache.txt`: `SuBuildSystem::invalidateConfiguration()` lets the adapter detect the mismatch,
remove the cache and `CMakeFiles/`, and the normal configure command regenerates it. The reset
reason is written to the Build console. Sysroot and target changes are passed to CMake on the
next configure without clearing the cache.

## 15. Error Handling

Build start fails clearly for:

- no active project or a project that does not exist;
- a project type with no build-system adapter, or an adapter that is not loaded;
- a missing or non-executable required build tool, or a configured tool that is not executable;
- a missing required toolchain tool or a toolchain validation failure;
- an adapter validation failure (Make's missing Bear with compile-commands generation on);
- a build directory that cannot be created or is not writable;
- project buffers that could not be saved before the build;
- a command step without a program in a list the action runs;
- an action with no command after step expansion;
- another build already running in the workspace.

These are preflight failures: no job is created, so no `stateChanged`/`finished` follows.
`build()` returns false with the display text and emits
`SuBuildService::errorOccurred(projectName, message)`. The Build console appends the message
under a `[build not started]` marker; the profile window shows a status-bar message, reveals the
Build console when it is in the perspective, and otherwise posts a notification. A rejected Build
action therefore cannot look like a no-op after the working tree was clean.

During a build:

- process start failure -> `Failed` with "The build process could not be started." or
  "Build step '<name>' could not be started.";
- non-zero exit or crash -> `Failed` unless canceled, with `<Phase> failed.` or
  "Build step '<name>' failed.";
- cancellation -> `Canceled` with "Build canceled.";
- closing a window leaves the build running; application shutdown stops the service and
  terminates the process;
- raw output continues to the console independently of parser results.

## 16. Testing

The build subsystem is covered by headless tests:

- `gusu_build_parser_test`: generic GCC/Clang and MSVC diagnostic shapes (compile and linker)
  plus a configured GBK diagnostic split across process chunks,
  ANSI stripping, chunk boundaries and configure/build source attribution;
- `gusu_build_manager_test`: request resolution and setting precedence, compiler-entry toolchain
  resolution, save-before-build, preflight failures, output/diagnostic delivery and rejection of a
  second workspace build;
- `gusu_build_steps_test` and `gusu_build_steps_page_test`: step expansion and ordering,
  configure/build/install/clean isolation, failure and preflight messages, JSON persistence,
  compatibility array, page editing;
- `gusu_cmake_build_system_test`, `gusu_meson_build_system_test`,
  `gusu_make_build_system_test` and `gusu_cargo_build_system_test`: command shapes, toolchain
  environment, Meson introspection artifacts/tests, Makefile targets/artifacts, Cargo fingerprint
  tests, rustc header/location parsing and cache/config invalidation;
- `gusu_build_artifact_test`, `gusu_build_artifact_cmake_test`, `gusu_build_preferences_test`,
  `gusu_build_problems_test` and `gusu_build_gate_test`: artifact snapshots and CMake File API,
  preference resolution, Problem mapping, and build-before-launch sequencing;
- `gusu_process_runner_test`: separate streams, process startup/finish and termination;
- `gusu_meson_build_integration_test` and `gusu_make_build_integration_test`: real Meson/Ninja
  and Make builds in a temporary directory, returning 77 when the tools are missing; the Make
  test also exercises `bear -- make` when Bear is installed.

Parser and adapter unit tests run without a GUI or a real compiler.

## 17. Run and Debug Integration

`SuBuildGate` in `core/build` sequences "build the owning project, then launch" for Run and Debug
entry points. Every launch from the Executables view (Run, Debug, Debug Configuration...), the
profile window's default Run, the Run console's Run Again on a normal page and the Debug view's
Relaunch first builds through the gate. Entry points pass the selected artifact's configuration
id where one exists; Relaunch uses the active configuration. Attach does not build.

The gate joins an already-running build of the same project, ignores results for another project
or build id, and invokes its completion only after a successful build. A second launch replaces
the pending completion rather than letting the earlier one start afterward. When the `buildBeforeRun`
setting is off, the gate completes successfully with a message and the launch uses the existing
binary. The gate never starts a process itself. See `core/build/SuBuildGate.h` and
[`run-design.md`](run-design.md).

## 18. Design Decisions and Constraints

1. The default build directory is `<project>/build/<configuration-id>`; an explicit project
   override is allowed. Make and Cargo adapters supply their own defaults (§14).
2. One build job is active for the whole workspace. Requests during a build are rejected, not
   queued or allowed to cancel the active job.
3. One Build console exists per window and is shared by all projects; it clears on a new build
   and keeps no log history.
4. Compiler/toolchain selection uses machine-wide `SuCompilerStore` lists selected by each build
   system's `defaultToolchain`; tool paths and adapter options can be set per project with
   workspace defaults.
5. CMake artifacts come from the File API codemodel with the filesystem scanner as fallback;
   the CMake adapter exposes no target list. Make and Meson expose target lists from their
   project files.
6. CMake, Meson, Make and Cargo adapters share the same `SuBuildSystem` contract, Build Steps,
   Build console, Problems pipeline and Build menu. CMake and Meson configure; Make configures
   only when Bear compile-commands generation is enabled; Cargo has no configure step.
7. Build configuration keys are those in §14; workspace defaults apply to options, tools and
   toolchain options, not to the active configuration or build directory.
8. A window close does not cancel its builds, because the build service is application/workspace
   scoped.

## 19. Layering and Relationships

`SuBuildService` is the application-facing interface in `core/build/`; `SuBuildServiceImpl` in
`plugins/buildservice/` implements request resolution, the state machine and job execution.
`SuProcessRunner` in `core/common/` is shared with Run. `SuBuildOutputParser` and the adapter
SPI live in `core/build/`, and the concrete adapters are plugins supplied by the C/C++ and Rust
IDE profiles.

Output parsing uses option A (`docs/services-design.md` §7.1): the build-system adapter supplies
a `SuBuildDiagnosticParser`, the service owns it per job, and the generic parser is the fallback.
The build service provider registers the service and writes diagnostics into `SuProblemManager`
through `SuBuildProblems`. `SuWorkbench::preStart()` starts the eager services, including the
build service. See [`services-design.md`](services-design.md).

## 20. Summary

The build system is an application/workspace service with a UI-independent engine. Build
systems and toolchains are adapters. Processes, output, parsing, diagnostics and console are
separate layers. The shared IDE window supplies the Build menu and command handlers to the C++
and Rust profiles; a profile without a build capability contributes none. Interface names are
plain nouns without an `I` prefix.
