# Project Files and CMakeLists.txt Synchronization

Scope: keep a CMake project's `CMakeLists.txt` source lists in sync with files created, renamed,
moved and removed in the Project view, plus an explicit `Add Existing Files...` action.
Not in scope: globs, variables holding source lists, `#include` rewriting, Cargo and Make
(see `docs/build-system-design.md` §8.8), and files changed outside the application. Meson's
`meson.build` synchronization is provided by its own backend behind the same service (see
`docs/meson-editor-design.md` §4).

Related: `docs/project-editor-sync-design.md` (project file lifecycle and the path-change
sink), `docs/cmake-editor-design.md` (the plugin that provides this service),
`docs/build-system-design.md`, `AGENTS.md`.

## 1. Model

Two input paths, one engine:

| Path | Trigger | Presentation |
|---|---|---|
| Automatic | `SuProjectFileOperations` created / moved / removed something; `File > New` created a file | silent on success, Problems on refusal/failure |
| Manual | Project view context menu `Add Existing Files...` | file picker, then a summary dialog |

Both end in the same `SuCmakeFileModel` + policy code, and both produce `SuTextEdit`s applied
either to an open buffer (one undo step) or to the file on disk through `SuDocument`.

### 1.1 The switch

A project decides whether gusu participates at all. The switch is a property of the project, so
it lives in the project's own settings, not in Preferences: the Project view's context menu
carries a checkable **Manage Project Files** action (default on) that writes
`build/cmake/manageBuildFiles` into `GusuProject.ini`. The key is read through
`SuBuildSettings::option(project, "build/cmake", "manageBuildFiles", true)`, so a workspace-level
`gusu/build/cmake/manageBuildFiles` value is the fallback when the project has no override.

| Key | Where | Default | Meaning |
|---|---|---|---|
| `build/cmake/manageBuildFiles` | Project view action, `GusuProject.ini` | on | Automatic add/remove/rename/move edits are applied. Off = gusu never writes a build file; the manual action stays available. |
| `configureAfterSave` | CMake build page | on | Saving a CMake file runs a background configure (§8). Ignored while management is off. |

Off is the answer for projects that collect their sources with `file(GLOB ...)`, their own
CMake functions, or a generator: gusu must not fight them. The switch is deliberately narrow —
`Build` keeps working in both states.

### 1.2 `Add Existing Files...`

The Project view appends one context-menu action (text: `Add Existing Files...`). It is enabled
when a `SuProjectBuildFileSync` service is installed and the current row's path is covered by a
backend (`isAvailableFor()`); the provider supplies the picker's file filter, and the picker
starts at `SuProjectView::targetDirectory()`. The chosen files go through the same "created"
path as a file created in the IDE.

This is the escape hatch for everything gusu cannot observe: files copied in before the IDE
started, files added by `git checkout`, files added by a script. The action is explicit, so it
works even while `manageBuildFiles` is off — the user asked for this one file.

## 2. Contracts

```cpp
// core/project/SuProjectResourceSink.h — reported by SuProjectFileOperations
class SuProjectResourceSink
{
public:
    virtual ~SuProjectResourceSink() = default;
    virtual void pathsCreated(const QStringList& paths) = 0;                 // files only
    virtual void pathsMoved(const QString& oldPath, const QString& newPath) = 0; // file or directory
    virtual void pathsRemoved(const QStringList& paths) = 0;                // files, captured before deletion
};

// core/project/SuProjectBuildFileSync.h — the service a language plugin provides
struct SuProjectBuildFileSyncResult
{
    QStringList added;     // paths now listed in a build file
    QStringList skipped;   // paths deliberately left alone
    QStringList messages;  // translated reasons, grouped
    bool ok() const { return skipped.isEmpty() && messages.isEmpty(); }
};

class SuProjectBuildFileSync : public SuService, public SuProjectResourceSink
{
public:
    /// True when a build file the service understands covers @p path.
    virtual bool isAvailableFor(const QString& path) const = 0;

    /// Project-level switch: whether automated edits are allowed; false outside a project.
    virtual bool isManaging(const QString& path) const = 0;
    virtual bool setManaging(const QString& path, bool enabled) = 0;

    /// Context-menu label and file-picker filter for the explicit action.
    virtual QString actionText(const QString& path = {}) const = 0;
    virtual QString fileDialogFilter(const QString& path = {}) const = 0;

    /// Applies the "created" path to @p files; never shows UI. Ignores manageBuildFiles.
    virtual SuProjectBuildFileSyncResult addExistingFiles(const QStringList& files) = 0;
};

GUSU_EXPORT void suRegisterProjectBuildFileSync(std::unique_ptr<SuProjectBuildFileSync> backend);
```

`pathsCreated`/`pathsRemoved` always carry **files**: the operations class expands a copied or
removed directory to its files (before deleting, so a removed directory's files are still
known). `pathsMoved` keeps the file/directory pair because both a source-list rename and an
`add_subdirectory` rename need it.

Wiring:

- `SuProjectFileOperations` has `setResourceSink()`; `SuCppProjectViewCreator` passes
  `SuServices::get<SuProjectBuildFileSync>()` (null when no build-file provider is deployed).
- `SuProjectView::setResourceSync()` forwards it; the view drives the manual action and the
  `Manage Project Files` check box.
- `SuCppWindow`'s `File > New` path calls `pathsCreated()` after a successful create, so
  `File > New > C++ Class` adds the `.cpp` and the `.h` in the same step.
- `suRegisterProjectBuildFileSync()` owns one host service: the first call adds a router,
  subsequent calls add a backend. Path-based calls go to the first backend that claims the path;
  `pathsCreated/Moved/Removed` fan out to every backend, and each backend filters paths it does
  not handle. `gscmakeeditor` registers `SuCmakeProjectSync` in `doRegisterContributions()`; the
  Meson plugin registers its own backend through the same function.

`core/project` only knows the generic interface; no CMake text or grammar lives in core.

## 3. Locating the edit

1. **Build file**: the nearest `CMakeLists.txt` walking up from the file's directory, never
   above the project root. No file found -> skip with a message.
2. **Parse**: `SuCmakeFileModel` parses the text with the vendored grammar. A tree with any
   ERROR or MISSING node means "do not touch": the model refuses and the failure is reported.
3. **Target**: every target-declaring command in that file — `add_executable`, `add_library`,
   Qt's `qt_add_executable`, `qt_add_library` and `qt_add_plugin` (the `qt6_` spellings too) and
   `target_sources` — whose target name is literal, or is `${VAR}` resolvable through a
   same-file `set(VAR <literal>)` with exactly one value. Exactly one distinct target -> use it.
   Zero or more than one -> refuse; no dialog, no guessing.
4. **List**: for the chosen target, a header prefers the `FILE_SET ... TYPE HEADERS` list whose
   `BASE_DIRS` contains the file's directory (the longest matching base directory wins; the
   first header file set is the fallback); otherwise the first plain `target_sources` run;
   otherwise the `add_executable`/`add_library`/`qt_add_*` command itself.
5. **Keyword filter**: only literal arguments are candidates. Visibility and type keywords
   (`PUBLIC`, `PRIVATE`, `INTERFACE`, `FILE_SET`, `TYPE`, `HEADERS`, `FILES`, `BASE_DIRS`,
   `SHARED`, `STATIC`, `MODULE`, `OBJECT`, `WIN32`, `MACOSX_BUNDLE`, `EXCLUDE_FROM_ALL`,
   `ALIAS`, `IMPORTED`, `GLOBAL`, `MANUAL_FINALIZATION`, `NO_UNICODE`, ...) and the `\`
   line-continuation token are never sources. A Qt keyword that takes a value
   (`qt_add_plugin`'s `CLASS_NAME`, `OUTPUT_NAME`, `OUTPUT_TARGETS`, `PLUGIN_TYPE`) is skipped
   together with the value that follows it.

## 4. Path form and idempotency

- The argument is the path relative to the CMakeLists' directory, with `/` separators, quoted
  only when it contains whitespace, `#`, `;`, `(`, `)`, `"` or `\` (CMake escaping: `\"`, `\\`).
- `pathsCreated` on a file already listed in any of the target's lists is a no-op.
- `pathsRemoved` removes every literal occurrence of the path in the target's lists; the target
  must keep at least one source argument, otherwise the removal is refused and reported
  (a target with no sources fails the next configure).
- Header files (`.h .hh .hpp .hxx .h++ .inl .ipp .tpp .cuh`) are added too: gusu's generated
  projects list the header next to its source, and install/`FILE_SET` users need it listed.
  C/C++ source suffixes include the Objective-C and CUDA forms as well (`.m .mm .cu`).

## 5. Splice rules (why comments and layout survive)

The model edits text; it never regenerates a command. Two anchors, both measured from the
arguments, not from the closing parenthesis (the parentheses are siblings of the argument list):

- **Insert**: one argument per line. An argument whose directory already appears in the list is
  placed after the last source of that directory block, so adding `common/Foo.cpp` to a list
  grouped by `build/`, `common/`, `workbench/` does not land after `workbench/`; a directory
  with no existing entry falls back to appending after the last source. When the `)` already
  sits on its own line, the new
  argument goes after the last one with that line's indentation; otherwise it gets its own line
  (the indentation of an argument that already owns its line, else four spaces inside the
  command's indentation) and the `)` moves to its own line too. A trailing comment keeps its
  line, so the new argument starts after it. A single-line `add_executable(app main.cpp)`
  therefore becomes `add_executable(app main.cpp` / `    new.cpp` / `)`: the first line is left
  alone, and every subsequent file lands on its own line.
- **Remove**: an argument that owns its line takes the line and its break with it, so no blank
  line remains; an inline argument takes exactly one separator run, never both sides — removing
  `b.cpp` from `a.cpp b.cpp c.cpp` leaves `a.cpp c.cpp`, not `a.cppc.cpp`. A comment that shared
  the deleted line stays on its own line.
- **Rename**: replace the argument text in place (same list, same position); a move across
  build files is remove + add.

Every edit is an `SuTextEdit` with `expected` set to the current text of the range, so
`SuDocument::applyTextEdits()` refuses a stale range when the file changed underneath.

**The plan is verified before anything is written.** `SuCmakeFileModel::textAfterEdits()`
applies the edits to a copy, the copy is parsed again, and the target's literal source values
must equal the expected multiset (old + added, old - removed, or old with the renamed value).
A plan that would glue two arguments, drop a surviving one or leave an invalid file is refused
and reported instead of being written — a splice bug must never corrupt a build file.

## 6. Transfers and appends

| Operation | Edits |
|---|---|
| Create file (in IDE or `Add Existing Files...`) | add to the nearest file's target |
| Copy file/directory | the copies are created paths -> add each file |
| Rename file | replace the literal argument in place |
| Move file inside one build file | replace the literal argument in place |
| Move file across build files | remove from the old file, add to the new one |
| Rename/move directory | rename the parent's `add_subdirectory` literal and a `FILE_SET ... BASE_DIRS` value that names the directory; for every file under it, rename its literal entry when the nearest build file stays the same (only the relative path changed, e.g. `core/build/` -> `core/project/build/`), or remove + add when the build file changes. Only entries that were listed before are moved; a directory with its own `CMakeLists.txt` keeps every relative path and produces no edit. |
| Remove file | remove the literal argument from every list of its target |
| Remove directory | expand to files before deletion, then remove each |
| Create directory | nothing (a directory alone is not a source) |

## 7. Ordering, conflicts, failure

- Notifications arrive **after** the disk operation succeeded. The build file edit is a second
  step: if it fails, the file operation is not rolled back (the file is already created, moved
  or gone). The failure is reported, and the next configure may complain about the stale entry.
- **Open buffer**: when the build file is open in an editor, the model parses the *buffer* text
  and the edits are applied through `SuEditor::applyTextEdits()`, so the user sees the change in
  the tab and can undo it in one step. A modified buffer is not saved automatically; the normal
  dirty-tab rules apply.
- **Closed file**: a temporary `SuDocument` loads the text, applies the edits with the same
  expected-text check, and saves with the file's BOM/newline convention.
- **Read-only or unwritable build file**: reported, nothing is written.
- **Parse error in the build file**: reported, nothing is written (the model cannot locate a
  safe range).
- Failures are published through `SuProblemManager` under owner `cmake-sync/<project>` with the
  build file as the path (severity Warning); a successful sync clears that owner. The
  manual action additionally returns its summary to the view, which shows it in a dialog.
- External disk changes (`git checkout`, a file manager) are not synchronized; the tree refresh
  shows them and `Add Existing Files...` is the manual remedy.

## 8. Configure after save

Saving a `CMakeLists.txt` or `*.cmake` (not `*.cmake.in`, which is a configure template)
schedules a configure for the owning project when `manageBuildFiles` and `configureAfterSave`
are on:

- debounce 700 ms, so a burst of saves runs one configure;
- skipped when the project is not found, its build-system adapter is not CMake, or
  `SuBuildService::stateForProject()` is not Idle (a running build must not be canceled by a
  background configure);
- issued as `SuBuildAction::Configure` through `SuBuildService::build()`; its output goes to the
  Build console and its diagnostics to Problems, like any configure.

`Build` already configures before building, so this only shortens the window in which Problems
and the CMake File API data are stale.

## 9. Tests

| Test | Covers |
|---|---|
| `gusu_cmake_file_model_test` | parse: commands, targets (including `qt_add_executable`/`qt_add_library`/`qt_add_plugin` and the `qt6_` spellings), keyword filter and keyword values (`CLASS_NAME`), `set()` resolution, FILE_SET; insert/remove/rename golden text (single-line, multiline, trailing comment, CRLF input, quoted path with spaces); ERROR tree refusal; idempotency |
| `gusu_cmake_sync_test` | temp project: create/rename/move/remove with a fake/no service, including a `qt_add_executable` target; `manageBuildFiles` off does nothing; multiple targets refused; last source refused; `addExistingFiles` result; Problems owner |
| `gusu_cmake_sync_editor_test` | the build file open in an editor: edits land in the buffer (disk untouched until save), and deleting two adjacent inline arguments keeps the survivors apart in both orders |
| `gusu_project_file_operations_test` | the resource sink receives created/moved/removed *files*, with a removed directory expanded before deletion |
| `gusu_cmake_sync_integration_test` | temp CMake project: add a source through the service, then run the real `cmake -S -B` and assert it configures; skip 77 without `cmake` or a C++ compiler |

## 10. Decisions

1. Automatic edits are opt-out per project (`manageBuildFiles`), because glob/function-based
   projects are a legitimate style gusu cannot edit safely.
2. Refuse rather than guess: no target choice dialog, no glob expansion, no variable
   concatenation. The manual action is the answer when the engine says no.
3. Text-level edits with `expected` checks; never regenerate `CMakeLists.txt`.
4. One build-file service per workspace, routed to one backend per language; core only sees
   the generic interfaces.
5. CMake and Meson provide backends; Cargo and Make do not. Make has no source-list concept the
   IDE can own, and Cargo's manifest is not edited by this synchronizer.
6. Qt's `qt_add_executable`/`qt_add_library`/`qt_add_plugin` are treated exactly like
   `add_executable`/`add_library`: they create the target and take the same source
   arguments, so a Qt application's own build file (gusu's own `apps/gusu_cpp`) is editable.
   Their keyword values are not sources and not Ctrl+click references.
7. Only target source/header arguments, `add_subdirectory` and `FILE_SET ... BASE_DIRS` are
   rewritten. Other path references (`target_include_directories`, custom command paths,
   `install(DIRECTORY ...)`) are out of scope; a directory move that changes them needs a manual
   edit.
