# gusu VCS Design

The VCS module provides Git repository discovery and status, Project decorations, editor
decorations with line change bars, a Changes view, file-level and repository-level commands,
diff comparison, history, annotate, branch/tag/stash management, remote operations and a Git
console. All Git knowledge lives in the provider plugin; consumers depend on the service
contract and the shared vocabulary.

File-level commands: diff, whole-file stage/unstage, revert (selection or whole repository),
commit, amend, conflicted merge-stage diffs, conflict resolution, hunk staging, editor line
change bars, annotate, Log and `Vcs > Show Changes`, plus Diff/Log/Annotate/Stage/Unstage/Revert
in the Vcs menu, the editor context menu and the ProjectView Git submenu. Repository-level
commands: Fetch/Pull/Push, Pull Mode, Merge Branch..., Rebase onto Branch..., Continue/Skip/Abort
Rebase, Abort Merge, branch switching/creation, Repository History, Amend Last Commit...,
Stashes..., Tags..., Continue/Abort Operation and the Git console.

Audience: gusu core, app and plugin developers.

Related documents:
[`services-design.md`](services-design.md) (service protocol and lifecycle),
[`diff-design.md`](diff-design.md) (generic diff owned by the editor),
[`editor-design.md`](editor-design.md) (document/viewer/editor layers),
[`ide-feature-isolation.md`](ide-feature-isolation.md) (plugin ownership), and
`AGENTS.md` (tree and conventions).

## 0. Decisions at a glance

- **The service contract is `core/vcs/SuVcsService.h`; the shared data vocabulary is
  `core/contracts/SuVcsTypes.h`.** The data types are visible to Project, Editor decoration and
  the Changes view without making them depend on the VCS service; the QObject contract stays in
  the VCS domain, like `SuBuildService`/`SuDebugService`.
- **The only provider is Git through `SuProcessRunner`.** All Git knowledge (executable,
  arguments, porcelain parsing, discovery, watchers, limits) lives in `plugins/vcs/vcsservice`.
  No libgit2, no shell, no stored credential.
- **ProjectView is decorated through the model, not the view.** The decoration activates the existing
  `SuProjectItemRoles::VcsStatusRole` / `SuProjectItem::status` / `SuProjectItemDelegate`
  seam. The adapter `SuVcsProjectDecoration` feeds `SuProjectModel::setVcsStatuses()`.
  `SuProjectView` itself does not learn about VCS.
- **Editor decoration is a generic editor capability, not a VCS subclass.** `SuEditor` provides
  an owner-keyed file decoration (short badge + tooltip); `SuTextEditor` renders it in the tab
  title/tooltip and the status bar. `SuVcsEditorDecoration` is the VCS adapter. The same
  owner-keyed seam carries line change bars; the VCS adapter computes them from a HEAD
  comparison and the generic viewer paints them. Annotations use the viewer's owner-keyed
  inline annotation projection.
- **The Changes view is a normal shared panel.** Its source model is owned by the view creator
  (one per process, shared by all windows, like Problems); each view owns its proxy, filter and
  selection. The model lives in `core/vcs`; the view lives in the plugin, which only wires
  service -> model and activation -> editor service.
- **Refresh is event-driven and coalesced.** No polling. Project lifecycle, project-tree
  directory changes, editor save/path-change, Git metadata changes, application activation and
  an explicit Refresh all feed one per-repository, single-flight, trailing scheduler. Status
  output is capped and parsed without blocking the GUI thread.

## 1. Scope

### 1.1 Capabilities

- Discover repositories from opened projects, including:
  - a project root that is a repository root;
  - a project root inside a repository above it;
  - several repositories in one workspace;
  - nested repositories and initialized submodules.
- Model the status of a repository: branch/head/upstream/ahead/behind, operation in progress,
  and per-file staged/unstaged/untracked/renamed/deleted/conflicted state.
- ProjectView file decorations and branch/operation display for project rows, and a file-level
  editor tab/status decoration with line change bars.
- A Changes view grouped by repository and by staged/unstaged/conflict area, with stage/unstage,
  stage all, commit, revert, mark resolved, stash selected and diff actions.
- A comparison view for HEAD, index, working tree, conflict stages and arbitrary commits, with
  whole-file and hunk staging and syntax colours.
- File-level commands in the Vcs menu, editor context menu and ProjectView Git submenu;
  repository-level commands for history, branches, tags, stash, remote operations, merge/rebase
  and their continuation.
- History with paging, repository-wide history, text export and read-only snapshot editors.
- Refresh, coalescing, error reporting and optional-service degradation.

### 1.2 Explicit boundaries

- Repository-changing Git commands run only through the explicit VCS operations; destructive
  operations confirm first.
- Network authentication uses the system credential helper or SSH agent. The provider disables
  terminal prompts and never stores credentials.
- Reusing `SuDiffService`: `SuVcsDiffView : SuDiffView` owns its own `SuDiffModel`, as
  [`diff-design.md`](diff-design.md) §8 requires.
- Recursive filesystem watching of the whole worktree is not performed; §5.4 describes the
  notification coverage.

## 2. Layering and boundaries

```text
core/contracts/SuVcsTypes.h          data vocabulary shared by every surface (no QObject)
        ^                    ^
        |                    |
core/vcs/SuVcsService.h      core/vcs/SuVcsChangesModel
        ^                    ^
        |                    |
plugins/ide/cpp/projectview/SuVcsProjectDecoration
plugins/editorservice/SuVcsEditorDecoration
        ^                    ^
        |                    |
gscppprojectview          gsvcsservice (provider plugin)         gsvcschangesview
```

- `core/contracts/SuVcsTypes.h` contains no Git command, executable, setting key or process
  type. It is the vocabulary every consumer can include.
- `core/vcs/SuVcsService.h` is the capability: queries, refresh requests and status events. It
  knows no view, window, widget, project name or Git command line.
- `plugins/vcs/vcsservice` implements the capability. It owns every Git-specific decision:
  discovery heuristics, command arguments, porcelain parsing, watcher paths, timeouts, output
  caps and error text. It stores no `QWidget*`, `QcwWindow*` or project model.
- `SuVcsProjectDecoration` (project view plugin) and `SuVcsEditorDecoration` (editor service
  plugin) are **connectors**, not services: small long-lived objects that subscribe, translate
  and unsubscribe (the connector pattern in `services-design.md` §7.2). They live with the
  consumer that owns the model/view they decorate, so `core/vcs` neither includes nor serves
  `SuProjectModel`/`SuEditor`; a consumer that wants no decoration simply does not link the
  connector.
- `core/vcs/SuVcsChangesModel` and the plugin view are presentation only. They include
  `SuVcsTypes.h`, never `SuVcsService.h`; the creator in `gsvcschangesview` feeds them.
- No plugin links another plugin. A consumer includes the core service contract (`SuVcsService.h`)
  and, if it wants a decoration, owns the connector in its own plugin; CMake still links only
  `gusucore`/`gusuplugincontracts`.

Why the split contract types / service:

- Project and the Changes view need the status vocabulary. Making them include the VCS service
  would invert dependencies (Project -> VCS service) and pull a QObject capability into the
  tree model.
- `core/contracts` also hosts data records shared across modules (`SuProblems.h`,
  `SuSearchTypes.h`, `SuTextTypes.h`). VCS records belong there.
- The service itself is a domain capability like Build/Run/Debug, so its protocol lives in
  `core/vcs`, next to the adapters that compose it.

Conventions: every public core class is `GUSU_EXPORT` and follows
`docs/pimpl-conventions.md` (`SuVcsChangesModel`); pure data structs in `SuVcsTypes.h` do not
need an export macro. The headers are in the `core/CMakeLists.txt` public file sets, not only
the private source list, because plugins construct the model. The VCS view plugins and the two
decoration connectors are plugin code and need no core export; consumers reach the views through
`core/vcs/SuVcsChangesTarget.h` / `SuVcsHistoryTarget.h`.

## 3. Data model

All paths in the contract are **absolute and cleaned** (`QDir::cleanPath`), matching
`SuProblem`/`SuSearchMatch`, unless the field name says `relative`. Repository identity is the
canonical worktree root; file paths are built from the root as discovered so they compare with
`SuProjectItem::fullPath()` and `SuEditor::filePath()`.

```cpp
// core/contracts/SuVcsTypes.h

enum class SuVcsChangeKind : int
{
    Untouched,
    Untracked,
    Added,
    Modified,
    Deleted,
    Renamed,
    Copied,
    TypeChanged,
    Unmerged
};

/// The one-glance state a tree row or tab badge shows.
/// Values match the SuVcsStatus order (Untouched=0, New=1, ...) and include Conflicted.
enum class SuVcsSummaryStatus : int
{
    Untouched,
    New,
    Modified,
    Renamed,
    Deleted,
    Conflicted
};

enum class SuVcsOperation
{
    None,
    Merge,
    Rebase,
    CherryPick,
    Revert,
    Bisect
};

struct SuVcsFileStatus
{
    /// Repository-relative path with '/' separators. A trailing '/' is not stored;
    /// `directory` says whether the entry is an untracked directory.
    QString path;
    /// Rename/copy source, repository-relative; empty otherwise.
    QString originalPath;

    /// The staging area (Git's index) and the working tree, in backend-neutral terms.
    SuVcsChangeKind staged { SuVcsChangeKind::Untouched };
    SuVcsChangeKind unstaged { SuVcsChangeKind::Untouched };

    bool conflict { false };
    bool submodule { false };
    bool directory { false };

    SuVcsSummaryStatus summary() const;
};

struct SuVcsRepository
{
    QString root;        // absolute worktree root
    QString metadataDir; // provider metadata directory (Git's .git, worktree/submodule aware)
    QString name;        // basename for display
    QStringList projects;// project names whose roots map to this repository
};

struct SuVcsRepositoryStatus
{
    QString root;
    QString metadataDir;
    QString name;

    QString branch;      // empty when detached or unborn
    QString head;        // commit id, empty for an unborn branch
    QString upstream;    // empty when no upstream
    bool detached { false };
    bool unborn { false };
    int ahead { 0 };
    int behind { 0 };
    SuVcsOperation operation { SuVcsOperation::None };

    QList<SuVcsFileStatus> files;
    QString error;       // non-empty: last refresh failed; files may be the last good snapshot
    bool truncated { false };
    quint64 revision { 0 };
};
```

`summary()` precedence (documented because the tree can show only one state):

1. conflict -> `Conflicted`;
2. staged or unstaged `Deleted` -> `Deleted`;
3. staged `Renamed`/`Copied` -> `Renamed`;
4. staged `Added`, or untracked (staged or unstaged) -> `New`;
5. `Modified`/`TypeChanged` -> `Modified`;
6. otherwise `Untouched`.

This makes `AM` show as `New`, `RM` as `Renamed`, `MD` as `Deleted`, and `MM` as `Modified`.
The editor badge and the Changes view use the detailed staged/unstaged values, so nothing is
lost for the tooltip.

`SuVcsSummaryStatus` is aliased into the project layer:

```cpp
// core/project/SuProjectModelTypes.h
using SuVcsStatus = SuVcsSummaryStatus;
```

That keeps `SuProjectItem::status`, `VcsStatusRole` and `SuProjectItemDelegate` source
compatible while giving the enum a home that the Changes view can also use.

## 4. Service contract

```cpp
// core/vcs/SuVcsService.h
class GUSU_EXPORT SuVcsService : public QObject, public SuService
{
    Q_OBJECT
public:
    explicit SuVcsService(QObject* parent = nullptr) : QObject(parent) {}
    ~SuVcsService() override = default;

    /// The repositories known for the open workspace, ordered by root.
    virtual QList<SuVcsRepository> repositories() const = 0;

    /// Full status snapshots. A repository that was never refreshed successfully has no entry.
    virtual QList<SuVcsRepositoryStatus> repositoryStatuses() const = 0;

    /// The status of the file at @p absolutePath in the innermost repository containing it.
    /// False when the path is not inside a known repository or has no file status.
    virtual bool statusForPath(const QString& absolutePath,
                               SuVcsFileStatus* status,
                               QString* repositoryRoot = nullptr) const = 0;

    /// The last service-level failure (Git executable missing, discovery failed, ...).
    virtual QString lastError() const = 0;

    /// Re-runs discovery from the opened projects. Coalesced.
    virtual void requestDiscovery() = 0;

    /// Schedules a status refresh for the repository containing @p absolutePath. Coalesced;
    /// an unknown path is a no-op.
    virtual void requestRefresh(const QString& absolutePath) = 0;

    /// Schedules discovery and a status refresh for every repository. The Changes view's
    /// Refresh action uses it.
    virtual void requestRefreshAll() = 0;

signals:
    /// The repository set (roots, metadata, project mapping) changed. Consumers re-read
    /// repositories()/repositoryStatuses(); status signals follow per repository.
    void repositoriesChanged();

    /// The service-level error changed. Consumers that display lastError() refresh it even
    /// when the repository set did not change.
    void lastErrorChanged(const QString& error);

    /// One repository's complete status snapshot. Replaces the previous snapshot for root.
    void repositoryStatusChanged(const SuVcsRepositoryStatus& status);

    /// The repository is no longer known (project closed, .git removed, discovery failed).
    /// Consumers drop every state and decoration under root.
    void repositoryRemoved(const QString& root);
};
```

This is the status/query core of the interface; the content, staging, commit, conflict,
history, tag, branch, remote and stash requests and their completion signals are described in
the sections below.

`SuVcsService` is the consumer-facing **contract** and derives `SuService`. The provider's
`SuVcsServiceImpl` implements `serviceName()`, `initialize()`, `start()` and `stop()`, and is
registered with `SuServices::add<SuVcsService>(...)` Eager.
`SuVcsFileStatus::summary()` and the service constructor/destructor are small enough to stay
inline in their headers; no `SuVcsTypes.cpp`/`SuVcsService.cpp` is needed.

Protocol guarantees:

| Element | Guarantee |
|---|---|
| Thread | Everything runs on the GUI thread; `statusForPath()` is a cheap lookup. |
| Snapshots | Queries return copies; a caller never receives a mutable internal list. |
| Events | Synchronous, in service order. A status event is a full per-repository snapshot, not a delta. `repositoriesChanged` is emitted only when the repository set actually changes. |
| Service errors | Discovery and refresh failures set `lastError()` and emit `lastErrorChanged`; the Changes view updates its empty/error state without waiting for a repository or status change. |
| Revisions | `revision` increases only when a repository snapshot actually changes; a repeated identical refresh is silent. |
| Coalescing | Requests may be dropped/merged; the latest state wins. There is no per-request completion signal. |
| Failure | A failed refresh keeps the last good `files` and sets `error`; a repository that no longer exists is removed. |
| Startup | Registered Eager; `start()` may finish before any window. A missing Git executable leaves the service Ready with `lastError()` set, so the IDE still starts. |
| Shutdown | `stop()` cancels in-flight commands and watchers silently; no status signal is emitted after it returns. |
| Scope | Workspace/process level, like Build/Problems. No window or widget is stored. |
| Errors | Unknown path -> no-op/false; duplicate registration is rejected by the host; a failed activation is cached by the host. |

Identity: a repository is keyed by its canonical worktree root. Two project roots that resolve
to the same repository merge into one entry with two `projects` names. File status lookup uses
the **longest** matching root, so a nested repository wins over its parent.

## 5. Git provider

### 5.1 Placement and command execution

`plugins/vcs/vcsservice` contains:

- `SuVcsServiceProvider` (QcwPlugin): registers `SuVcsServiceImpl` Eager and owns the editor
  decoration connector;
- `SuVcsServiceImpl`: repository registry, refresh scheduler, watcher, signals, service
  lifecycle (`SuVcsService` + `SuService`);
- `SuGitCommand`: a thin `SuProcessRunner` wrapper (program, arguments, working directory,
  environment, timeout, output cap);
- `SuGitStatusParser`: pure porcelain v2 parser;
- `SuGitRepositoryDiscovery`: `rev-parse`, `submodule status` and the bounded nested scan;
- the per-repository `QFileSystemWatcher` is owned by `SuVcsServiceImpl`; there is no separate
  watcher class.

No other plugin contains a Git command. `SuGitCommand` never builds a shell string: the
executable is fixed to `git` (overridable in the provider's test hook) and every argument is a
`QStringList` element. A path beginning with `-` is passed after `--` where a command accepts
it, and never interpolated into an argument.

Common environment for every command:

```text
LC_ALL=C
GIT_TERMINAL_PROMPT=0     // never wait for a credential prompt
GCM_INTERACTIVE=never
GIT_PAGER=cat
GIT_OPTIONAL_LOCKS=0      // read-only commands must not take/write the index lock
```

Read-only status additionally passes `-c core.fsmonitor=false` so a repository-configured
fsmonitor hook is not executed by a background refresh. This is an intentional safety and
predictability choice.

Test code that spawns its own `git` against a repository the provider is using must set the same
`GIT_OPTIONAL_LOCKS=0` (`tests/TestGitProcess.h`), so the test command does not take
`index.lock` and interfere with a concurrent provider mutation.

Timeouts: 10 s for discovery commands, 30 s for `git status`; on timeout the runner is killed,
the job is reported as failed, and the previous snapshot is kept.

### 5.2 Repository discovery

Seeds are the locations of **opened** projects (`SuProjectManager::allProjects()` with
`isOpened()`). Closed projects do not keep a repository alive; if two projects share one
repository, closing one leaves it active because the other still seeds it.

`SuVcsServiceImpl::start()` schedules discovery once on the first event-loop turn from the
loaded projects. This is required because `SuProjectManager::initialize()` runs before
`SuServices::startEager()` and does not emit `projectAdded`/`projectOpened` for the projects it
loaded; waiting for a project signal would leave a startup workspace with no repositories until
the first manual refresh. The first turn is also important: session restore runs on the GUI
thread before it, and a discovery command launched during `start()` could hit its 10 s timeout
while the UI restores many tabs, leaving the service with no repositories. The same start-up
pass groups seeds by canonical root and scans each distinct repository once.

For each seed:

0. Before any seed, probe `git --version`. Git always prints a version; an exit-0/empty answer
   means the configured executable is a wrapper that returned without running Git, so the run
   fails with an explicit "did not report a version" error instead of every seed looking like
   "not a repository".
1. Run `git rev-parse --show-toplevel --absolute-git-dir --git-common-dir` with the seed as
   working directory. Exit 0 gives the worktree root and metadata directories. A non-zero exit
   means "not a repository" only when it is Git's ordinary not-a-repository failure (exit 128
   with a `not a git repository` message); a `SuProcessRunner` `FailedToStart` (Git missing,
   working directory gone), a cancellation, or a timeout is a service error and sets
   `lastError()`. A synchronous `SuProcessRunner::start()` false return is handled the same
   way (clear the in-flight flag, set the error, schedule the next attempt). Resolve
   `--git-common-dir` against the **seed** (or pass `--path-format=absolute`, Git >= 2.31),
   because `rev-parse` prints it relative to the current working directory, not the worktree
   root.
   The exit-0 output must contain existing absolute worktree and metadata directories. A
   launcher that drops Git's exit status and leaves the `not a git repository` text on stdout
   is treated as the same non-repository answer, not turned into a repository named after the
   error; any other unusable output is reported as a service error.
2. Add initialized submodules: `git submodule status --recursive`, parsing the path column;
   entries prefixed with `-` (not initialized) are skipped. The line is
   `<status><sha> <path> (<describe>)`; strip the optional trailing ` (<describe>)` and the
   leading status/sha rather than splitting on whitespace, because a submodule path may contain
   spaces.
3. Run a bounded scan below the seed for nested repositories that are not submodules:
   breadth-first, maximum depth 4 and 500 directories, skipping `.git`/`.hg`/`.svn` internals.
   A directory containing a `.git` entry (file or directory) is a candidate; do not descend
   into a candidate. This finds one level of nested repositories below the project root;
   repositories nested inside a discovered nested repository are outside the scan (their
   submodules are still found because every discovered repository's `submodule status` is
   scanned).
   When several seeds resolve to the same repository, the scan runs once for that repository
   with one visited set.
4. Verify each candidate with `rev-parse` and deduplicate by canonical worktree root. The
   emitted `root` stays the cleaned absolute path Git reports; only the identity comparison
   canonicalizes symlinks. The discovery result keeps the common Git directory in a
   provider-private map (the public repository record carries only the per-worktree metadata
   directory) so the watcher can cover linked worktrees without re-running `rev-parse`.

The scan is deliberately capped: a monorepo project root must not make opening a project walk
the whole tree. The provider schedules discovery when a project is added/opened/closed/removed/
renamed/relocated, and on an explicit Refresh. It does not run discovery on every directory
change; creating a nested `.git` during a session is picked up by the next explicit refresh or
the slower activation discovery pass.

### 5.3 Status command and parser

One command per repository, with the repository root as working directory:

```text
git -c core.fsmonitor=false -c color.status=false status
    --porcelain=v2 --branch -z --untracked-files=normal --ignore-submodules=none
```

- `--porcelain=v2 --branch` gives stable records plus `# branch.oid`, `# branch.head`,
  `# branch.upstream`, `# branch.ab`.
- `-z` makes paths raw UTF-8 and NUL-delimited; no C-style quoting is decoded.
- `--untracked-files=normal` collapses an untracked directory into one entry. This is a
  deliberate protection against an untracked build directory with 100k files; the entry is
  marked `directory = true`. Per-file staging of untracked content is not supported.
- `--ignore-submodules=none` keeps a modified submodule visible in the parent repository. The
  submodule also appears as its own repository when it is initialized and discovered.

The parser handles every porcelain v2 record:

| Record | Meaning | Mapping |
|---|---|---|
| `# branch.*` | branch headers | head/branch/upstream/detached/unborn/ahead/behind |
| `1 XY sub mH mI mW hH hI path` | ordinary change | X -> `staged`, Y -> `unstaged` |
| `2 XY sub ... path\0origPath` | rename/copy | as above, plus `originalPath` |
| `u XY sub ... path` | unmerged | `conflict = true`, both sides `Unmerged` |
| `? path` | untracked | `unstaged = Untracked`, `directory` from trailing `/` |
| `! path` | ignored | skipped (not requested) |

`sub` starting with `S` sets `submodule = true`. Unknown or malformed records are skipped and
do not fail the refresh. `truncated` is set when the file list or command output exceeds the
provider cap (20,000 file records and 16 MiB of output), so a very large repository still
produces a usable partial view with an explicit warning.

Operation in progress is read from the metadata directory (`MERGE_HEAD`, `rebase-merge/`,
`rebase-apply/`, `CHERRY_PICK_HEAD`, `REVERT_HEAD`, `BISECT_LOG`); it is a single enum in the
snapshot, not a per-file state.

An untracked directory entry whose path is a known nested repository root is omitted from the
parent snapshot: showing it as an untracked blob while the nested repository lists its own
files would duplicate the same change at two levels.

### 5.4 Refresh scheduler and file watching

There is no polling timer. The scheduler has:

- one debounce timer (250 ms) for refresh requests;
- a per-repository dirty flag and a per-repository in-flight job;
- at most 4 concurrent `git status` jobs, FIFO across repositories;
- a trailing run: events that arrive during a job mark the repository dirty again and are
  served after the current job finishes, with a minimum 500 ms between starts of the same
  repository;
- a generation per repository; a result from a removed/re-discovered repository is discarded.

Triggers:

| Trigger | Source | Action |
|---|---|---|
| Project added/opened/closed/removed/renamed/relocated | `SuProjectManager` signals | discovery (500 ms debounce) |
| Directory changed in a loaded project directory | `SuProjectModel::watchedDirectoryChanged` | refresh the repository containing that path |
| Editor saved or path changed | `SuEditorTopics::Saved` / `PathChanged` | refresh the path |
| Git metadata changed | `QFileSystemWatcher` on the root, metadata dir and `refs/*` dirs | refresh the repository |
| Application activated | `QApplication::applicationStateChanged` | refresh known repositories, at most once per 5 s; discovery at most once per 60 s |
| Changes view Refresh | view action | discovery + refresh all |

Not triggers: every keystroke, cursor movement, tree expansion, hover, or a timer. Unsaved
buffer contents never affect VCS status; status is the state of the index and worktree.
Application activation deliberately does **not** run discovery every time: re-running
`rev-parse` for every project on every focus change is wasted work when the project set has
not changed.

Watcher scope per repository:

- the worktree root itself (top-level file add/remove/rename);
- the metadata directory (index/HEAD replacement, lock/rename);
- the common metadata directory when it differs (worktrees);
- `refs/heads`, `refs/tags`, `refs/remotes` directories when they exist.

QFileSystemWatcher does not recurse and watches directories, not file contents. The
coverage for **content** changes of an existing file is therefore:

- an IDE save (the editor topic);
- Git's own index/ref update (the metadata watcher);
- a directory listing change (a create/delete/rename in a loaded directory);
- application activation or an explicit Refresh for anything else.

An external edit that changes only a file's bytes in a collapsed directory (or a file that is
not open in an editor) is not seen until activation/Refresh. `SuDocument` detects external
changes for open documents but publishes no topic, so the VCS badge can lag until the
next refresh even though the editor reloaded. Polling is deliberately not used.

Failure policy:

- A failed command keeps the last good `files`, sets `error`, and still emits
  `repositoryStatusChanged` so the Changes view can show the warning.
- A failure that says the directory is no longer a repository schedules discovery; discovery
  removes the repository if the seed is gone.
- A repository removal emits `repositoryRemoved` and then `repositoriesChanged`.
- A repeated identical snapshot does not emit, so a 250 ms refresh loop cannot make the
  Project tree or the editor tab flicker.

## 6. ProjectView decoration seam

### 6.1 Presentation seam

The project tree provides the presentation primitives:

- `SuProjectModelTypes.h`: `SuVcsStatus` and `SuProjectItemRoles::VcsStatusRole`;
- `SuProjectItem`: `status` field; `fullPath()` remains the general path accessor, but VCS
  status keys are computed from project location + relative path (see §6.3);
- `SuProjectModel::setVcsStatuses(root, QHash<absolutePath, SuVcsStatus>)`;
- `SuProjectModel::data()`: foreground color and tooltip for statuses; a project row exposes
  its current branch through `VcsBranchRole`, and the delegate paints `[branch]` after the name;
- `SuProjectItemDelegate`: paints a status dot at the row's right edge.

`SuProjectView` stays unaware of VCS; the adapter feeds the model.

### 6.2 Adapter

`plugins/ide/{cpp,rust}/projectview/SuVcsProjectDecoration` is created once by each project
view creator, after it creates the process-wide `SuProjectModel`. The connector
consumes `SuVcsService` itself; the service and core/vcs never see the model. The constructor is
`SuVcsProjectDecoration(SuProjectModel* model, SuVcsService* service, QObject* parent)`;
passing a null service resolves it from the service table, and the three-argument form lets a
test inject a fake without the service host:

```cpp
if (!mModel)
{
    mModel = new SuProjectModel { this };
    // Child of the model; exactly one per process. The null service resolves from the table.
    new SuVcsProjectDecoration { mModel, nullptr, mModel };
}
```

The adapter:

- resolves `SuVcsService` from the service table (or takes one in tests);
- applies `repositoryStatuses()` once at construction;
- subscribes to `repositoryStatusChanged` and `repositoryRemoved`;
- on `repositoryRemoved(root)` calls `model->setVcsStatuses(root, {})` and nothing else, so
  other roots (including a nested repository) keep their decorations;
- subscribes to `SuProjectModel::watchedDirectoryChanged` and forwards
  `requestRefresh(path)`;
- builds a `QHash<QString, SuVcsStatus>` for every file, using
  `QDir(root).absoluteFilePath(file.path)` cleaned, and calls
  `model->setVcsStatuses(root, map)`;
- calls `model->setVcsBranch(root, status.branch, status.ahead, status.behind)` with the same
  snapshot, and clears it on
  `repositoryRemoved`; the model resolves a project row through the longest repository root
  containing the project, so a nested repository wins for its own project;
- uses `summary()` for the tree value;
- never clears an outer repository's decorations when a nested repository updates.

A project view plugin that does not create this adapter simply gets no VCS decorations; the
project tree itself keeps working. The seam is profile-local: a profile that wants no VCS
decorations simply does not link the adapter.

### 6.3 Nested repositories and model storage

`SuProjectModel` stores status keyed by repository root so an update of an outer repository
cannot erase an inner repository's decoration:

```cpp
QHash<QString /*repositoryRoot*/, QHash<QString /*absolutePath*/, SuVcsStatus>> mVcsStatuses;
```

`setVcsStatuses(root, statuses)` replaces only that root's map and then refreshes the loaded
rows under that root. The model diffs the old and new maps and updates only paths whose
resolved summary actually changed; rows whose status is unchanged are not re-emitted. When the
repository root is not itself a row (a project inside a repository), the model walks the
loaded project roots below it instead. The walk **must not use the snapshot argument when
deciding a row's value**: after storing `mVcsStatuses[root]`, it resolves every visited item
through one helper that searches the whole nested map and picks the longest matching root
(`path == root || path.startsWith(root + '/')`, so `/repo` does not match `/repo2`). That is
what keeps an inner repository's decoration alive while the outer repository refreshes.
`scanChildren()` uses the same helper when a directory is loaded lazily. `dataChanged` is
batched per parent/contiguous sibling range, not emitted once per item.

Rows are not all decorated with their own record. A **file** shows its `summary()`; every
**non-file node** (a directory and the project root) is an aggregate and shows only
`Modified` when any changed path is at or below it, otherwise `Untouched`. This is what makes
a changed leaf mark every ancestor up to the project root without inventing `New`/`Renamed`/
`Deleted` states for folders. The aggregate is kept as a prefix set
`QSet<QString> mVcsChangedPaths` rebuilt from the nested status maps, so a directory loaded
lazily and an ancestor above a nested repository both get the right answer without a second
status snapshot.

The project row exposes its branch through `SuProjectItemRoles::VcsBranchRole`; `DisplayRole`
and `EditRole` stay the bare project name, so sorting, filtering, rename and saved expansion are
unaffected by a branch change. The delegate paints `[branch]` after the name in a theme-adaptive
branch color, with `↑ahead`/`↓behind` appended when non-zero. Only the branch name is shown, not
the repository name. A detached HEAD has no branch name and therefore no suffix. The branch map
is keyed by repository root like the status map, and is pruned with the status roots on
`rebuild()`.

Status keys are computed from the project location plus the item's relative path
(`project->location() + item->path`), not from `SuProjectItem::fullPath()`. `fullPath()` calls
`QFileInfo::exists()` and returns an empty string for a deleted file; using it for every row on
every refresh would add a filesystem stat per item, and a deleted file could never carry the
`Deleted` status anyway. The Project tree shows the surviving rows; the Changes view is the
surface that still lists a deleted path.

On `rebuild()`, the model prunes status roots that no longer intersect any project location, so
re-adding a project at the same path cannot inherit a removed repository's stale decorations.

`SuProjectModel` provides one generic fact signal:

```cpp
signals:
    void watchedDirectoryChanged(const QString& path);
```

emitted from `handleDirectoryChanged()` before the refresh. It says "the file system under this
watched directory changed"; it says nothing about VCS. The adapter is the only consumer.

The tooltip is `path + "\nVCS: " + statusText`, where `statusText` is a translated
"Modified"/"Added"/... label. The delegate uses the `Conflicted` color and the model's
foreground color for the dot when it is present, so there is one color table instead of two:
`SuProjectModel`, `SuProjectItemDelegate`, the editor tab and the Changes file rows all use
`SuVcsStatusColors::accent()`. The accents are a single light/dark compromise, so the project
dot does not need a separate dark-theme table. Directories and project rows are aggregated
as described in §6.3: any changed leaf marks every ancestor up to the project root as
`Modified`. The Changes view remains the complete per-file picture.

`.gusu/` and build output are not filtered by VCS. If `.gusu/` is untracked and not in
`.gitignore`, it is a real worktree change and appears; ignoring IDE-private directories is a
project policy decision, not a reason for the provider to invent exclusions.

## 7. Editor decoration seam

### 7.1 Why a generic editor API

VCS should not subclass `SuTextEditor` to draw a badge, and `SuTextEditor` should not include
`SuVcsService.h`. The tree provides an owner-keyed decoration pattern in
`SuTextViewer`; the editor tab needs the same idea at the editor level. The editor API is:

```cpp
// core/editor/SuEditor.h
struct SuEditorDecoration
{
    /// Short text appended to the tab title, for example "[M]" or "[!]".
    QString badge;
    /// Full tooltip text; empty leaves the path-only tooltip.
    QString toolTip;
    /// Optional tab label accent; invalid keeps the renderer/theme color.
    QColor textColor;
};

class SuEditor : public QcwView
{
    // ...
    /// Replaces this owner's file decoration; the default does nothing for editors without one.
    virtual void setFileDecoration(const QString& owner, const SuEditorDecoration& decoration);
    virtual void clearFileDecoration(const QString& owner);
};
```

`SuTextEditor` implements it with a `QMap<QString, SuEditorDecoration>`:

- `updateTitle()` appends the badges of all owners after the (possibly disambiguated) file
  name, composes the tab tooltip (`path` + each owner's tooltip), and applies the first valid
  owner color (owner-key order) through `QcwTabFolder::setTabTextColor()`; an invalid color
  clears the accent so the tab renderer's theme color returns;
- the status bar gets one `fileDecorationLabel` after the existing state label and before the
  Problems label; it shows the badges and the tooltip, hidden when no owner has a decoration;
- `openPath()`, `fileMoved()` and Save As clear the stored decorations, because a decoration is
  a fact about the old path; the VCS adapter re-applies it after the path change. Save As does
  not go through `fileMoved()`, so the editor either compares the decoration's path with the
  new document path or the connector clears the owner from the `PathChanged` handler before it
  applies the new path;
- `refreshTitle()` re-runs the same composition, so the duplicate-basename path needs no
  special case and badges survive a title refresh;
- two editors with the same basename keep the existing directory disambiguation; the badge is
  appended after it.

The API is deliberately file-level and short. Line-level marks are separate owner-keyed
projections: line change bars (§18.1) and inline annotations (§22.2). The VCS adapter computes
change bars from a HEAD comparison.

### 7.2 VCS adapter

`plugins/editorservice/SuVcsEditorDecoration` is created by the `gseditorservice` provider
plugin (not by the VCS service or its provider, so VCS stays headless and editor-free). It:

- subscribes to `SuEditorTopics::Opened`, `Saved` and `PathChanged` through
  `QcwTopicService::forApplication()`, retrying once on the next event-loop turn if the topic
  service is not ready at plugin load;
- resolves `SuEditorService` lazily with `SuServices::get<SuEditorService>()` and iterates
  `openEditors()`; it never stores an editor pointer;
- applies the current snapshot to every open editor once at construction, so a tab that opened
  before the connector attached does not wait for the next status event;
- on a repository status event, applies the decoration to every open editor under that
  repository; on `repositoryRemoved`, clears it;
- on save/path change, calls `requestRefresh(path)` and applies the current known status
  immediately (the refreshed status arrives asynchronously and corrects it);
- on open, applies the status if the repository is already known.

Badge and accent mapping (the tooltip carries the detail; the accent is an additional cue,
never the only one):

| Detail | Badge | Tab label accent |
|---|---|---|
| conflict | `[!]` | orange |
| staged or unstaged deleted | `[D]` | red |
| staged rename/copy | `[R]` | purple |
| staged added | `[A]` | green |
| untracked | `[U]` | green |
| modified/type changed | `[M]` | blue |

The accents are a single light/dark compromise shared by `SuVcsEditorDecoration` and the
Changes model (`SuVcsStatusColors`), backed by the `SuColorScheme` VCS roles: New `#2ea043`,
Modified `#3d8bfd`, Renamed `#a371f7`, Deleted `#f85149`, Conflicted `#d96a1f` by default. Each
keeps roughly a 3.3:1 contrast on the light and dark tab backgrounds, so a theme switch does not
recolour the tab. The `appearance/version-control` preferences page edits those roles, persisted
with the shared color scheme under `gusu/colors/<id>`. The tab badge, the status letter and the
tooltip remain the accessible signals; a dirty tab still gets the folder's `*` marker in the
theme's normal text color.

Tooltip example: `VCS: modified in working tree; staged: added`. The repository and branch are
shown by the Changes view, not repeated on every editor tab. The decoration is file-level, so it
stays correct while the buffer is dirty; only saves and external worktree/index changes move it.
An unsaved buffer edit does not change the badge: the tab's existing dirty marker is the
editor's own state, and VCS reports the file on disk and in the index.

## 8. Changes view

### 8.1 Ownership

| Concern | Owner |
|---|---|
| View type `gusu.SuVcsChangesView` | `core/contracts/SuVcsViewTypes.h` (header-only) |
| Source model class | `core/vcs` (`SuVcsChangesModel`) |
| View class | `plugins/vcs/changesview` (`SuVcsChangesView`, `SuVcsChangesViewCreator`) |
| Source model instance | `SuVcsChangesViewCreator` (one per process, shared by every window) |
| Per-view proxy, filter, expansion, selection | each `SuVcsChangesView` |
| Service subscription and snapshot seeding | the creator |
| File activation -> editor | the creator, through `SuEditorService` |
| Placement | `SuCppPerspective` and `SuRustPerspective`, bottom folder, next to Problems/Search/Build/Run |

The model is presentation data and never includes `SuVcsService.h`. The creator seeds it from
`repositoryStatuses()`, applies `repositoryStatusChanged` snapshots (inserting a repository
that is not in the last snapshot yet), rebuilds when `repositoriesChanged` reports an
added/removed root, and removes on `repositoryRemoved`. The model is process-wide because VCS
status is workspace-scoped data (the same rule as Problems); each window still has its own
proxy and selection.

### 8.2 Model

`SuVcsChangesModel : QcwTreeModel`, one column (`Resource`):

```text
▾ gusu — main ↑2 ↓1
    ▾ Merge Conflicts (1)
        !  src/merge.cpp
    ▾ Staged Changes (2)
        A  src/new.cpp
        R  src/renamed.cpp        (tooltip: from src/old.cpp)
    ▾ Changes (3)
        M  src/main.cpp
        M  src/staged_and_modified.cpp
        U  build-untracked/
▾ other-repo — detached at 1a2b3c4
    ...
```

Rules:

- Only repositories with changes or errors are shown; a clean repository is omitted, and the
  empty state says "No changes." The status line counts repositories, changed files, conflicts
  and errors. Branch/head/upstream/ahead/behind are displayed on a shown repository; a clean
  repository has no row, so its branch is not surfaced in the Changes view.
- Fixed group order: `Merge Conflicts`, `Staged Changes`, `Changes`. A conflicted file appears
  only in the conflict group. A file with both staged and unstaged changes appears once in
  each of the other two groups.
- File rows show the repository-relative path; the tooltip has the absolute path, the
  staged/unstaged kinds, the original path and the repository branch. Untracked directories
  keep a trailing `/`.
- `error` on a repository adds an error child row; the last good files may still be shown and
  the status line reports the error. `truncated` adds a note row/status.
- Sorting: repositories by name/root; groups fixed; files by path (case-insensitive).
- Update granularity: a repository snapshot is diffed against the rows already shown. Unchanged
  file rows keep their identity, only inserted/removed/changed file rows produce row signals,
  and the groups themselves are not replaced when only their file set changes. Removing and
  re-inserting a whole repository subtree on every refresh would collapse the user's expanded
  groups on each save, which conflicts with the normal "preserve user expansion" rule.
  `repositoriesChanged` does a full rebuild only when a root was added or removed; a
  mapping-only change updates the repository labels in place.
- Roles: `IsGroupRole`, `RepositoryRootRole`, `AreaRole` (`Conflict`/`Staged`/`Unstaged`),
  `PathRole` (absolute), `OriginalPathRole`, `StatusRole`, `ToolTipRole`. File rows also answer
  `Qt::ForegroundRole` with the same `SuVcsStatusColors` accent as the editor tab. The rows'
  status letters are real text, so the view is not color-only; per-row codicons are not used.

### 8.3 View

`SuVcsChangesView : SuTreeView` lives in `plugins/vcs/changesview`; its constructor only sets
the identity, and `SuVcsChangesViewCreator` creates the per-view proxy and calls
`setupUi(model, proxy, false /*filter bar*/, true, true)` after it. `postSetupUi()` builds the
toolbar, actions and status line; the last step turns header sorting off. Sorting stays off:
header sorting would reorder the fixed `Merge Conflicts`/`Staged Changes`/`Changes` groups and
override the model's path order. The model owns ordering. The view implements
`core/vcs/SuVcsChangesTarget.h` (`currentRepositoryRoot()`), the only cross-plugin surface
`SuWindow` needs; it does not include the plugin view header.
- Top-right toolbar: a `SuToolBar` (the same pattern as `SuSearchResultsView`) with Refresh,
  Open Diff, Stage, Stage All, Stash Selected..., Unstage, Revert..., Revert All..., Mark
  Resolved and Commit.... `SuTreeView` has actions, not a toolbar, so the view creates its own.
  The tree's expand/collapse/filter actions keep their normal context-menu/filter-bar behavior;
  they are not added to the toolbar. The actions follow the selection and the repository state;
  their enablement rules are described with each operation.
- A status line at the top of the panel, above the filter bar and the tree (the Search Results
  layout): `"7 changes in 2 repositories · 1 conflict · 1 error"`.
- Signals: `fileActivated(absolutePath)`, `refreshRequested()` and the operation signals
  described in §13.4, §14.4, §16.3, §21 and §32.2. The view does not know an editor; the
  creator checks `QFileInfo::isFile()` and calls
  `SuEditorService::openFile(view, path)`. A deleted or untracked-directory row produces a
  notification instead of an editor tab.
- Empty/unavailable states: no repository, clean worktree, VCS service absent, Git missing.
  The last one uses `lastError()` from the service.
- No persistence of results: a restored window asks the live service, exactly like Problems
  and Search Results. `SuTreeView` persists expanded paths only; the filter text is
  per-session.

### 8.4 Status line and row notes

- `changeCount()` counts unique non-conflict paths; a file changed on both sides counts once
  there and once in each of the two groups as a row. Conflicts are counted separately, as are
  repositories with an error and repositories with a truncated snapshot. This is what the
  status line summarizes.
- The status line is `"<n> changes in <m> repositories"` plus `" · <n> conflict(s)"`,
  `" · <n> error(s)"` and `" · status truncated"` when those counts are non-zero. When no
  repository row is shown, it says `"No changes."` (a known, clean workspace) or
  `"No repositories. Open a project inside a Git repository."`; a non-empty service error
  (Git missing, VCS absent) replaces those messages.
- A repository-level `error` note and a truncation note are the first children of the
  repository row, before the three fixed groups. Clearing the error or the truncation removes
  the note in place.
- `SuVcsChangesView` expands the seeded repositories and groups once (`expandToDepth(1)`). A
  newly inserted repository opens expanded; a newly inserted group expands only while its
  repository is expanded, so a user collapse survives the frequent status refreshes.
- The panel requests `SuVcsService::requestRefreshAll()` for Refresh; it never re-parses or
  re-reads Git itself. A restored window seeds from the live service, exactly like Problems.

## 9. Refresh matrix summary

| Event | What happens | Latency |
|---|---|---|
| Open project | discovery, then status for each repo | 500 ms debounce + Git |
| Project tree directory change | status for the containing repo | 250 ms debounce + Git |
| Editor save/Save As | status for the path | 250 ms debounce + Git |
| Git index/HEAD/refs change | status for the repo | 250 ms debounce + Git |
| App activation | refresh known repositories; discovery at most every 60 s | once per 5 s |
| Changes view Refresh | discovery + all statuses | immediate request |
| Conflict/merge state | part of the same status snapshot | same as status |

Nothing blocks the GUI thread: `SuProcessRunner` is asynchronous, output is buffered with a
cap, and parsing runs in the finished callback; the contract does not depend on where parsing
runs.

## 10. Files

### 10.1 Files

| File | Purpose |
|---|---|
| `core/contracts/SuVcsTypes.h` | `SuVcsChangeKind`, `SuVcsSummaryStatus`, `SuVcsOperation`, file/repository/repository-status records, `summary()`, metatypes |
| `core/vcs/SuVcsService.h` | QObject service contract: queries, requests, signals, guarantees |
| `plugins/ide/cpp/projectview/SuVcsProjectDecoration.h/.cpp` | project-side VCS connector: `SuVcsService` -> `SuProjectModel`; nested-repo application; directory-change refresh |
| `plugins/editorservice/SuVcsEditorDecoration.h/.cpp` | editor-side VCS connector: `SuVcsService` -> `SuEditorDecoration`; editor topics; open-editor refresh |
| `core/vcs/SuVcsChangesModel.h/.cpp` | repository/group/file rows, counts, roles, per-repository updates |
| `core/contracts/SuVcsViewTypes.h` | view type ids: Changes, DiffView, History, Console |
| `core/vcs/SuVcsChangesTarget.h` | pure interface the view implements (`currentRepositoryRoot()`), so core code does not include the plugin view |
| `core/vcs/SuVcsActionIds.h` | stable ids for the Vcs menu and context-menu commands |
| `core/vcs/SuVcsCommandController.h/.cpp` | file-level command resolution, diff/stage/unstage/revert/log/annotate and notifications |
| `core/vcs/SuVcsRepositoryController.h/.cpp` | repository-level resolution, remote/integration/branch/stash/tag actions, dirty-editor save and relaunch |
| `core/vcs/SuVcsDiffView.h/.cpp` | `SuDiffView` subclass for VCS comparisons, hunk selection and file/resolution actions |
| `core/vcs/SuVcsDiffOpener.h/.cpp` | opens and reuses VCS diff tabs |
| `core/vcs/SuVcsHistoryOpener.h/.cpp` | retargets and reveals the History view |
| `core/vcs/SuVcsHistoryTarget.h` | pure interface the History view implements (`setTarget`, `refresh`, `revealCommit`, ...) |
| `core/vcs/SuVcsBranchDialog.h/.cpp` | branch picker for Merge, Rebase and Switch |
| `core/vcs/SuVcsCommitDialog.h/.cpp` | commit/amend message and push-after-commit |
| `core/vcs/SuVcsStashDialog.h/.cpp` | stash manager with file preview |
| `core/vcs/SuVcsTagDialog.h/.cpp` | tag list, delete, push and fetch |
| `plugins/vcs/CMakeLists.txt` | adds the VCS plugin subdirectories |
| `plugins/vcs/vcsservice/CMakeLists.txt` | provider plugin target |
| `plugins/vcs/vcsservice/PluginInfo.h` | plugin metadata |
| `plugins/vcs/vcsservice/gsvcsservice.json` | empty metadata map |
| `plugins/vcs/vcsservice/SuVcsServiceProvider.h/.cpp` | `QcwPlugin`, category `VcsService`, registers the eager service and its VCS preferences page |
| `plugins/vcs/vcsservice/SuVcsServiceImpl.h/.cpp` | `SuVcsService` + `SuService` implementation: registry, scheduler, watcher, signals, lifecycle, test hook for the Git executable |
| `plugins/vcs/vcsservice/SuGitCommand.h/.cpp` | `SuProcessRunner` wrapper: env, timeout, output cap |
| `plugins/vcs/vcsservice/SuGitStatusParser.h/.cpp` | pure porcelain v2 `-z` parser and `summary()` verification |
| `plugins/vcs/vcsservice/SuGitRepositoryDiscovery.h/.cpp` | `rev-parse`, `submodule status`, bounded nested scan, canonical dedup, project mapping, private common-directory map |
| `plugins/vcs/vcsservice/SuVcsPreferencesPage.h/.cpp` | Git preferences page: pull mode, executable, authentication guidance |
| `plugins/vcs/vcsservice/SuVcsColorsPreferencesPage.h/.cpp` | Version Control colors page |
| `plugins/vcs/changesview/CMakeLists.txt` | view creator plugin target |
| `plugins/vcs/changesview/PluginInfo.h` | plugin metadata |
| `plugins/vcs/changesview/gsvcschangesview.json` | empty metadata map |
| `plugins/vcs/changesview/SuVcsChangesView.h/.cpp` | `SuTreeView` panel, filter, status line, toolbar/action wiring, activation and operation signals |
| `plugins/vcs/changesview/SuVcsChangesViewCreator.h/.cpp` | shared model, service subscription, editor navigation, view creation and `setupUi()` |
| `plugins/vcs/diffview/SuVcsDiffViewCreator.h/.cpp` | diff view creator from the saved arguments |
| `plugins/vcs/historyview/SuVcsHistoryView.h/.cpp` | per-window History view: commit table, file list, embedded diff |
| `plugins/vcs/historyview/SuVcsHistoryModel.h/.cpp` | commit rows |
| `plugins/vcs/historyview/SuVcsCommitFilesModel.h/.cpp` | changed-file rows for a commit |
| `plugins/vcs/historyview/SuVcsHistoryViewCreator.h/.cpp` | service requests, snapshot editing, comparisons and persistence |
| `plugins/vcs/console/SuVcsConsole.h/.cpp` | Git console (`SuConsole`) for live network output |
| `plugins/vcs/console/SuVcsConsoleCreator.h/.cpp` | console view creator |
| `docs/vcs-design.md` | this document |

### 10.2 Integration points

| File | Integration |
|---|---|
| `core/CMakeLists.txt` | includes `core/vcs` sources and a `headers_vcs` FILE_SET; includes the Changes model and public headers in the install/export list |
| `core/project/SuProjectModelTypes.h` | includes `SuVcsTypes.h`; `using SuVcsStatus = SuVcsSummaryStatus` (with `Conflicted`) |
| `core/project/SuProjectModel.h/.cpp` | nested repository status map; separator-safe longest-root lookup; `watchedDirectoryChanged`; `VcsBranchRole` branch/ahead/behind; tooltip text; batched `dataChanged`; prune on rebuild |
| `core/project/SuProjectItemDelegate.cpp` | `Conflicted` color; reuse the model's foreground color for the dot; keep the dot/tooltip contract |
| `core/editor/SuEditor.h` | owner-keyed decoration, line change bar and inline annotation set/clear APIs; `reloadDocument()`, `saved()`; `contextMenuAboutToShow()` |
| `core/editor/SuTextEditor.h/.cpp` | stores owner-keyed decorations, line bars and annotations; tab badge/tooltip; status-bar label; clears file decorations on path changes; snapshot editors |
| `core/editor/SuTextViewer.h/.cpp` | owner-keyed line change bars and inline annotations |
| `core/editor/SuDocument.h/.cpp` | read-only snapshots under a pseudo path |
| `core/contracts/SuIconNames.h` | VCS icons including `ViewChanges`; all icons are listed in `all` |
| `plugins/CMakeLists.txt` | `add_subdirectory(vcs)` |
| `plugins/ide/{cpp,rust}/projectview` | each creator creates one `SuVcsProjectDecoration` with the shared model |
| `plugins/editorservice/SuEditorServiceProvider.cpp` | creates one `SuVcsEditorDecoration` after eager services start |
| `plugins/ide/{cpp,rust}/perspective` | pre-create Changes, History and the Git console in the bottom folder; Debug perspectives pre-create History |
| `tests/CMakeLists.txt` | test targets, include dirs, `AUTOMOC` and plugin dependencies for the real-plugin tests |

The project view, generic text viewer and diff view stay VCS-free; `SuDiffService` is not used.

### 10.3 Test build setup

`gusu_add_test` links only `gusucore`. The VCS tests need the same extras the existing
plugin/source-compiling tests use:

- parser/discovery/service tests that compile `plugins/vcs/vcsservice/*.cpp` add those sources
  to the target, add the provider include directory, and set `AUTOMOC ON`;
- tests that load the real plugins (`gusu_vcs_plugin_test`, the editor decoration test) link
  `gusuplugincontracts`, load through `TestPluginPaths.h` (which searches the `gusucommon`,
  `gusucpp` and `gusurust` buckets next to `GUSU_PLUGIN_DIR`), and `add_dependencies` on the
  service, view, editor and perspective plugin targets they load;
- service/discovery tests isolate Git configuration with
  `GIT_CONFIG_GLOBAL=<temp>/gitconfig`, `GIT_CONFIG_SYSTEM=/dev/null` and local
  `user.name`/`user.email`/`commit.gpgsign=false`, so the machine's gitconfig cannot change a
  test result;
- the local-submodule fixture passes `-c protocol.file.allow=always` to `git submodule add` on
  modern Git;
- Git-dependent tests return 77 when `git` is unavailable and set
  `SKIP_RETURN_CODE 77` (the existing clangd convention), so a Git-less machine still gets a
  green ctest run with documented skips.

## 11. Test coverage

| Area | Tests |
|---|---|
| Vocabulary and parser | `gusu_vcs_status_parser_test`: branch headers, `1`/`2`/`u`/`?`/`!` records, rename original path, submodule, non-ASCII/space paths, `MM`/`AM`/`RM`/`MD` summaries, empty output, cap/truncation and malformed records. No Git process. |
| Git command and discovery | `gusu_vcs_git_command_test`: normal command, stderr/exit code, base environment, stdout cap, missing executable, timeout, cancellation and refused second start. `gusu_vcs_discovery_test` with temporary repositories: project == repo, project below repo, two projects in one repo, two repos, nested repo, local submodule, no repo, missing Git, duplicate seeds and cancellation. |
| Service and provider | `gusu_vcs_service_test`: initial discovery, modified/untracked/staged files, watcher-driven refresh, editor Saved topic, request coalescing, no-op suppression/revision, failed status retaining the last good files, `statusForPath` innermost repo and project close removing repositories. |
| Project decoration | `gusu_vcs_project_decoration_test`: file rows, rename/delete/untracked mapping, directory/project aggregation, lazy directories, branch/ahead/behind display and `EditRole`, nested-repo precedence, removal, directory-change refresh and no-service behaviour. |
| Editor decoration | `gusu_vcs_editor_decoration_test`: badges `[M]`/`[!]`/`[U]`, tooltip, status label, status update, Saved refresh, file move/Save As re-application, owner composition and no-service behaviour. |
| Changes view | `gusu_vcs_changes_model_test` and `gusu_vcs_changes_view_test`: grouping, dual-area files, conflicts, rename originals, error/truncated states, in-place updates, filtering, activation, empty/error states and action enablement. |
| Operations | `gusu_vcs_content_test`, `gusu_vcs_diff_view_test`, `gusu_vcs_commit_dialog_test`, `gusu_vcs_operations_test` and `gusu_vcs_repository_ui_test`: content reads, diff pairing, staging, commit/amend, conflict resolution, hunk staging, history, blame, cherry-pick/revert, tags, stash, branches, merge/rebase, remote operations and dialogs. |
| History view | `gusu_vcs_history_view_test`: commit/ref data, commit tooltip, files, diff sides, paging, repository mode, export, persistence, stale answers and absence handling. |
| End-to-end and optional service | `gusu_vcs_plugin_test`, `gusu_vcs_e2e_test` and `gusu_vcs_absence_test`: real service/view/editor plugins, multi-repository and nested layouts, refresh paths, command surfaces and clean degradation without the service. |

## 12. Behavior matrix

| Scenario | Expected |
|---|---|
| Project root is repo root, one modified file | Project dot, editor `[M]`, Changes row under Changes |
| Staged + unstaged same file (`MM`) | Two Changes rows (Staged and Changes); tree one dot; editor tooltip lists both |
| Untracked directory | One `[U]` directory row in Changes; the Project row for that directory is decorated; no per-file explosion |
| Rename staged | `[R]` row with original path in tooltip; tree new path decorated |
| Deleted file | Changes `[D]` row; activation reports that the file no longer exists |
| Conflict | `[!]` row in Merge Conflicts; tree `Conflicted` color |
| Project inside a repository above it | Repository root is the outer root; project files decorated; Changes groups the whole repo |
| Two projects, two repositories | Two repo groups; closing one keeps the other; no cross-clearing |
| Nested repository / initialized submodule | Separate repo group; inner status wins in the tree; outer untracked dir suppressed; one nested level only |
| No repository | No tree decorations; Changes "No repositories" |
| `git` missing | IDE starts; service Ready; Changes shows `lastError()`; no crash |
| Save an open file | Refresh arrives without manual action; tab/Changes update |
| External `git add` | Index watcher refreshes; staged row appears |
| External content edit of an existing file | No directory event; update appears on app activation or Refresh (known limit) |
| Clean repository | No repo row; "No changes" |
| Truncated/large status | Partial rows + warning; no hang |

## 12.1 Limits

- **Whole repository.** A project inside a monorepo sees the repository's whole status;
  there is no project-scoped filter.
- **Untracked directories are one row.** `--untracked-files=normal` keeps status fast and
  reports an untracked directory as one entry; an untracked directory is staged as one unit,
  not file by file.
- **Content-only external edits are not watched.** A file whose bytes change without a
  directory/index/ref event is picked up on application activation or an explicit Refresh. An
  open `SuDocument` notices the reload but publishes no VCS-relevant topic.
- **One nested level.** Discovery finds nested repositories/submodules one level below a
  project; deeper nesting is outside the scan.
- **Paths are cleaned, not canonical.** A symlinked project root can produce a prefix mismatch;
  case-insensitive filesystems rely on the service's cleaned paths.
- **Per-line staging** is not supported; staging operates on a whole file or a diff hunk.

## 13. Comparison and whole-file staging

The comparison API reads two revisions of a path and supports whole-file stage/unstage.
Commit, hunk staging, conflict diffs and history have their own sections.

### 13.1 Service contract

`core/contracts/SuVcsTypes.h` provides the provider-neutral comparison vocabulary:

- `SuVcsRevision { Head, Index, WorkTree, Base, Ours, Theirs, Commit, Empty }` — one stored
  version of a path;
- `SuVcsContentLimits` — `MaxBytes` (8 MiB) and `MaxLines` (200 000) per side, deliberately
  equal to `SuDiffModel::MaxBytesPerSide`/`MaxLinesPerSide` so the provider and the editor
  refuse the same inputs without either layer including the other;
- `SuVcsContentRequest { root, path, revision, revisionId }` — absolute paths, the provider
  converts to the repository-relative form its backend needs; `revisionId` names the commit
  when `revision` is `Commit`;
- `SuVcsFileContent { id, root, path, revision, revisionId, exists, binary, tooLarge, error,
  text }` — one side. A missing revision side is a normal state (`exists=false`, empty error):
  a new file has no HEAD side, a deleted file has no working-tree side. `text` is decoded with
  the project path encoding rule (BOM first, then the project encoding/workspace fallback) and
  CRLF normalized to LF; a NUL byte marks the side binary unless its BOM or fallback declares
  UTF-16/UTF-32;
- `SuVcsOperationKind { Stage, Unstage, Revert }` and `SuVcsOperationResult { id, kind, root,
  paths, success, canceled, error }`.

`core/vcs/SuVcsService.h` provides `requestFileContent()`, `requestStage()`,
`requestUnstage()` and the `fileContentReady()` / `operationFinished()` signals. Requests are
asynchronous and carry a service-assigned id; a malformed request is answered asynchronously
with `error`, so there is exactly one completion path and the GUI never blocks on Git.

### 13.2 Git provider

`plugins/vcs/vcsservice/SuVcsServiceImpl`:

- HEAD and Index sides run `git show HEAD:<rel>` / `git show :<rel>` through `SuGitCommand`;
  the working-tree side is read from disk. Missing objects are recognised from Git's
  "does not exist" / "exists on disk, but not in" / "invalid object name" messages and become
  `exists=false`; an unborn HEAD is short-circuited to an empty side. Output is capped one byte
  over `MaxBytes` so truncation is distinguishable from an exactly-at-cap file, then checked
  for a NUL byte (binary) and for the line cap.
- Stage runs `git add -A -- <paths>`; unstage runs `git reset -q -- <paths>`, or
  `git rm --cached -q -r -f -- <paths>` when the repository has no HEAD yet. Both accept files,
  deletions and untracked directories.
- A successful operation marks the repository dirty and goes through the existing coalesced
  refresh path; the status snapshot moves the file between the Changes groups.
- Read jobs and operation jobs are tracked separately from the per-repository status job,
  cancelled on `stop()`, and stale content answers are ignored by the consumer through the id.

### 13.3 SuVcsDiffView

`core/vcs/SuVcsDiffView : SuDiffView` owns its `SuDiffModel` and only uses the base class's
`populateToolBar()` / `extendContextMenu()` / `updateScenarioState()` hooks; rendering, hunk
navigation, unified layout and unchanged-context folding stay in `core/editor`.

- The target is two `Side { path, revision }` pairs: an unstaged change is Index vs WorkTree, a
  staged change is HEAD vs Index, so arbitrary revision comparison reuses the view.
- Labels are `Index · src/main.cpp`, `Working Tree · src/main.cpp`, …; a rename shows the
  original path on the left.
- Stage/Unstage act on the whole file (both paths when they differ, which is the rename case)
  and are enabled from the live status: Stage only for a WorkTree right side with an unstaged
  change, Unstage only for an Index right side with a staged change, neither for a conflict.
  Open File opens the working-tree path when it still exists.
- A binary, oversized, failed or both-missing read becomes a scenario message through
  `SuDiffView::setScenarioMessage()`; the next good read returns to the panes.
- `repositoryStatusChanged()` for the target repository re-reads both sides, so a save or a
  stage from the panel updates an open diff. Answers for a replaced target are ignored.
- Syntax colours come from the editor plugin that owns each path: `SuVcsDiffView` carries an
  injected highlight function (resolved through `SuFileTypeRegistry` +
  `SuSyntaxHighlightProvider`), asks it once per side after a successful read, and hands the
  role spans to `SuDiffView::setSourceHighlights()`. The diff design's §14 explains why the
  spans are computed on the source snapshots (not on the aligned display documents) and how
  they are mapped onto side-by-side/unified/collapsed rows.

`core/contracts/SuVcsViewTypes.h` defines `DiffView = "gusu.SuVcsDiffView"`; the
`plugins/vcs/diffview` plugin (`gsvcsdiffview`) creates instances from the five saved arguments
(root, both paths, both revisions), so a restored session asks the service again instead of
restoring stale text. The view is multi-instance and the Changes creator reuses an already open
comparison of the same target.

### 13.4 Changes panel

`SuVcsChangesView` provides `fileActivated()` (double-click/Enter opens the file),
`diffRequested()`, `stageRequested()` and `unstageRequested()`. The toolbar and the
context menu carry Open Diff / Stage / Unstage; the actions follow the selection (one file row
for Open Diff, multi-row batch for the operations, disabled for groups and note rows, Open Diff
disabled for an untracked directory). `SuVcsChangesRoles::IsDirectoryRole` lets the view
tell an untracked directory row from a file row without touching the file system.

`gsvcschangesview`'s creator maps a row to the revisions above and opens/reveals the diff view;
a conflict row maps to Ours vs Theirs (§15). A failed operation started from the panel is
reported as a warning notification.

Stage All is the repository-level `git add .` equivalent: it resolves one repository the same
way Commit does (the selection's repository when there is one,
otherwise the only repository with unstaged rows) and sends every row of its Changes group as one
batch through `stageRequested()`. It is enabled only while that repository has unstaged rows.
Conflicted rows live in the Merge Conflicts group and are never included, so the action cannot
mark a conflict resolved by accident. The provider needs no additional command: the batch is
`git add -A -- <every unstaged path>` (untracked directories included). A row whose own unstaged
kind is Renamed or Copied also sends its old path so the move is staged as one change; a file
whose rename is already staged sends only its current path, because the old path no longer
exists in the index or worktree. A truncated status only stages the rows the panel knows about,
which is the same reach as a manual multi-row Stage.

## 14. Commit

Commit writes the index of one repository. It is deliberately staged-only: the Changes panel
stages first, the commit writes exactly what is in the index, and nothing is added implicitly.

### 14.1 Service contract

`core/contracts/SuVcsTypes.h` provides `SuVcsCommitRequest { root, message, amend }` and
`SuVcsCommitResult { id, root, message, amend, success, canceled, error }`. `SuVcsService` provides
`requestCommit()` and the `commitFinished()` signal; like every other request it is asynchronous,
carries a service-assigned id, and answers a malformed request (unknown root, whitespace-only
message) through the same completion signal. `message` is the user's text; the provider trims it
for the emptiness check and otherwise passes it through untouched (a blank line between subject
and body survives).

### 14.2 Git provider

`SuVcsServiceImpl` runs `git commit -q -m <message>` through `SuGitCommand` in the repository
root. The message is one argv element, not a shell string, so multi-line and non-ASCII messages
work. The command runs hooks and respects the user's signing configuration; it has a 60 s timeout
and is canceled with the other requests on `stop()`. A successful commit marks the repository
dirty and uses the normal coalesced refresh, so the Changes panel, the tab decorations and the
branch line update themselves. A failure reports stderr, or the last non-empty stdout line when
Git prints the refusal there ("no changes added to commit", ...).

In normal mode the commit does not run when the index is empty; Git refuses it and the result carries that
text. The Changes panel pre-checks the staged count, so the dialog is not even opened in that
case.

### 14.3 Commit dialog

`core/vcs/SuVcsCommitDialog` (exported with the other view classes) shows the repository name,
its path and the number of staged files, and collects a multi-line message in a
`QPlainTextEdit`. In normal mode Commit is disabled while the trimmed message is empty or there
is nothing staged; Ctrl+Enter (both Return and Enter) commits. The dialog only collects input: the creator
reads `message()` after `Accepted` and sends it to the service.

### 14.4 Changes panel

`SuVcsChangesView` provides a Commit... action in the toolbar and the context menu (codicon
`git-commit`) and a `commitRequested(repositoryRoot)` signal. The action is enabled only when
one repository has staged rows in the shared model:

- a selection resolves the repository; a selection in a repository without staged rows disables
  the action even when another repository has staged changes;
- without a selection, Commit is enabled when exactly one repository has staged changes; with
  several staged repositories it stays disabled until the user selects one (commit is per
  repository).

`gsvcschangesview`'s creator counts the staged files, opens the dialog for that repository, and
forwards the trimmed message. A failed commit started from the panel becomes a warning
notification; the model refresh is the same path as stage/unstage.

### 14.5 Limitations

The commit dialog has no sign-off, no commit template, no per-file checkboxes and no staging
action.

## 15. Conflicted merge-stage diffs

A conflicted path has no single "index version": it carries three index stages. The content
API exposes those stages, and Open Diff uses them.

### 15.1 Service contract

`SuVcsRevision` includes `Base`, `Ours` and `Theirs`, selecting index stages 1, 2 and 3 of a
conflicted path. They are ordinary content requests: a stage that does not exist (a
modify/delete conflict has no "theirs" blob, for example) comes back as `exists=false` with
empty text, exactly like a deleted working-tree side. `Head`, `Index` and `WorkTree` retain
their meaning; stage 0 remains `Index`.

### 15.2 Git provider

The read command selects `:1:<path>`, `:2:<path>` or `:3:<path>`; the missing-stage diagnostic
("path 'x' is in the index, but not at stage N") is recognised together with the existing
missing-object messages, so it is not reported as an error.

### 15.3 View and Changes panel

`SuVcsDiffView` labels the sides `Base`, `Ours` and `Theirs`, and `suggestedTitle()` names an
Ours/Theirs comparison `<file> (Conflict)`. Stage and Unstage stay disabled for that target:
staging a conflict is `git add` (marking it resolved), which the conflict-resolution flow owns
(§16), and the right side is not the worktree or the index. Open File still opens the
conflicted file.

The Changes creator maps a `Conflict` row to left `Ours` / right `Theirs` at the row's path.
The worktree (with conflict markers) is what Open File shows; the comparison answers "what are
the two sides that have to be reconciled". The existing reuse rule applies, so asking again
reuses an open Ours/Theirs comparison.

The Commit... action refuses before opening the dialog while the repository has any
unmerged file: Git would reject the commit anyway, and the warning tells the user why instead of
showing a raw `git commit` error.

## 16. Whole-file conflict resolution

Whole-file conflict resolution settles a conflicted path without leaving the IDE.

### 16.1 Contract

`SuVcsConflictResolution` has three values: `Ours` (index stage 2), `Theirs` (stage 3) and
`MarkResolved` (keep the working-tree content, typically after removing the markers by hand).
`SuVcsService::requestResolveConflicts(root, paths, resolution)` returns a request id and
answers with `resolutionFinished(SuVcsResolutionResult)`. Taking a side is accepted for exactly
one path; `MarkResolved` accepts a batch.

### 16.2 Git provider

Every request starts by inspecting the index with `git ls-files -u -z -- <paths>`. This is the
authority on whether a path is still unmerged, so a stale panel row cannot rewrite a normal
file, and the stage set tells the provider what to do:

- `MarkResolved`: `git add -A -- <paths>` (stages edits and deletions alike).
- `Ours`/`Theirs` when the stage exists: `git checkout --ours/--theirs -- <path>`, then
  `git add -A -- <path>`.
- `Ours`/`Theirs` when the stage does not exist (a modify/delete conflict): `git rm -q -f -- <path>`
  — taking the deleted side means the resolution deletes the file.

Success marks the repository dirty and schedules the normal coalesced refresh; the path leaves
the Merge Conflicts group once the status arrives. Failures carry Git's stderr, and the path
mapping follows the same containment rules as stage/unstage.

### 16.3 UI

- `SuVcsDiffView` shows **Accept Ours**, **Accept Theirs** and **Mark Resolved** only for an
  Ours/Theirs comparison. They are disabled while a request runs. On success the comparison is
  replaced by "The conflict has been resolved.": the stages no longer exist, so re-reading would
  only show two empty sides; the user closes the tab or opens the file.
- The Changes panel provides **Mark Resolved** (codicon `check`) in the toolbar and context menu; it
  is enabled while at least one selected row is a conflict and reports the rows grouped by
  repository. This is the path for conflicts resolved in the editor: remove the markers, save,
  Mark Resolved.
- Both surfaces go through the creator, which tracks pending resolutions and turns a failure
  into a warning notification. Stage/Unstage remain unavailable on conflicts; a normal commit
  is still refused until the conflicts are gone (§15.3).

### 16.4 Limitations

There is no per-hunk conflict resolution, three-pane merge editor, "accept both"/reorder
operation or automatic resolution strategy.

## 17. Hunk staging

Whole-file Stage/Unstage move an entire path; hunk staging moves one hunk of a comparison into
or out of the index.

### 17.1 Contract

`SuVcsHunkOperation` is `Stage` or `Unstage`. `SuVcsHunkRequest` carries the repository root,
the absolute path, one unified-diff hunk as `QByteArray` and the operation;
`SuVcsService::requestApplyHunk()` answers with `hunkFinished(SuVcsHunkResult)`.

The patch is built by the view, not the provider: the view owns the comparison rows, so it is
the only place that knows the old/new line ranges and texts. The provider receives a complete
`---`/`+++` patch and does not parse it.

### 17.2 Patch construction

For the hunk selected by F7/Shift+F7, the VCS diff view emits:

- a `diff --git a/<rel> b/<rel>` header, `/dev/null` and the matching new/deleted-file mode line
  when one side does not exist;
- one `@@ -oldStart,oldCount +newStart,newCount @@` section whose ranges come from the model rows
  (the first non-negative line of each side, and the count of rows carrying a line);
- ` ` context rows from the left text, `-` for removed/changed left lines and `+` for
  added/changed right lines.

The VCS diff uses the exact options (no whitespace folding), so a context row's two texts are
identical. The hunk actions are only offered for same-path, non-conflict comparisons: index vs
working tree for Stage, HEAD vs index for Unstage.

A hunk is selected by putting the caret anywhere inside it (click a change) or with
F7/Shift+F7. The status line starts as `Hunk 0/N · … · click a change or press F7`; once the
caret enters a hunk, its number and the actions follow, and moving the caret out of every hunk
clears the selection again. F7 remains the keyboard path and is also shown in the status text.

### 17.3 Application

The provider checks the root, the path containment and the patch size, writes the patch to a
`QTemporaryFile`, and runs `git apply --cached [--reverse] --unidiff-zero --whitespace=nowarn`.
`--unidiff-zero` is needed for a one-line file whose hunk has no context row. The temporary file
is removed on completion and on shutdown. Success marks the repository dirty and schedules the
normal refresh; the view re-reads its comparison after every outcome (a failed apply may still
have changed part of the index).

### 17.4 Limitations

- One hunk per action, selected by clicking a change or with F7/Shift+F7; there are no per-hunk
  gutter buttons or line-range selection.
- A file without a trailing newline, or a comparison with whitespace-folding options, is not
  patched; `git apply` reports the failure and the index is left alone (the view re-reads).
- The line numbers come from the content the view last read; if the index changed underneath,
  the apply fails with Git's message instead of guessing.

## 18. Editor change bars and the Vcs menu

Editor change bars and the Vcs menu are presentation surfaces over the service.

### 18.1 Line change bars

The editor layer provides an owner-keyed gutter projection, independent of VCS:

- `SuTextViewer`/`SuPlainTextViewer` accept `SuLineChangeBar { block, color, deletion }` through
  `setLineChangeBars(owner, bars)` / `lineChangeBars(owner)` / `clearLineChangeBars(owner)`.
  Added and modified lines paint a 3 px bar on the right edge of the number column; `deletion`
  paints a small caret instead, anchoring a removed line at the boundary where it was. The
  viewer only paints; the owner supplies the colors.
- `SuEditor` exposes the same owner-keyed setter/clearer (a no-op by default); `SuTextEditor`
  delegates to its viewer and emits `textChanged()` for typing, undo, reload and formatter
  rewrites.
- `SuVcsEditorDecoration` is the VCS adapter. For every open editor it resolves the innermost
  repository, asks the service for the HEAD side, and diffs HEAD against the editor's current
  text with `SuDiffEngine`. Changed rows become modified bars, added rows added bars and removed
  runs a deletion caret at the preceding line. An untracked/added file (HEAD missing and the
  status says so) marks every line as added; an ignored file (HEAD missing, no tracked status)
  stays unmarked. Requests are debounced (350 ms), stale answers are dropped by an
  editor-generation counter, text is capped at 4 MiB, and the bars clear when the path leaves
  the repository or the status disappears.
- The colors are the shared VCS accents (`New`, `Modified`, `Deleted`), so the gutter, the tab
  and the Changes rows agree.

### 18.2 Vcs menu

`SuWindow` provides a window-level **Vcs** menu (between Navigate/Run and Window) with **Show Changes**
(`gusu/Vcs/showChanges`, `SuVcsActionIds`). The command reveals the Changes panel of the
current perspective with `QcwWindow::revealViewOfType()`; when the perspective has no Changes
view it posts an information notification instead of failing silently.

### 18.3 Limitations

There is no scrollbar/overview rail for the bars and no per-line staging.

## 19. File-level VCS commands

The Changes panel owns the repository view; the same file-level operations are also available
from a file in the editor or the project tree.

### 19.1 Controller

`SuVcsCommandController` (core/vcs) resolves one absolute path to `{inRepository, hasStatus,
status, repositoryRoot}` (status first; otherwise the innermost repository that contains the
path) and provides:

- `canDiff/canStage/canUnstage/canRevert/canLog/canAnnotate` for enablement;
- `diff()`: the revision pair follows the status — conflict = Ours/Theirs, unstaged =
  Index/WorkTree, staged = HEAD/Index; the rename original path is used when the status says so.
  The window/tab part is the shared `SuVcsDiffOpener`, also used by the Changes panel, so the
  same comparison is reused instead of stacking tabs;
- `stage()/unstage()`: the whole-file requests;
- `revert()`: a modal confirmation, then `requestRevert` (`git restore --source=HEAD --staged
  --worktree -- <path>`), which discards both index and working-tree changes. Untracked and
  newly added files have no HEAD side and are not offered.

Failures become warning notifications; success relies on the normal status refresh.

### 19.2 Surfaces

- **Vcs menu** in the window: Show Changes, then Diff File / Log File / Annotate File / Stage
  File / Unstage File / Revert File... (`SuVcsActionIds`), followed by the repository commands
  described in §25.4, §27.3, §29.2, §31.2 and §32.2. The target is the current editor's file,
  the selected ProjectView file, or the file shown by a current VCS diff or History view; the
  command actions refresh on view activation and VCS status changes. Command ids are
  registered, so other surfaces or shortcuts can address the same handlers.
- **Editor context menu**: `SuEditor` provides a generic `contextMenuAboutToShow(QMenu*, path)`
  signal, emitted by `SuTextEditor` after it builds the menu. The window appends a **Git**
  submenu with the six actions (Diff, Log, Annotate, Stage, Unstage, Revert) for that editor's
  path.
- **Changes panel**: Revert... is the same operation for the selected rows (§21).
- **ProjectView context menu**: `SuProjectView` provides `currentPath()/currentIsFile()` and a
  generic `contextMenuAboutToShow(QMenu*, path, isFile)` signal. The window appends **Git**
  and **Git Repository** submenus whose actions read the current row and update their
  enablement when the submenu opens. The file actions are disabled for directories and clean
  files; the repository actions work on a file or directory row (§27.3).
- The views stay VCS-free: they only expose path/context hooks; the window wires the VCS
  controller into them.

### 19.3 Limitations

Commit, conflict-resolution and hunk actions are offered only in the Changes panel and the
diff view; the file-level Vcs menu and context menus do not carry them.

## 20. File history

**Log** opens the commit history of one file in the History view (§24).

### 20.1 Contract

`SuVcsLogRequest { root, path, maxEntries, offset }` asks for at most `maxEntries` commits
starting at `offset`; an empty `path` asks for repository-wide history. `SuVcsCommitEntry`
carries the full/short hash, author name/email/date, committer name/email/date, parents, refs,
subject and body. `SuVcsService::requestLog()` answers asynchronously with
`logReady(SuVcsLogResult)`, which has the entries (newest first), the echoed `offset`, `hasMore`
and the usual success/canceled/error fields.

### 20.2 Git provider

`git log [--follow] [-n <max+1>] [--skip <offset>] --format=%H%x1f%h%x1f%an%x1f%ae%x1f%aI%x1f%cn%x1f%ce%x1f%cI%x1f%P%x1f%D%x1f%s%x1f%b%x00 [-- <path>]`
runs in the repository root. File history passes `--follow` and the path filter; repository-wide
history (empty `path`) omits both. `--follow` keeps history across renames; the unit separator
keeps every field addressable and the NUL record separator survives a multi-line body. The
provider asks for one extra entry to set `hasMore` and trims to the requested cap (1..1000);
`offset` is passed as `--skip`. The output cap is 16 MiB; a truncated history is reported as an
error, not parsed partially. An untracked file answers successfully with no entries; a
repository-wide history on an unborn branch answers empty. An unknown repository or a path
outside it is refused. The command has a 30 s timeout and is canceled with the other requests
on stop().

### 20.3 UI

The command is `gusu/Vcs/logFile` (`SuVcsActionIds::LogFile`). It appears in the Vcs menu and in
the editor/ProjectView Git submenus between Diff and Annotate; it is enabled for any file inside
a repository (an empty history is a valid answer). The controller resolves the repository root
from the file's status or the innermost repository and opens or retargets the per-window History
view through `SuVcsHistoryOpener`.

## 21. Revert from the Changes panel

The Changes panel offers the same Revert operation as the file-level Vcs menu and context menus.

- `SuVcsChangesView` provides **Revert...** and **Revert All...** (toolbar and
  context menu, codicon `discard`) with `revertRequested` and
  `revertAllRequested`. **Revert...** handles the selected rows (multi-select
  included), grouped by repository; **Revert All...** takes every tracked change
  of one repository. Both are enabled only while the target has a tracked file
  with changes: directories, Merge Conflicts rows, untracked files and staged
  additions are excluded because Git cannot restore them from HEAD.
- The Revert All target follows the Stage All/Commit rule: the selection's
  repository when there is one, otherwise the only repository with revertable
  changes; with several such repositories the user selects one first.
- The creator re-checks each path against the live status (skipping new,
  conflicted and clean files), adds the old path of a staged/working-tree rename
  so the restore covers both sides, then shows one confirmation per repository
  with the file names (ten at most, then "and N more"). A selection with nothing
  revertable produces an information notification instead of a dialog, and the
  operation uses the same pending-operation/failure path as stage and unstage.
- The actual restore is the shared `requestRevert` (`git restore --source=HEAD
  --staged --worktree`); it discards both the staged and working-tree changes.

## 22. Annotate

Annotate shows the commit that last touched each line in the editor's left margin.

### 22.1 Contract and provider

`SuVcsBlameRequest { root, path }` is answered by `requestBlame()` through
`blameReady(SuVcsBlameResult)`. `SuVcsBlameLine` carries the line number (1-based), commit id and
short id, author name/email, author date and summary. The provider runs
`git blame --line-porcelain -- <path>` in the repository root (60 s timeout, 16 MiB output,
200 000-line cap) and parses the porcelain records: the header's final line number, the
`author`/`author-mail`/`author-time`/`summary` metadata and the tab-prefixed content line that
terminates each record. `--line-porcelain` repeats the metadata, so records are parsed
independently. Uncommitted lines keep the all-zero commit id and are shown as "Uncommitted".
Untracked and out-of-repository paths are refused; the command is canceled on stop().

### 22.2 Editor annotation column

The viewer provides an owner-keyed inline annotation projection:

- `SuTextViewer::setInlineAnnotations(owner, QHash<int, SuInlineAnnotation>)` /
  `clearInlineAnnotations(owner)` / `inlineAnnotations(owner)` (0-based block keys).
- `SuPlainTextEdit` paints the merged annotations in a content-sized column to the left of the
  severity column. The width is measured from the longest annotation text, clamped to 260-560 px;
  text uses the fixed-pitch editor font so the ``hash | author | date`` fields line up. Hovering
  the column shows the owner's tooltip. The column appears only while an owner has annotations;
  it widens the gutter and shifts the severity/line-number/fold columns and their hit testing,
  and disappears again on clear.
- `SuEditor`/`SuTextEditor` forward the same owner-keyed calls, so a VCS adapter does not know
  which viewer renders the editor.

`SuVcsCommandController::annotate()` requires an existing tracked file in a repository, opens (or
activates) the file's editor through `SuEditorService`, requests blame and applies one
`SuInlineAnnotation` per line under owner `vcs`: `short-hash author date`, with the full commit,
author, date and summary in the tooltip. Errors are shown in a warning box; the annotations stay
until the editor is closed or another annotate/reload replaces them.

### 22.3 Editor menu plumbing

`SuTextEditor::createContextMenu()` builds the menu and then emits
`contextMenuAboutToShow(menu, path)`; `showContextMenu()` uses it, so the Git submenu reaches
real editors.

### 22.4 Command surface

`SuVcsActionIds::AnnotateFile` (`gusu/Vcs/annotateFile`, codicon `note`) is in the Vcs menu and
the editor/ProjectView Git submenus between Log and Stage. It is enabled for tracked files inside
a repository and opens the editor if necessary.

While an editor has annotations, its context menu provides top-level **Hide Annotations**
(codicon `close`) and **Show Annotating Commit in History** entries, after the Git submenu and a
separator. They are added only when `editor->inlineAnnotations("vcs")` is non-empty, so they stay
visible without opening the Git submenu; the Git submenu itself keeps its six actions.
Triggering Hide Annotations clears the `vcs` owner, which removes the column and restores the
gutter width. No command id is involved because the action is a per-editor view state.

### 22.5 Limitations

Blame options (`-M`/`-C`, ignore-revs) and paging for very large files are not supported.

## 23. Deployments without the VCS service

The VCS module is optional at runtime: every consumer resolves `SuServices::get<SuVcsService>()`
and treats null as "VCS is not installed".

- `SuVcsProjectDecoration`, created unconditionally by each ProjectView creator, returns early
  when the service is absent and stays inert; the project model keeps its rows without VCS
  status or branch.
- `SuVcsEditorDecoration` belongs to the editor service provider; without the VCS service there are no
  VCS tab badges, status colours or line change bars, and the editors are otherwise unchanged.
- `SuWindow::ensureVcsCommands()` leaves its controller null; every file command evaluates
  false and stays disabled, and `attachVcsContextMenus()` returns before injecting any Git
  submenu. `SuTextEditor::createContextMenu()` keeps working and simply has no VCS entries.
- `SuVcsChangesViewCreator::ensureModel()` leaves the service null (it retries on the next view
  creation); the panel reports "Version control is not available." and `Vcs &gt; Show Changes`
  still reveals it.
- If the Changes view plugin is absent as well, the main perspectives' `getOrCreateView()`
  returns an empty pair and skips the tab; `Show Changes` posts the "not available in this
  perspective" notification instead.
- A restored `SuVcsDiffView` without the service shows "Version control is not available." and
  disables its actions rather than reading.

## 24. History view

The History view is a docked view in the shape of the reference IDE's History view: one per window,
pre-created in the main perspectives' bottom folder, retargeted by `Vcs > Log File`.

### 24.1 Layout and plugin boundary

`SuVcsHistoryView` (view type `gusu.SuVcsHistoryView`, plugin `gsvcshistoryview`,
`singleInstancePerWindow() = true`) is a vertical splitter:

- **commits** — a six-column table (Id, Message, Author, Authored Date, Committer, Committed
  Date), newest first. The Id column is painted by a small delegate: a commit icon, the short
  hash in the link colour and one pill-shaped label per ref. `%D` is normalised first:
  `HEAD -> main` becomes `HEAD` plus `main`, `tag: v1` loses its prefix, duplicates are dropped
  and `HEAD` is moved last. The row still stores the short hash as its text, so
  sorting/accessibility do not depend on the delegate. The Id cell's tooltip is the
  complete commit text (full hash, author and committer names/emails/dates to the second,
  parents, branches/tags, subject and body), rendered in the same fixed-pitch font as the diff
  viewers so the label alignment survives; **Copy Commit Details** puts the same text (plain,
  not HTML) on the clipboard. There is deliberately no separate details pane: the view's vertical
  space is better spent on the commit table and the diff.
- **files** — the paths the selected commit touched, displayed exactly like a file row in the
  Changes panel: one column, the status letter (A/M/D/R/C/T), two spaces and the path
  (`M  src/main.cpp`), painted with the shared `SuVcsStatusColors` accent for that state (green
  for added, blue for modified, purple for renamed, red for deleted). A rename/copy carries the
  old path in the tooltip.
- **diff** — a nested `SuVcsDiffView` comparing the selected file at the commit against its
  **first parent** (or `Empty` for a root commit / an added file, and `Empty` on the right for a
  deleted file). A rename reads the old path on the left and the new path on the right. The
  nested view is not a tab, so QcwWindow never installs its top-right toolbar; the History view
  hides that orphan toolbar (F7/Shift+F7 still navigate) and only the standalone diff tabs
  opened by the comparison actions show a diff toolbar.
- A header ("File: … [repository]") and a status line ("Loading history…", "N commit(s)",
  "No commits touch this file.", or the error). The toolbar has Refresh, Copy Commit ID, Copy
  Commit Details, Open File (the working-copy version), Load More, Unified Diff and Collapse
  Unchanged; double-clicking a file row also opens it. The embedded diff starts in the one-lane
  unified layout with long unchanged runs collapsed, because the History pane has little
  vertical space; the two toggles change that and are saved with the view
  (`historyUnifiedDiff` / `historyCollapseUnchanged`), not with the app-wide diff preference.
- The commit table and the file list have **separate context menus**, each holding the actions
  that match what its selection means:
  - the commit table's menu holds commit-level actions: Cherry Pick Commit, Revert Commit,
    Create Tag, Copy Commit ID, Copy Commit Details, Load More and Refresh;
  - the file list's menu holds file-level actions: **Compare With Previous Version**, **Compare
    With Working Tree**, Open File, **Open This Version** and Export This Version. A comparison
    is therefore never offered as a commit-wide operation; it always reads the file selected in
    the file list.
  The two comparisons open a standalone `SuVcsDiffView` tab (so unified mode, hunk navigation
  and a large window are available) instead of replacing the inline pane: the previous version is
  the selected commit's first parent (or `Empty` for a root/added file, with `Empty` on the
  right for a deleted file), and the working-tree one is the commit side against
  `SuVcsRevision::WorkTree`. A history comparison is read-only: Stage/Unstage stay disabled on
  both sides. **Open This Version** reads the selected commit's content through the service and
  opens it in a read-only editor tab titled `<short sha>/<basename>` (for example
  `a019560e/vcs-design.md`); the toolbar's Open File still opens the working-copy version.

The view class lives entirely in `plugins/vcs/historyview/`: `SuVcsHistoryView`,
`SuVcsHistoryModel` (commits), `SuVcsCommitFilesModel` (changed files, a `QcwTreeModel`) and the
creator. Core does not include or link the concrete view. The only cross-boundary contract is
`core/vcs/SuVcsHistoryTarget.h`, a pure interface the view implements with `Q_INTERFACES`
(`setTarget`, `refresh`, `revealCommit`, `repositoryRoot`, `path`). `SuVcsHistoryOpener` and
`SuWindow` use `qobject_cast<SuVcsHistoryTarget*>`; no consumer depends on the plugin class.
The transient loading/status state and the widgets/actions are deliberately not public API:
tests and hosts reach them through the stable object names (`historyStatus`, `historyFiles`,
`historyDiff`, `historyRefresh`, …) and `findChild`, so the view exposes no test-only
accessors.
The commit and file models are created by the creator (one per view) and passed to the view
before `setupUi()`. The Files pane tooltip follows the Changes panel: the absolute path, the
change kind name, and the absolute original path for a rename or copy.

Selection is restored across Refresh and across a commit made while the view is open: the
commit id (when it still exists) and the file path are remembered before the new requests.
Stale log, files and diff answers are dropped by request id.

### 24.2 Contract

- `SuVcsCommitEntry` carries `committer`, `committerEmail`, `committerDate`, `parents`, `refs`
  and `body`; `subject` is the first line.
- `SuVcsCommitFilesRequest { root, commitId, baseId }` and `SuVcsCommitFilesResult { id, root,
  commitId, baseId, files, success, canceled, error }`, with `requestCommitFiles()` /
  `commitFilesReady()`. `SuVcsCommitFile { path, originalPath, kind }` reuses the VCS change-kind
  vocabulary. `baseId` is supplied by the caller (the history view takes the first parent), so
  the provider never guesses which side of a merge the user wants; an empty `baseId` asks for
  the root commit's whole tree as additions.
- `SuVcsRevision` includes `Commit` (an arbitrary commit object, named by the request's
  `revisionId`) and `Empty` (a side with no object). `SuVcsContentRequest`/`SuVcsFileContent`
  carry `revisionId`, and `SuVcsDiffView::Side` carries it too. `Empty` is answered locally with an
  empty, non-error content, so an added/root side costs no `git show`.

### 24.3 Git provider

- The log command and its output format are described in §20.2.
- `git diff-tree --no-commit-id --name-status -r -z -M <base> <commit>` (with `--root` and no
  base for a root commit) gives the change set. `-z` output is parsed as status token, then one
  path, or old and new path for R/C; `-M` keeps rename detection. A truncated or failing command
  is an error.
- A `Commit` content read runs `git show <commitId>:<rel>`; the id is shape-checked
  (`4..64` hex characters) and used as one argv element. `Empty` is answered before the
  repository lookup because it has no object to resolve.

### 24.4 Command surface and placement

The C++ and Rust main perspectives pre-create the History view next to Changes in the bottom
folder. The Log command calls `SuVcsHistoryOpener::open()`: it retargets and reveals the
window's existing view, creating one in the shared folder only when the window has no History
view. The controller constructor takes both the diff and history view type ids.
`SuWindow::currentVcsPath()` returns the History view's file while it is current, so the Vcs
menu keeps working after Log revealed the panel.

The comparison actions are view state, not commands: the view emits
`compareRequested(root, left, right)` with its public `CompareSide` struct, and the
`gsvcshistoryview` creator (which knows the window and the diff view type) maps it to
`SuVcsDiffView::Side` and calls `SuVcsDiffOpener::open()`. The opener therefore stays the one
place that creates/reuses diff tabs, and the History view never links or names the diff view
plugin. `SuVcsDiffOpener` accepts an empty path on an `Empty` side, so the previous-version
comparison of a root/added file needs no fake path.

Each widget gets its own menu: the commit table's QcwView context menu with the commit-level
actions, and a separate `QMenu` (a child of the view) on the file list with the file-level
actions. The split is semantic first — a comparison or version read only makes sense for the
file selected in the file list, not for the commit row — and also practical, because
`QcwTableView` and `QcwTreeView` append their own standard entries to whatever menu they are
given. Both menus are exec'd by the widgets and the actions stay owned by the view.

### 24.5 Read-only snapshot editors

Open This Version is more than a menu label; it reuses the editor layer without pretending the
historical file exists:

- `SuDocument::loadSnapshot(path, text, reason)` installs the text under a pseudo path, marks the
  document read-only, does not watch anything and refuses save/Save As/reload. `isSnapshot()` and
  `isMissingOnDisk()` keep the pseudo path from looking like a lost workspace file, so closing the
  tab does not prompt.
- `SuEditor::openSnapshot()` is the editor-level seam; `SuTextEditor` implements it by loading the
  snapshot, setting the viewer read-only, updating the title/status/actions and **not** publishing
  the editor topics (no Link with Editor, no recent file, no VCS status). `SuCppEditor` overrides
  `documentSnapshotOpened()` to install tree-sitter syntax and the fold preview without attaching
  a language service.
- `SuEditorService::openSnapshot(origin, sourcePath, revisionId, revisionLabel, text, reason)`
  creates the editor through the file-type registry with a pseudo path
  `.gusu-history-<revisionId>/<basename>`, titles the tab `<revisionLabel>/<basename>`, keeps a
  `[<revisionLabel>]` badge on the status bar, reuses an existing tab for the same path, activates
  it and deliberately does not emit `fileOpened()`.
- `SuWindow::currentVcsPath()` returns empty for a snapshot editor, so Vcs file commands do not
  target its pseudo path; the VCS editor decoration skips snapshots as well.

Snapshot tabs are deliberately **not restored across a restart**: the editor creators are called
with no arguments and the window as parent during restore, and they drop that tab instead of
materializing an empty Untitled editor. The History view itself also starts without a target, so
the next session does not pretend the historical tab still exists.

### 24.6 Limitations

The view does not provide a commit graph or topology, children-of-commit metadata, history
search or author/date filters, an explicit "compare with a chosen commit" gesture, or
merge-parent selection beyond the first parent.

## 25. Remote operations, merge/rebase and stash

Repository-level actions sit behind the Vcs menu. Fetch/Pull/Push, merge/rebase, continue/skip/
abort, branch, tag and stash operations share one seam: a repository operation that runs Git
outside the index and then refreshes the normal status snapshot.

### 25.1 Contract

`SuVcsService` provides six asynchronous requests with the same shape as the other requests (service
assigned id, queued completion signal, one path per outcome):

- `requestRemote(SuVcsRemoteRequest)` / `remoteFinished(SuVcsRemoteResult)` for
  `SuVcsRemoteOperation::Fetch|Pull|Push`. `output` is Git's own trimmed stdout+stderr, which is
  the only progress/summary text a non-interactive provider can show.
- `requestBranches(SuVcsBranchListRequest)` / `branchesReady(SuVcsBranchListResult)`.
  `SuVcsBranch` carries the short name (the token passed back to Git), full ref, short object id,
  upstream, `current` and `remote`.
- `requestIntegration(SuVcsIntegrationRequest)` / `integrationFinished(SuVcsIntegrationResult)`
  for `SuVcsIntegrationKind::Merge|Rebase` onto one revision. A conflict is **not** a failure:
  `success` is true and `conflicts` says Git left the repository mid-operation.
- `requestMultiStep(SuVcsMultiStepRequest)` / `multiStepFinished(SuVcsMultiStepResult)` for
  `Continue|Skip|Abort` on the operation in progress (`SuVcsOperation`), with the same
  conflict convention.
- `requestStash(SuVcsStashRequest)` / `stashFinished(SuVcsStashResult)` for
  `Push|Pop|Apply|Drop`, with an optional message and `includeUntracked` for Push, and the
  `stash@{N}` index for the other actions.
- `requestStashList(SuVcsStashListRequest)` / `stashListReady(SuVcsStashListResult)`; entries
  carry index, commit id, message and date, newest first.

### 25.2 Git provider

One `RepositoryJob` kind covers all six requests, so they share process setup, the 2 MiB output
cap, cancellation on `stop()` and the debounced status refresh after a successful run.

- Fetch runs `git fetch --prune --progress`; Pull runs `git pull --progress` with the resolved
  pull mode (`ff-only`/`merge`/`rebase`; §35), where `ff-only` is the default; Push runs
  `git -c push.autoSetupRemote=true push --progress` against the configured upstream and
  publishes a branch that has none (§34). Fast-forward-only stays the default so a Pull does not
  silently create a merge commit; a diverged branch reports Git's error and the user can choose
  Merge or Rebase for the project or enable the workspace default in Preferences. There is no
  remote picker; the configured upstream/default remote is used. The shared `SuGitCommand`
  environment already sets `GIT_TERMINAL_PROMPT=0`, so a repository that needs interactive
  credentials fails instead of hanging the UI; the IDE never stores credentials.
- Branches come from
  `git for-each-ref --format=%(refname)%1f%(refname:short)%1f%(objectname:short)%1f%(upstream:short)%1f%(HEAD) refs/heads refs/remotes`.
  `for-each-ref` spells a hex escape `%1f` (no `x`), unlike `git log`; `origin/HEAD` is skipped,
  locals are listed before remote-tracking branches and the current branch is first.
- Merge runs `git merge --no-edit <revision>` with `GIT_MERGE_AUTOEDIT=no`; Rebase runs
  `git rebase <revision>` with `GIT_EDITOR=true`. A failing command is reclassified as a
  conflict only when the repository is in the matching operation state (`MERGE_HEAD`, or a
  `rebase-merge`/`rebase-apply` directory), read through `operationFor()`.
- Multi-step dispatches only for the operation that is actually in progress (None, a different
  operation and a bisect are refused), then runs `git merge --abort`,
  `git rebase --continue|--skip|--abort`, or the cherry-pick/revert equivalents. Continue/Skip
  that fail while the operation is still in progress are conflicts again, not errors.
- Stash runs `git stash push [--include-untracked] [-m <message>] [-- <pathspec>...]`,
  `stash pop|apply|drop stash@{N}`, and
  `git stash list --format=%gd%x1f%H%x1f%gs%x1f%cI%x00` (NUL records keep the multi-word
  reflog subject intact).
- A successful repository operation marks the repository dirty and schedules the normal
  coalesced refresh, so the Changes panel, decorations and the operation state update without a
  second API.
- The revision of Merge/Rebase is refused when empty or when it starts with `-`, so it can never
  become an option; all commands pass arguments as one argv array, never a shell string.

### 25.3 Repository controller and dialogs

`core/vcs/SuVcsRepositoryController` answers the repository-level questions next to the
file-level `SuVcsCommandController`:

- `repositoryRootFor(contextPath)` resolves the innermost known repository containing the
  current file/directory; with no matching context it falls back to the only open repository
  (with several repositories the user selects a file first).
- `canRemote/canIntegrate/canStash` are true for any resolved repository; Pull/Push/Merge/Rebase
  also require no operation in progress; `canContinueRebase/canSkipRebase/canAbortRebase` require
  a rebase and `canAbortMerge` a merge. The enablement reads the cached status snapshot, which
  the window already refreshes on `repositoryStatusChanged`.
- Fetch/Pull/Push and the quick Stash Pop run directly; merge/rebase first request the branch
  list, then open `SuVcsBranchDialog`; every completion is a notification (Git's summary on
  success, its error on failure, and explicit instructions for a conflict). Abort asks for
  confirmation first because it discards conflict-resolution work.
- `core/vcs/SuVcsBranchDialog` is pure (branches are passed in): a filter, local and
  remote-tracking branches, the current branch visible but not selectable, and an accept button
  labelled Merge or Rebase.
- `core/vcs/SuVcsStashDialog` is the stash manager: an optional message plus untracked
  checkbox and Stash Changes on top, the stack newest first, and Pop/Apply/Drop/Refresh for the
  selected entry. It owns its service requests, keeps failures in its status line and refreshes
  the list after every successful operation; pressing Return in the message field stashes.

### 25.4 Command surface

`SuVcsActionIds` defines `gusu/Vcs/fetch`, `pull`, `push`, `mergeBranch`, `rebaseOnto`,
`continueRebase`, `skipRebase`, `abortRebase`, `abortMerge`, `manageStashes` and `stashPop`.
`SuWindow` registers them in the Vcs menu after the file commands, separated into remote,
integrate and stash groups, and resolves their target through `currentVcsContextPath()` (the
current editor/diff/History file, or the ProjectView's current file/directory). The controller
is created lazily with the file controller in `SuWindow::ensureVcsCommands()`, so a deployment
without `gsvcsservice` keeps every repository command disabled like the file commands.

### 25.5 Limitations

There is no remote picker (the configured upstream/default remote is used), no merge options
(no-commit/squash/rebase-merges), no interactive authentication or credential storage, no
per-hunk stash and no `stash pop --index` index restoration. The Changes panel names the
operation in its repository row and status line; it has no dedicated merge/rebase action bar.

## 26. History paging, repository history, persistence and export

The History view supports paging, repository-wide history, saved target/splitter state and
text export without turning the view into a commit graph.

### 26.1 Contract and provider

`SuVcsLogRequest` carries `offset` and allows an empty `path`:

- `offset` skips that many commits; the provider passes `--skip <offset>` to `git log` and asks
  for `maxEntries + 1` to report `hasMore`.
- An empty `path` means the repository-wide history of HEAD. The provider drops `--follow` and
  the `-- <path>` filter, keeps the same `--format` and caps, and returns an empty successful
  answer for an unborn branch (Git would otherwise say the branch has no commits yet).
- `SuVcsLogResult.offset` echoes the request so the view can tell a first page from an append.
  File history uses `--follow`, which needs exactly one path; paging that history works
  because `--skip` composes with `--follow`.

### 26.2 View

`SuVcsHistoryView` supports two targets on the same view:

- **file mode** — per-file history;
- **repository mode** — `setTarget(root, {})`: the header reads
  `Repository: <name>`, the log request has no path, and selecting a commit still reads its
  files and diffs one of them against the selected commit's first parent.

Paging:

- **Load More** is a toolbar action and a context-menu entry. It asks for `offset =
  entries.size()`, appends only ids not already present (a new commit can shift an offset page)
  and keeps the current selection, files and diff untouched.
- The status line says `Showing N commits, more available.` while `hasMore` is set; a failed
  page keeps the rows already on screen and reports the error, and Refresh starts again at
  offset 0.

Persistence (view extra state, restored by the window before the view is shown):

- `historyRoot` / `historyPath` restore the last target. A repository that discovery has not
  listed yet is not an error: the view waits for `repositoriesChanged()` and then asks for the
  log.
- `historyMainSizes` / `historyBottomSizes` restore the commit/diff and diff/files splitters.
  They are applied on the first real show, because a hidden folder has no extent and QSplitter
  would clamp every requested size to its minimum.
- `historyUnifiedDiff` / `historyCollapseUnchanged` restore the embedded diff's presentation.
  Missing keys default to `true` / `true` (unified, collapsed) and remain independent of the
  app-wide diff preference.

Export:

- **Export This Version...** reads the selected file at the selected commit through the normal
  content API and writes it with `QSaveFile`; the suggested name is `<base>-<short-sha>.<suffix>`.
  The save path comes from `QFileDialog::getSaveFileName` by default and from an injectable
  `ExportPathChooser` in tests or a host with its own picker.
- It keeps the content API's limits: text only, 8 MiB / 200 000 lines, binary sides are refused
  with an explanation (exporting raw bytes would need a separate contract). CRLF is normalised
  by the provider, so the exported file uses LF.

### 26.3 Command surface and perspective

`gusu/Vcs/repositoryHistory` (**Repository History**) is a repository command:

- `SuVcsCommandController::repositoryRootFor()` resolves the innermost repository containing the
  current file or directory, falling back to the only open repository; `canRepositoryLog()` is
  the enablement predicate.
- `SuVcsHistoryOpener::openRepository()` is `open()` with an empty path. The opener
  retargets/reveals the per-window singleton, creating it when the window has no History view.
- The Debug perspectives pre-create History next to Problems and Search Results in their
  bottom folder, exactly like the main perspectives; the current tab stays Debug.

### 26.4 Limitations

There is no commit graph/topology, history search or author/date filters, manual "compare two
selected commits", merge-parent selection beyond the first parent, checkout or branch creation
from a history row, full repository compare view, or binary export.

## 27. Branch switching and repository entry points

The IDE covers the daily branch workflow: switch, create, inspect history and integrate. Branch
deletion/rename, upstream configuration and detached-HEAD checkouts stay on the command line.

### 27.1 Contract and provider

`SuVcsBranchSwitchRequest { root, branch, create }` is answered through
`requestBranchSwitch()` / `branchSwitchFinished(SuVcsBranchSwitchResult)`:

- the provider refuses an unknown repository, an empty or option-like branch name, and any
  repository with a merge/rebase/cherry-pick/revert in progress (those operations belong to the
  current branch);
- `create` runs `git checkout -b <branch>` (branch at HEAD), otherwise `git checkout <branch>`;
  `checkout` is used instead of `switch` so older Git versions keep working;
- a successful switch marks the repository dirty and schedules the normal status refresh, which
  updates the ProjectView branch decoration and the Changes panel.

The branch list from `requestBranches()` carries `current`, `remote` and the short name;
the switch UI filters out remote-tracking rows because checking one out would detach HEAD.

### 27.2 Controller and UI

`SuVcsRepositoryController` answers `canSwitchBranch()`/`canCreateBranch()` (resolved repository,
no operation in progress) and runs:

- **Switch Branch...** — lists branches, opens `SuVcsBranchDialog` in `Mode::Switch`, then saves
  every dirty editor under the repository before requesting the checkout. A save failure aborts
  the switch instead of silently mixing buffers from two branches.
- **New Branch...** — asks for a name (`QInputDialog`), refuses a leading `-`, then requests the
  same switch with `create = true`.
- After a successful switch the controller reloads the clean open editors under the repository
  through `SuEditor::reloadDocument()`, and closes tabs whose path the new branch no longer
  carries. Dirty editors were saved before the switch, so no buffer is lost.
- `SuVcsBranchDialog::Mode::Switch` titles the dialog "Switch Branch", labels the button
  "Switch", lists local branches only and keeps the current branch visible but not selectable.

The dialog's integration modes (Merge/Rebase) are separate; `Mode` is a UI concern, so the
service contract does not know it.

### 27.3 Command surface, project tree and multi-repository context

`gusu/Vcs/switchBranch` and `gusu/Vcs/newBranch` are in the Vcs menu and the ProjectView's context
menu:

- ProjectView provides a second submenu **Git Repository** next to the file-oriented **Git**
  menu: Repository History, Amend Last Commit..., Switch Branch..., New Branch..., Fetch/Pull/
  Push, Merge Branch..., Rebase onto Branch..., Continue/Abort Operation, Stashes..., Tags...
  and the Pull Mode submenu. Its enablement is evaluated against the selected file **or
  directory**, so repository actions work on a project/folder row where the file actions are
  disabled.
- `SuWindow` provides `canRepositoryCommandOn()`/`runRepositoryCommandOn()` so the project menu
  can pass its explicit context instead of relying on the current view.
- `SuVcsChangesTarget::currentRepositoryRoot()` (provided by the plugin's `SuVcsChangesView`)
  exposes the repository of its current row; when the Changes panel is the current view, the Vcs
  menu uses it as the repository context. `SuWindow` only knows the interface, not the view
  class. In a multi-repository workspace this makes Fetch/Pull/Push/branch/history actions target
  the panel's repository without going back to the project tree first.

### 27.4 Editor reload seam

`SuEditor::reloadDocument(QString* error)` reads `filePath()` again and replaces the buffer; the
default is a no-op. `SuTextEditor` implements it through `SuDocument::reload()`, refreshes the
breakpoint anchors/status/actions and refuses snapshots. It is generic editor API, not VCS
vocabulary: the branch controller is its consumer.

### 27.5 Limitations

Branch deletion/rename, upstream configuration, checking out remote-tracking branches or commits
(detached HEAD), automatic stashing of non-editor changes (Git's own refusal is shown), and a
repository picker beyond the current file/directory/Changes-row context are not offered.

## 28. Changes panel operation state

A merge/rebase/cherry-pick/revert that stopped on conflicts is named by the panel:

- `ChangesRepoInfo` carries `SuVcsOperation`; the repository row label appends
  ` · Merge in progress` (or Rebase/Cherry-pick/Revert/Bisect) and its tooltip adds
  `Operation: <name> in progress`. The label refresh goes through the in-place row
  update, so expansion/selection survive.
- `SuVcsChangesModel::operationSummary()` collects the distinct operations of the repositories
  on screen and returns `Merge in progress`, `Merge, Rebase in progress`, ... or an
  empty string. It only considers shown repositories: a stopped operation always has conflict
  (or at least change) rows, so this is the same set the user sees.
- The view's status line appends the summary after the change/conflict counts, e.g.
  `2 changes in 1 repository · 2 conflicts · Merge in progress`. The status line remains the
  single text surface; there is deliberately no second operation bar.

The actions stay in their existing surfaces: Accept Ours/Theirs and Mark Resolved on the conflict
rows/diff, Continue/Skip/Abort Rebase and Abort Merge in the Vcs menu, and Commit to finish a
merge. This keeps the panel read-mostly and avoids a mode-specific action strip.

### 28.1 Limitations

There is no dedicated operation banner with inline buttons, per-repository action menus,
conflict hunk counts, or auto-opening of the conflicted file after a merge/rebase.

## 29. Amend and push-after-commit

Amend and push-after-commit extend the commit path without changing the staged-only model.

### 29.1 Contract and provider

`SuVcsCommitRequest` carries `amend` (and `SuVcsCommitResult` echoes it). The provider runs
`git commit -q --amend -m <message>` when it is set, otherwise `git commit -q -m`.
A message-only amend (no staged changes) is valid because Git only rewrites the message; an
empty message is still refused, and an unborn HEAD fails with Git's error. The success path
marks the repository dirty and schedules the normal status refresh, so the History view and
decorations see the new HEAD.

### 29.2 Amend dialog and command

`SuVcsCommitDialog` has an amend mode:

- title **Amend Last Commit**, action button **Amend**, and the zero-staged state explains that
  only the message changes (`Amends HEAD. No staged changes: only the message changes.`);
- Commit/Amend stays disabled only for an empty message (normal mode still requires a staged
  file);
- an optional **Push after commit** checkbox is available in both modes.

`gusu/Vcs/amendCommit` (**Amend Last Commit...**) is a repository command. The controller:

1. requires a known repository, a HEAD and no operation in progress;
2. reads HEAD through `requestLog({root, {}, 1})` (subject + body); the same contract carries a
   merge commit's message as a normal one;
3. opens the dialog with the message pre-filled and the current staged count; an unresolved
   conflict refuses with the same instruction as Commit;
4. sends `requestCommit({root, message, amend = true})` and, when the checkbox is set, starts the
   push through `requestRemote(Push)` after the commit succeeds. The controller reports commit
   and push failures separately.

The Changes panel's Commit... dialog uses the same checkbox; its creator starts the push after
the commit success and reports the remote result. Normal commits and amend share the same
notification path.

### 29.3 Limitations

There is no `--no-edit` amend (keep the message), author/date override, sign-off/trailers,
commit template, or undo/reset of the last commit.

## 30. Diff persistence, annotate refresh/jump, settings and remote guards

### 30.1 Diff presentation persistence

`SuDiffView` remembers the two presentation choices in **workspace QcwSettings**, not per view:
`gusu/diff/layout` (`side-by-side`/`unified`) and `gusu/diff/compact`. `setLayout()` and
`setCompactMode()` write the values; a diff view reads them while building its toolbar and
applies them before the first rebuild. The constructor path assigns the private state directly
(not through the actions), so reading the setting never writes it back. Every diff consumer
(File > Compare, VCS diff, History's standalone comparisons) inherits the choice.

The History view's **embedded** diff is the one exception: it starts unified and collapsed and
keeps its own choice in the History view state (see §24.1/§26.2). It calls the non-persisting
`SuDiffView::setPresentation()` for that, so toggling the History toolbar does not rewrite the
app-wide `gusu/diff/*` settings; the standalone diff tabs opened by the comparison actions still
follow the workspace choice.

### 30.2 Annotate refresh and Show Annotating Commit

- `SuEditor` provides a `saved()` signal (emitted by `saveDocument()` and the Save As/close Save-As
  paths) and `currentBlock()`; `SuTextEditor` implements the latter from the viewer cursor.
- When `SuVcsCommandController` annotates an editor it installs a per-editor save hook: if the
  `vcs` annotations are still visible, a save re-runs `requestBlame()` and replaces the
  annotations (a touched line becomes `Uncommitted`; undoing and saving restores its commit).
  The controller also keeps the block → commit id map from the blame answer.
- The editor's top-level context menu provides **Show Annotating Commit in History** while
  annotations are visible. It resolves the caret block's commit (an uncommitted line reports a
  notification) and opens `SuVcsHistoryOpener::openAtCommit()`, which retargets the per-window
  History view and selects the commit after its log answer. `SuVcsHistoryView::revealCommit()`
  feeds the pending selection through the log request instead of racing it.

### 30.3 VCS preferences, pull strategy, Git executable and auth guidance

`gsvcsservice` registers a small preferences page (**Git**) in the `vcs` group:

- **Pull**: `Fast-forward only` (default), `Merge` or `Rebase`. The provider reads
  the mode for the pull's repository at each pull: the owning project's `vcs/pullMode`, then
  the workspace `gusu/vcs/pullMode` edited by this page, then `ff-only` (§35). Merge uses
  `git pull --progress --no-rebase --no-edit` with `GIT_MERGE_AUTOEDIT=no`/`GIT_EDITOR=true`,
  so a diverged pull can create the expected merge commit without an editor. Rebase uses
  `git pull --progress --rebase` with `GIT_EDITOR=true` and `GIT_SEQUENCE_EDITOR=true`; a
  conflict leaves the normal `rebase-merge`/`rebase-apply` state, so the Continue/Skip/Abort
  Rebase actions apply.
- **Git executable**: `gusu/vcs/gitExecutable`, read at `start()` (a change applies next run;
  the test seam still overrides it).
- The page states that authentication uses the system credential helper/SSH agent and the IDE
  never stores credentials. When a remote command fails with Git's authentication wording
  (authentication failed / permission denied / could not read username / terminal prompts
  disabled / host key verification), the provider appends a hint to run it in a terminal or
  configure the helper. There is no credential dialog.

### 30.4 Remote operation guard

`SuVcsRepositoryController` tracks a busy remote per repository root. Fetch/Pull/Push are
disabled while that root has a remote command running, a repeated request is refused with a
notification, and starting one posts an "X in progress…" notification (the completion replaces
it). Fetch is allowed while a merge/rebase is in progress; Pull/Push still require no operation.

### 30.5 Limitations

There is no per-view (rather than app-wide) diff presentation, no autofetch intervals, no
credential prompt or manager, no cancel control for network commands, and no full Git settings
page for remotes, hooks or diff options.

## 31. Single-commit cherry-pick/revert and lightweight tags

### 31.1 Contract and provider

- `SuVcsCommitAction { CherryPick, Revert }`.
- `SuVcsPickRequest { root, commitId, action }` / `SuVcsPickResult { id, root, commitId,
  action, success, canceled, conflicts, error, output }`.
- `SuVcsTagRequest { root, name, commitId }` / `SuVcsTagResult { id, root, name, commitId,
  success, canceled, error }`.

`requestPick()` runs `git cherry-pick <id>` or `git revert --no-edit <id>` with
`GIT_EDITOR=true`/`GIT_MERGE_AUTOEDIT=no`. It refuses an unknown repository, an empty or
option-like commit id, and any operation already in progress. When Git fails **and** the matching
operation state is present (`CHERRY_PICK_HEAD` or `REVERT_HEAD`), the result is `success = true,
conflicts = true` so the UI does not treat a stopped operation as a plain failure. A clean
success marks the repository dirty and schedules the normal status refresh.

`requestCreateTag()` runs `git tag <name> [<commit>]` (lightweight only; empty commit means HEAD).
It rejects an unknown repository, an empty name, whitespace, and option-like names/ids. Tag
creation does not change the worktree; the History view refreshes to show the new ref.

### 31.2 History actions and continuation

The History view provides three actions for the selected commit:

- **Cherry Pick Commit** (`historyCherryPick`) emits
  `commitActionRequested(root, id, CherryPick)`;
- **Revert Commit** (`historyRevertCommit`) emits the same signal with `Revert`;
- **Create Tag...** (`historyCreateTag`) emits `tagRequested(root, id)`.

They sit in the commit table's context menu, which holds only commit-level actions, and are
enabled only with a selected commit. The view stays presentation-only:
`SuVcsHistoryViewCreator` owns the service calls, the tag name prompt (`QInputDialog`, trimmed,
empty cancels), notifications and the post-success `refresh()`.

A conflict notification points at the Changes panel and at **Vcs > Continue Operation / Abort
Operation**. Those two repository commands map the current `SuVcsOperation::CherryPick`/`Revert`
onto `requestMultiStep(Continue|Abort)`; they are disabled for every other
state. The ProjectView Git Repository submenu offers the same two entries. Abort asks for
confirmation with the generic operation name. Rebase/Merge keep their explicit commands.

### 31.3 Limitations

There is no multi-commit/range operation, no revert of a merge commit (`git revert -m`), no
annotated/signed tag creation, no conflict hunk selection inside a pick/revert, and no
interactive cherry-pick/rebase.

## 32. Tag list/delete and partial stash with a stash file preview

### 32.1 Tag list and delete

- `SuVcsTagEntry { name, commitId, objectType }`; `SuVcsTagListRequest/Result` and
  `SuVcsTagDeleteRequest/Result`; service `requestTags()`/`tagListReady()` and
  `requestDeleteTag()`/`tagDeleteFinished()`.
- Provider: `git for-each-ref refs/tags --format=%(refname:short)%1f%(objectname)%1f%(objecttype)`
  and `git tag -d <name>`. Annotated tags are listed with `objectType == tag` (the target column
  shows the tag object id; peeling is deliberately not done). Delete rejects unknown
  repositories, empty/option-like names and Git's own missing-tag error; only the local ref is
  removed, never the commit.
- `core/vcs/SuVcsTagDialog` lists Tag/Target/Type, keeps the selection across refreshes,
  disables actions while a request runs, and confirms Delete with "the commit itself is not
  changed". `gusu/Vcs/manageTags` (**Tags...**, group stash) opens it through
  `SuVcsRepositoryController::manageTags`; the ProjectView Git Repository submenu offers it too.

### 32.2 Partial stash

`SuVcsStashRequest` carries `paths` (absolute paths, Push only; empty means every change).
The provider converts each path to a repository-relative pathspec (refusing `..`/outside-root
paths) and runs `git stash push [--include-untracked] [-m message] -- <pathspec...>`. Pop/apply/
drop ignore `paths`.

The Changes panel provides **Stash Selected...** (`changesStashSelected`): it is enabled for the
selected file rows of one repository, excludes directories and conflict rows, and emits
`stashRequested(root, absolutePaths)`. The creator asks for an optional message (empty is valid)
and calls `requestStash()` with `includeUntracked = true`; success/failure is notified. Selecting
rows from two repositories leaves the action disabled rather than guessing.

The stash dialog previews the selected entry's files below the list. Selecting an entry
calls `requestStashFiles({root, index})`; the provider runs
`git stash show --include-untracked --name-status -z -M stash@{N}` (the third parent carries
untracked files, which a plain `diff stash^ stash` would miss) and parses it with the
name-status parser. Stale answers are dropped by request id; the label reports the file count or
the error.

### 32.3 Limitations

There is no annotated tag creation/editing, tag search or tag detail (message/signature), no
stash pop `--index`, no per-hunk stash, and no multi-repository grouping for Stash Selected.

## 33. Stash file diff and tag push/fetch

### 33.1 Double-click a stash file to compare its revisions

The stash dialog's file preview is selectable and double-clicking a row emits
`stashFileDiffRequested(root, stashCommitId, path, originalPath)`. The dialog stays
presentation-only. `SuVcsRepositoryController` provides `setDiffContext(plugins, diffViewType)`;
the window calls it once when it creates the controller, so `openStashes()` can map the
signal to `SuVcsDiffOpener::open()`:

- right side: `SuVcsRevision::Commit` with the stash commit id;
- left side: `SuVcsRevision::Commit` with `<stashId>^` (the stash's first parent), using the
  original path for a rename;
- the standalone VCS diff view opens in the window, with its usual F7/Shift+F7 navigation.
Deleted/added sides go through the missing-content path (empty side). The dialog parent must be
the owning `QcwWindow`; otherwise the signal is harmless and nothing opens.

### 33.2 Tag push and fetch

- `SuVcsTagPushRequest/Result` + `requestPushTag()`/`tagPushFinished()`;
  `SuVcsTagFetchRequest/Result` + `requestFetchTags()`/`tagFetchFinished()`.
- Provider: `git push origin refs/tags/<name>` (the dialog has no remote selector, so origin is
  the documented default) and `git fetch --tags --prune`. Both use the remote timeout,
  `GIT_TERMINAL_PROMPT=0`, and append the credential-helper/SSH-agent hint when Git reports an
  authentication failure. Empty/option-like tag names and unknown repositories are refused.
- `SuVcsTagDialog` provides **Push** (selected tag) and **Fetch** (all tags). Fetch refreshes the
  list on success; Push keeps the list and reports the remote output/error in the status line.
  Actions are disabled while any request is in flight.

### 33.3 Limitations

There is no choice of a non-origin remote, no pushing all tags, no tag force-update or
delete-on-remote, no fetch of a single tag, no stash diff for the index side (`stash@{N}^2`),
and no opening of the stash diff from the History view.

## 34. Publishing a branch without an upstream

A branch created with **New Branch...** may have no upstream. The Push command runs
`git -c push.autoSetupRemote=true push --progress`, so that push publishes the branch under its
own name and records the tracking ref; the branch row's `↑n`/`↓n` and the next Pull then work.
When the branch already has an upstream this is the plain push described in §25.2.

- The key is passed per command and never written to the repository: it describes what one push
  does when there is no upstream to honour, so a user's `branch.<name>.remote`/`merge` is
  untouched. A detached HEAD keeps Git's own refusal.
- The Push action needs no separate flow; the remote is resolved by Git's default push-remote
  rules (the configured upstream/`remote.pushDefault`, else `origin`). Git older than 2.37
  ignores the key and reports its usual no-upstream refusal.

## 35. Per-project pull strategy and the Vcs > Pull Mode menu

The pull strategy belongs to the **project** that owns the repository; the workspace value is
the default.

### 35.1 Contract

- `SuVcsPullMode { FastForwardOnly, Merge, Rebase }` and `SuVcsPullModeState { mode,
  hasRepository, projectOverride, projectName }` in `core/contracts/SuVcsTypes.h`, with the
  stored spellings (`ff-only`/`merge`/`rebase`) and the two settings keys:
  `suVcsProjectPullModeKey()` = `vcs/pullMode` (GusuProject.ini, no `gusu/` prefix) and
  `suVcsWorkspacePullModeKey()` = `gusu/vcs/pullMode`.
- `SuVcsService` provides two policy accessors: `pullMode(absolutePath)` answers the state for the
  repository containing the path, and `setPullMode(absolutePath, mode, useWorkspaceDefault,
  error)` writes the owning project's override (or removes it). The provider implements both.
- Pull remains `requestRemote({root, Pull})`, and the
  provider reads the mode when the job starts, so a change applies to the next pull only.

### 35.2 Resolution

The provider maps a repository to an open project: the project whose location **is** the
repository root wins; otherwise the innermost project inside it (the longest matching location),
which keeps a nested project's choice with the nested project. A repository with no open project
answers `hasRepository` from the repository map but `projectOverride == false`, and the setter
refuses with a readable error instead of guessing.

The read chain is: project override → workspace `gusu/vcs/pullMode` → `ff-only`. The Pull command
uses exactly that chain through `pullModeForRoot(job.root)`, so every pull resolves the choice
the same way.

### 35.3 Menu

`Vcs > Pull Mode` (inserted directly below **Pull**) holds three mutually exclusive checkable
entries - Fast-Forward Only, Merge, Rebase - plus **Use Workspace Default**, which drops the
project override so the workspace value applies again. The extra entry is not a fourth mode: it is
the way back, and without it a project override would be a one-way door.

- Exactly one entry is checked: a mode when the project carries its own value, "Use Workspace
  Default" otherwise; with no repository in the current Vcs context every entry is disabled, and
  the submenu's status tip names the effective mode and its source ("project setting" or
  "workspace default").
- The submenu is a plain `QMenu` of `SuWindow` rather than contributions, because it is one
  setting with radio semantics rather than four commands. Contribution rebuilds clear the Vcs
  menu, so the entry is re-inserted and its check state refreshed from the menu's `aboutToShow` -
  not only at construction.
- The **same choice** is attached to the ProjectView's context menu as a second instance of
  `createPullModeMenu()`, directly below **Pull** in **Git Repository**: the strategy belongs to
  the project, and a project row is the natural place to change it. Its entries act on the row
  that was right-clicked (`SuProjectView::currentPath()`), not on the current view's Vcs context,
  and it refreshes from the repository menu's own `aboutToShow`. One factory builds both, so the
  entries, their order and the "Use Workspace Default" escape hatch cannot drift apart; the
  object names carry the instance prefix (`vcsPullMode*` / `projectPullMode*`).
- The Preferences page (`vcs/git`) is the *workspace default*: the same combo, the
  same key, plus a hint saying a project can override it from Vcs > Pull Mode.
- A successful write posts nothing; a refused one (no repository, project file not writable)
  posts a warning with the service's error. Pull reports its own outcome.

### 35.4 Limitations

The pull strategy is per project, not per repository; per-repository remotes are not supported.

## 36. Live remote progress, process registration and the VCS console

Network commands follow the Build process-monitoring model: a console, a row in the Processes
view and the status-bar process indicator.

### 36.1 Provider

- Fetch/Pull/Push pass `--progress` so Git reports progress even though stderr is a pipe:
  `git fetch --prune --progress`, the three pull modes with `--progress`, and
  `git push --progress` (still with `push.autoSetupRemote=true` for a branch without an
  upstream).
- `SuGitCommand` provides a streaming `output(QByteArray)` signal (emitted for every chunk as it
  arrives, before the completion buffers) and request metadata `processLabel`/`processKind`/
  `originWindowId`. Remote commands set the label `<Fetch|Pull|Push> — <repository>`, so the
  command is registered by `SuProcessRunner` while it runs and removed on completion. Query
  commands remain unregistered.
- `SuVcsService` provides `remoteStarted(id, root, operation)` (emitted once the process starts)
  and `remoteOutput(id, data)`; `remoteFinished` carries the final result. The repository
  controller's notifications and error text are unchanged.

### 36.2 Console and reveal

- The view plugin `gsvcsconsole` (`SuVcsConsole : SuConsole`, type `gusu.SuVcsConsole`, title
  "Git") is pre-created in the bottom folder of the C++ and Rust main perspectives. It clears on
  `remoteStarted`, appends the raw output (Git's `\r` progress updates become separate lines),
  and appends a completed/canceled/failed summary on `remoteFinished`. It cannot cancel a
  command; the shared Stop button stays disabled.
- `Vcs > Fetch/Pull/Push` reveals that console when the command is started. This is the same
  no-focus reveal the Build action uses for its console. A layout that does not contain the
  console falls back to `SuPerspective::ensureViewInFolder()` and inserts the view into the
  Processes/Changes bottom folder before the command starts, so the live output is available
  without a perspective reset.
- The VCS service stays optional: without `gsvcsservice` the console view still loads but has
  no signals to listen to.
