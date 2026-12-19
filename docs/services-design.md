# gusu Service Design

Audience: gusu core, app and plugin developers.

Related documents: [`build-system-design.md`](build-system-design.md) (build internals),
[`ide-feature-isolation.md`](ide-feature-isolation.md) (profile and language isolation), and
`AGENTS.md` (current tree and conventions).

## 1. Scope

This document defines what a *service* is in gusu: what its protocol contains, how consumers
find it, how its lifetime is managed, and where the boundary to view models, plugin SPIs and
topics lies. The Problem Store is used as the worked example throughout.

It does not cover plugin packaging, deployment, UI layout or the build pipeline itself.

## 2. Principles

The Problem Store states four responsibilities and two explicit non-responsibilities. They
generalize to every service:

**Responsibilities**

1. Collect data, passively or actively.
2. Preserve it: nothing omitted, duplicated, damaged or lost; the original information is not
   compromised.
3. Inform consumers accurately about new data and about changes in data status.

**Non-responsibilities**

4. A service does not assume that consumers exist, or that they do not.
5. A service does not manage or organize data on behalf of consumers.

From these follow the design rules:

- **P1 — A service exists only as a protocol.** Its data, operations and events must be stated
  precisely.
- **P2 — Collection is not interpretation.** A service stores and forwards facts; it does not
  decide what they mean for a particular consumer.
- **P3 — Consumers are anonymous.** Any number of consumers may attach, detach or never appear.
  A service works with zero consumers and never requires one.
- **P4 — Presentation belongs to the consumer.** Sorting, grouping, filtering, selection and
  formatting live in the view layer, never in the service.
- **P5 — Ownership of data is explicit.** Each record has a producer (`ownerId`) that owns its
  lifetime; the service never guesses when data becomes stale.

## 3. Building blocks

gusu distinguishes four kinds of cross-component contracts. They are not mixed.

| Kind | Purpose | Example | Discovery | Lifetime |
|---|---|---|---|---|
| **Service** | Long-lived store or capability with a protocol | `SuBuildService`, `SuEditorService` | Typed service table in `gusucore` | Host-managed |
| **SPI** | Pluggable implementation of a capability | `SuBuildSystem`, `SuProjectCreator` | `QcwPluginManager` by category/id | Plugin |
| **View model** | Presentation state owned by a view creator | `SuProblemsModel` | Direct ownership | Plugin |
| **Topic** | Small, broadcast facts | selection, theme, editor lifecycle | `QcwTopicService` | Scope |

- An **SPI** is a stateless (or plugin-owned) adapter selected by the host. It has no lifecycle
  protocol and is not registered in the service table.
- A **view model** is presentation data. It may cache service data, but the service never knows
  it exists.
- A **topic** carries a small announcement, not a data set. See §8.

## 4. What a service protocol contains

Every service documents all of the following:

| Element | Question it answers | Example |
|---|---|---|
| Data | What is the record type? What is its identity? | `SuProblem`; id generated per owner |
| Inputs | Which operations exist, with what preconditions and effects? | replace / add / remove by `ownerId` |
| Queries | How does a consumer read a consistent snapshot? | `snapshot()`, counts |
| Events | What changed, in what granularity and order? | added / updated / removed, batched, with revision |
| Guarantees | Thread, ordering, delivery, startup behavior | GUI thread, synchronous, snapshot + revision catch-up |
| Scope | Process, workspace or window? | Workspace |
| Discovery | How does a consumer obtain the service? | Typed lookup, contract type as key |
| Errors | What happens on invalid owner, unknown id, failure? | Reject, log, keep previous state |

Identity has its own rule. For Problems, a record has an `ownerId` (the producer's unit of
replacement/removal) and an `id` stable within that owner. The current implementation generates
an id from the owner, path, position, code and message when the producer leaves it empty; a
producer with a stable identity supplies it. Identical records within one owner collapse to the
same id.

## 5. Problem Store (case study)

Problems is a process-level store, `SuProblemManager`, not a `SuService`. It has no lifecycle
registration; providers write to it and consumers subscribe. Keeping it outside the service table
avoids registration-order dependencies between build/language providers and the Problems view.

### 5.1 Data

`SuProblem` is the record. Fields: `id`, `ownerId`, project name, path, line/column and end
range, severity, code, message, source, category and timestamp.

- `ownerId` identifies the producer and is the unit of replacement and removal, e.g.
  `build/<project>/<buildId>`, `clangd/<document>`. A build refresh never clears language-server
  diagnostics.
- `id` is stable within the owner. Problems are process-local and are not persisted.

### 5.2 Inputs

| Operation | Semantics |
|---|---|
| `replaceProblems(ownerId, records)` | Atomically replace the complete set of that owner |
| `addProblems(ownerId, records)` | Merge records into the owner's set, deduplicated by id |
| `removeProblems(ownerId)` | Remove every record of that owner |
| `removeBuildProblems(project)` | Remove every build owner under one project |

An empty `ownerId` is rejected; operations are idempotent with respect to the resulting state;
each operation is one transaction and produces at most one event batch.

### 5.3 Queries

`snapshot()` returns every retained problem together with the revision it was taken at
(`SuProblemsSnapshot`). Filtered reads and `counts(project)` are convenience queries over the
same store; they are not revisioned. A consumer records the snapshot revision and then applies
the following changes.

### 5.4 Events

```cpp
struct SuProblemsChange {
    QList<SuProblem> added;
    QList<SuProblem> updated;
    QStringList removedIds;
    quint64 revision { 0 };
};
```

- One transaction produces one batch, not one event per record.
- A transaction that leaves the state unchanged emits no event.
- Revisions increase on every emitted change; ids in `removedIds` are the full service ids.
- Consumers detect a revision gap and resynchronize from `snapshot()`.

### 5.5 Guarantees

- All methods and events run on the GUI thread.
- Events are delivered synchronously, in transaction order.
- A consumer that attaches after data exists reads a snapshot first, records its revision, then
  subscribes. A missed event is detected by comparing revisions.
- The store exists before any view is created and outlives every window.

### 5.6 Non-goals

- No `model()`. The store does not expose a `QAbstractItemModel`.
- No sorting inside the store. Views sort through their own proxy.
- No knowledge of views, windows or plugins.
- No policy such as "clear problems when a project is removed"; providers own that wiring.
- No raw provider payload beyond the normalized fields.

## 6. View models belong to the view layer

`SuProblemsModel` belongs to `SuProblemsViewCreator`, not to the store.

`QcwViewCreator` is a plugin instance: one per process, not one per window. Consequently:

- There is one `SuProblemsModel` per process, shared by every Problems view in every window. A
  build started in one window appears in all of them.
- The model's lifetime is the plugin's lifetime. A view never deletes it.
- The model is read-only to views. Each view keeps its own `SuTableProxyModel` for sorting and
  filtering, and its own selection state.
- The creator reads `snapshot()` when it creates the model, subscribes to `changed` once, and
  feeds the model from change batches. If a batch revision is not the expected successor it
  re-reads the snapshot instead of applying it. Views never talk to the store directly.

General rule: **workspace-scoped data is visible in every window; window-scoped state (selection,
current editor) stays in the window.** This is also why every window's Console shows the same
build output.

## 7. Providers and consumers

The Problems store is a consumer of other services, not a privileged one.

- Build Service produces build events. Console consumes raw output; the Problems store consumes
  diagnostics. Build Service neither knows nor cares which consumers exist.
- Language servers and other analyzers are diagnostic producers with their own `ownerId`; none
  needs a special relationship with Problems beyond the store's write methods.

### 7.1 Where output parsing lives

The build-system adapter owns toolchain knowledge, so it supplies the parser:

```cpp
// core/build/SuBuildSystem.h
virtual std::unique_ptr<SuBuildDiagnosticParser> createDiagnosticParser(
    const SuBuildRequest& request) const;
```

- The build manager owns the parser for one build job and deletes it through
  `SuBuildDiagnosticParser`; when an adapter returns nullptr the manager falls back to the
  generic `SuBuildOutputParser`.
- `SuBuildOutputParser` implements the common GNU-style grammar. Build-system adapters may
  return their own parser or extend the generic one for their own lines.
- The manager still owns process execution, raw output and broadcast; consumers see
  `SuBuildDiagnostic`, and a connector normalizes it to `SuProblem`.

An adapter parser is the right place for non-`file:line:col` errors, multi-line diagnostic
association and build-system-specific severity text; the manager does not interpret output.

### 7.2 Connectors

The translation from a producer's event to a store input (e.g. `SuBuildDiagnostic` →
`SuProblem`) is a **connector**: a small long-lived object that subscribes, translates and
unsubscribes. Connectors:

- are lifecycle-managed by the service host but are not services (not in the lookup table);
- must not live in `SuWorkbench` as lambdas;
- own app policy such as "clear a project's build problems when its build starts" or "clear when
  the project is removed".

The build and language-server diagnostics use the same pattern. The build provider translates
`SuBuildDiagnostic` with `SuBuildProblems`; the language service provider translates
`SuDiagnostic` with `SuLspProblems` and uses a per-document owner id. Neither writer needs a
special relationship with the Problems store beyond `replaceProblems`/`addProblems`.

## 8. Signals or topics

Event delivery uses either Qt signals on a contract or `QcwTopicService`. Choose per event:

1. Does the consumer need to *call* the service (query, push)? If yes, the service contract
   already exists and signals belong to it.
2. Is the payload large or strongly typed? Large/typed → signal. Small and broadcast → topic.
3. May the producer start before the consumer attaches? Topics replay their cached payload to
   late subscribers; signals do not, so a signal-based consumer needs a snapshot.

Applied to Problems: **signals**. Consumers query the store, records are bulk and typed, and
startup races are handled by snapshot + revision.

Topics carry derived, small facts. Current uses include:

- `app/gusu/editor/opened`, `closed`, `saved` and `pathChanged`;
- `win/gusu/editor/current`, selection and navigation topics;
- `win/gusu/search/matches`;
- `app/gusu/editor/themeChanged`, `app/gusu/colorsChanged` and outline filter changes;
- `win/gusu/typehierarchy/request`.

Constraints:

- The payload is a `QVariantMap`; delivery is synchronous on the GUI thread; every topic is
  cached and replayed.
- The same fact is not published on both a signal and a topic.
- Window-scoped topics use `win/`; application-scope topics use `app/`. A view consumes window
  topics through `QcwView::subscribeWindowTopic()` rather than caching a window pointer.

## 9. Lifecycle and discovery

### 9.1 The service interface

Services derive from a minimal pure interface; concrete services add `QObject` only if they need
signals:

```cpp
class SuService
{
public:
    virtual ~SuService() = default;
    virtual QString serviceName() const = 0;                      // logging/diagnostics
    virtual bool initialize(QString* error = nullptr) { return true; }
    virtual bool start(QString* error) { return true; }
    virtual void stop() {}
};
```

The host knows nothing else about a service and never includes a concrete service header. There
is no context parameter: a service that needs the project manager or the plugin manager resolves
the process-level accessor, and a service that needs another service uses `get<T>()` /
`ensure<T>()`. Dependencies are not injected; the host stays generic and provider plugins own the
composition.

`SuBuildSystem` is not a `SuService`: it is an SPI and stays with `QcwPluginManager`.

### 9.2 Host responsibilities

One service host per process in `gusucore` owns typed lookup, phase transitions, failure policy
and teardown. Registration is done by provider plugins during plugin load, before
`startEager()` runs.

```cpp
class SuServices   // static facade, one host behind it
{
public:
    template <typename T> static void add(std::unique_ptr<C> service, SuServicePolicy policy = Eager);
    template <typename T> static void add(const QString& key, std::unique_ptr<C> service, SuServicePolicy policy = Eager);
    template <typename T> static T* get();      // Ready only; never initializes
    template <typename T> static T* get(const QString& key);
    template <typename T> static T* ensure();   // activates a lazy service on demand
    template <typename T> static T* ensure(const QString& key);
    template <typename T> static QList<T*> all();  // every Ready instance, keyed and unkeyed
    static bool startEager(QString* error = nullptr);
    static void shutdown();
    static void resetForTesting();
};
```

- **Keys are contract types.** Register and look up with the same type (`add<SuBuildService>`,
  `get<SuBuildService>`), never with the implementation type.
- **A contract may add an instance key** when more than one implementation is legitimately alive
  at once. `add<T>(key, service)` and `get<T>(key)` address a keyed slot; the unkeyed
  `add<T>/get<T>` address the separate singleton slot. Keyed lookup never falls back to another
  key, and the key is a consumer-facing id, not a provider name. `SuLanguageService` uses
  `SuLanguageIds` (`"cpp"`, `"rust"`, `"sql"`).
- **The host stores only `SuService*` plus a `void*` to the contract subobject**, so its header
  depends on no service. The table lives in `gusucore`, not in a header-only template: a
  header-only template static would split per shared library under hidden visibility and break
  cross-plugin `get`/`set`.
- **One mechanism.** `QcwServiceRegistry` does not run in parallel with this table. QCW's
  registry is process-wide, keyed by IID and never deletes its services; it is unsuitable for
  services with lifecycle and would duplicate discovery.

### 9.3 State machine

```text
Unset --add--> Constructed --ensure()/startEager()--> Initializing --ok--> Ready
                                   |                                |
                                   +--fail--> Failed                +--stop--> Stopped
```

Rules:

- `get<T>()` returns a pointer only in `Ready`; otherwise null.
- `ensure<T>()` drives `Constructed → Initializing → Ready`; calling it re-entrantly for a
  type already `Initializing` returns null (cycle detection) and logs.
- `Failed` is cached; there is no automatic retry. An explicit reset is required to retry.
- `state<T>()` distinguishes "not installed" from "failed".
- `stop()` is called only for services that reached `Ready`; it must not fail the shutdown.
- All functions run on the GUI thread.

### 9.4 Eager and lazy

| Policy | Use for | Behavior |
|---|---|---|
| Eager | Mandatory, ordered, core services | Constructed by the provider plugin and added while plugins load; the host initializes and starts them in registration order; failure aborts startup |
| Lazy | Plugin-contributed, optional services | Constructed by the contributor at registration; the host initializes and starts one on the first `ensure<T>()`; failure returns null and is logged |

`SuServices::add` warns when an eager service is registered after `startEager()` has run: it stays
`Constructed`, because the host only starts eager services at bootstrap. Current service
registrations are Eager; the Lazy policy is available for optional plugin contributions.

Both policies are tracked by the host so teardown is uniform: every activated service is stopped
in reverse activation order before destruction.

### 9.5 Ownership and teardown

- The host owns every registered service (transfer of ownership at `add`), calls `stop()`, then
  destroys it.
- Plugin-contributed services are constructed by the plugin and handed to the host during plugin
  registration. QCW does not unload plugins before exit, so ownership transfer is safe.
- Registration order defines eager start order; reverse order defines stop order. There is no
  explicit dependency graph; a service that needs another resolves it at run time with
  `get<T>()`/`ensure<T>()`.
- A service must not store `QWidget*` or `QcwWindow*`. Window-specific calls take the window as a
  parameter; a service may keep a `QPointer<QcwView>` only where the contract documents that it
  needs to reveal/observe a view.
- One active service instance may serve many windows. Per-window state in a service is keyed by
  the window or origin widget and is cleared when the window goes away.

### 9.6 Testing

`SuServices::resetForTesting()` lets a test install a fake service and tear the host down
deterministically.

## 10. Scope: process, workspace, window

- **Process** — truly global facilities. Problems is a process-level store; service providers
  are process-wide.
- **Workspace** — Build, Editor, Language Service, Search, Run, Debug, VCS, Project build-file
  synchronization and include synchronization. One host per process; runtime workspace switching
  is not supported, so a workspace-scoped service is not rebuilt in place.
- **Window** — window-scoped coordination uses `QcwWindow` for objects and `win/` topics for
  facts. No window-scoped service is registered; a service that needs a window takes the origin
  widget or window as a parameter and resolves it itself.

Promotion rule: a capability becomes window-scoped only when both hold: (1) two windows must own
independent instances of the same capability, and (2) passing a window/origin parameter is
semantically wrong, not merely inconvenient. Otherwise prefer workspace-level plus a parameter,
or a window topic.
