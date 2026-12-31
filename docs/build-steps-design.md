# Build Steps — configurable configure/build/install/clean commands

## 1. Shape

Build Steps follow the reference IDE's Projects > Build Settings, mapped onto gusu's configuration model:
each build configuration owns one ordered step list per action, and `SuBuildServiceImpl` expands
those lists instead of a fixed command sequence.

```cpp
enum class SuBuildStepKind
{
    System,  // the build system's own command for this action, at this position in the list
    Command, // user command ("Custom Process Step")
};

struct SuBuildStep
{
    SuBuildStepKind kind { SuBuildStepKind::Command };
    bool enabled { true };
    QString name;                       // label; empty falls back to the program
    QString program;                    // Command only
    QStringList arguments;              // verbatim, never through a shell
    QString workingDirectory;           // empty = project directory
    QMap<QString, QString> environment; // overrides single variables
};

struct SuBuildSteps
{
    QList<SuBuildStep> configure;
    QList<SuBuildStep> build;
    QList<SuBuildStep> install;
    QList<SuBuildStep> clean;
};

struct SuBuildConfiguration
{
    // ... existing fields ...
    SuBuildSteps steps;
};
```

`suDefaultBuildSteps()` is one enabled System step per list. A project that never customizes a
list runs the adapter's configure/build/install/clean commands; the
`build/configuration/<id>/steps` key is written when the user edits a step list or restores the
defaults.

## 2. Persistence and resolution

- One compact JSON object under `build/configuration/<id>/steps` in `GusuProject.ini`, with the
  four arrays `configure`, `build`, `install` and `clean`; written through the page's project
  `QSettings` provider, like the other project pages.
- `SuBuildServiceImpl::resolveRequest()` resolves it with
  `SuBuildSettings::value(project, id, "steps")`: project `build/configuration/<id>/steps` →
  project `build/steps` → workspace `gusu/build/steps`. An absent key yields the default lists.
- Missing or invalid JSON yields the defaults. A missing array key means "use the default" for
  that list.
- A bare JSON array is accepted as the build list; the other lists keep their defaults.
- An empty list that is about to run falls back to its default, so a hand-written `[]` cannot
  silently skip a step list; disabling the System step is the supported way to skip it.
- The JSON helpers live in `core/build/SuBuildSteps.{h,cpp}`, so the page and the service share
  one serializer.

## 3. Execution

`SuBuildServiceImpl` expands the lists into its command queue. Which lists run:

| Action | Lists, in order |
|---|---|
| Configure | configure |
| Build | configure → build |
| Rebuild | clean (when the build tree exists) → configure → build |
| Clean | clean |
| Install | install |

Inside a list, every enabled step runs in order:

- **System** expands to the build system's command(s) for that action
  (`configureCommands()`, `buildCommands()`, `cleanCommands()`, `installCommands()`); more than
  one System entry repeats them.
- **Command** is one process: `program`, verbatim `arguments`, `workingDirectory` (empty =
  project directory) and the step environment.

Details that matter:

- **No diagnostic parsing for user steps.** The compiler diagnostic parser only sees adapter
  commands (`QueuedCommand::parseDiagnostics`); a step that prints `foo.cpp:1:2: error: ...`
  reaches the Build console and does not create a Problems entry.
- **Failure stops the build.** The first non-zero exit ends the job with
  `Build step '<name>' failed.`; a step that cannot start reports
  `Build step '<name>' could not be started.`
- **Preflight.** An enabled command step without a program fails `build()` with
  `<Action> step '<name>' has no command.` before anything is queued. Only the lists this action
  runs are validated.
- The Configure action runs the configure list even when the adapter declares no configure step,
  so custom Configure steps work for make, Cargo and similar projects. If the Configure queue is
  empty and the adapter has no configure step, the job succeeds with `Nothing to configure.`;
  otherwise an empty command queue fails with
  `No build command is configured for this action.`

## 4. UI — Steps page below the build system

`SuBuildStepsPage` (core/build) is registered by the build-system plugin of the project type,
below that system's page: `cpp/build/systems/cmake/steps`, `cpp/build/systems/meson/steps`,
`cpp/build/systems/make/steps` and `rust/build/systems/cargo/steps`. The placement is deliberate:
the page's System rows show that build system's real commands, so it is not a language-wide page.
The class never knows a build-system id.

- **Active build configuration** — a combo from `SuBuildService::configurationsForProject()`;
  switching writes `build/activeConfiguration` and refreshes the artifact snapshot. That is the
  configuration the Build menu and the run/debug gates use.
- **One tab per action** — Configure, Build, Install, Clean, each an ordered checkable list. A
  System row shows the real command through `SuBuildService::buildCommandPreview(project,
  configuration, action)` (`Build: cmake --build ...`); a command row shows `name: program args`.
- **Add Step** — a menu with `Custom Process Step` (the System step is always present; it cannot
  be removed, but it can be disabled and moved).
- **Remove / Move Up / Move Down** edit the current tab's list.
- **Step Details** — name, command (+ Browse), arguments (shell-like quoting, split with
  `QProcess::splitCommand`), working directory (+ Browse) and a `KEY=VALUE` environment box; a
  System step shows its command preview instead of the form.
- Every edit is written immediately, like the other gusu pages; `Restore Defaults` resets all
  four lists.

**The active configuration is visible and switchable.** The main tool bar carries the active
configuration in a combo box (`mainToolBarBuildConfiguration`): switching it writes
`build/activeConfiguration` and refreshes the artifact snapshot, exactly like the page's
selector. The Configure/Build/Rebuild/Clean command labels also carry the configuration label,
e.g. `Build (Debug)`, and `SuIdeWindow` refreshes both when the project, the configuration
(artifact refresh) or the menu changes. Because the ProjectView context menu shares those
QAction objects, the same suffix appears there.

**Build Settings without the Properties dialog.** The main tool bar's gear and the first entry
of the Build menu are one command (`SuBuildActionIds::Settings`). It opens
`SuProjectSettingsDialog` for the active project with every page below the profile's build-system
prefix (`cpp/build/systems/` for the C++ window, `rust/build/systems/` for the Rust window) as
tabs, each with the project's INI provider. A new build-system page therefore appears in that
dialog without a window change.

The dialog is the Preferences widget for those pages: it loads a page when the dialog is built
and again every time that page is shown, so a value another page just wrote is picked up. That is
what keeps this page's System command preview in step with the build-system page's toolchain.

Limitations:

- configuration Add/Clone/Rename/Remove is not in this page (the combo only selects);
- Deploy steps, per-step collapsible Details, drag-and-drop reordering and custom output parsers
  are not supported;
- the step list is project-level only (no workspace-level page).

## 5. Tests

- `gusu_build_steps_test` — default per-action sequences, ordering relative to each System step,
  configure steps running before a build, install/clean isolation, no diagnostics from step
  output, failing step aborts and is named, disabled step skipped, bare-array compatibility,
  invalid JSON fallback, missing-command preflight naming the action.
- `gusu_build_steps_page_test` — page renders four tabs, add/fill persists the JSON object,
  reload restores each list, uncheck/move/remove/restore defaults, malformed environment is
  reported and not stored, Configure and Build lists stay separate, Debug/Release lists stay
  separate.
- `gusu_cpp_project_plugins_test` / `gusu_rust_project_plugins_test` — the page is registered
  below the matching build-system page and not for other project types.
