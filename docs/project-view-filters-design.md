# Project View Filters Design

The Project view can hide the names that make a C/C++ workspace noisy (`.git`, build output,
object files) and closed projects. The filter is hard: a hidden row is absent from the proxy,
so the dynamic filter bar can never bring it back. Every filter starts off, so a fresh view
hides nothing.

## 1. Shape

```text
SuProjectFilterState (one per Project view, owned by the view)
  ├─ built-in items + custom name globs → compiled case-insensitive whole-name glob matchers
  ├─ persistence in the view's extraState (projectFilters/projectFilterPatterns)
  └─ aboutToChange() / changed()
       ├─ SuProjectProxyModel::isRowExcluded()   the hard gate
       └─ SuProjectView                          expansion bookkeeping around the refilter

SuProjectFilterDialog                            "Project Filters..." from the context menu
```

`SuProjectProxyModel::isRowExcluded()` is the only filter gate. `QcwTreeProxyModel` calls it
before the dynamic text comparison and for every candidate ancestor and descendant, so a hidden
folder and its children are unreachable even while a filter text is being typed. Because the
proxy never asks an excluded row to expand, `SuProjectModel` never fetches that directory and
never installs a file-system watch for it.

The dynamic filter bar is `SuTreeView`'s text filter: `SuTreeView` owns it, `showFilterBar` is
`false` for the Project view, and "Show Filter Bar" opens it on demand. Hard filters are
independent of the bar's text.

## 2. Items

The dialog shows one check box per built-in item plus the user's custom globs. Checking an item
hides the matching names; "Restore Defaults" resets both sections.

| Item | Patterns | Target | Default |
|---|---|---|---|
| Dot folders | `.*` | folders | off |
| Dot files | `.*` | files | off |
| Build output | `build`, `build-*`, `_build`, `out`, `cmake-build-*`, `CMakeFiles`, `CMakeCache.txt`, `cmake_install.cmake`, `Debug`, `Release`, `RelWithDebInfo`, `MinSizeRel` | files + folders, **top-level only** | off |
| Compiled objects and binaries | `*.o`, `*.obj`, `*.a`, `*.lib`, `*.so`, `*.so.*`, `*.dylib`, `*.dll`, `*.exe`, `*.pdb`, `*.ilk`, `*.gch`, `*.pch` | files | off |
| Closed projects | project rows whose `SuProjectItem::isProjectClosed` is set | project rows | off |

Every item starts unchecked: a fresh Project view shows the complete tree, including `.git`,
build output and compiled artifacts. Splitting dot folders from dot files lets a user hide the
folder noise (`.git`, `.gusu`, `.cache`, `.idea`, `.qtcreator`) while keeping `.clang-format`,
`.clangd`, `.gitignore` and `.editorconfig` reachable. A single custom `.*` hides both kinds.

A project row is never hidden by a name pattern: a project called `build` stays visible, and only
the closed-project item can hide a top-level row. Closed projects stay visible by default so the
"Open Project" context action remains reachable; hiding them is an explicit choice.

Build-output patterns are scoped to entries directly under the project root: once enabled,
`build/` and a top-level `Debug/` are hidden, while a source tree such as `core/build/` stays
visible. Compiled artifacts are off by default so a checked-in prebuilt library or binary is
still browsable.

The dialog shows each item as a check box and keeps the longer explanation in its tooltip, so the
list stays compact. The view's top-right toolbar carries Expand All, Collapse All, Project Filters
and the Link with Editor toggle.

## 3. Matching

- The proxy passes `SuProjectItem::path` (project-relative) to `matchesPath()`. The Build output
  category only matches when the path has no `/`, so `core/build` cannot match while the
  project's own `build` can. The other categories and custom globs still match names at any
  depth. `matchesName()` remains the top-level convenience form.
- Whole-name match, anchored. `*` matches any sequence, `?` one character.
- Case-insensitive (`Build` matches `build`), which is what a Linux C/C++ tree typically wants
  for output directories.
- A custom pattern with a trailing `/` applies to folders only (`build/`); the slash is not part
  of the glob.
- Duplicates are removed case-insensitively and blank entries are ignored.
- Matching is a direct case-insensitive glob implementation, not `QRegularExpression`: exact,
  prefix (`build-*`), suffix (`*.o`), contains (`*.so.*`) and prefix+suffix forms become fast
  string checks, and the other `*`/`?` patterns use a linear two-pointer matcher. The hard
  gate runs for every loaded row in every Project filter pass (and again when the dynamic filter
  cache rebuilds); the direct matcher keeps this per-row gate cheap during a directory refresh.

## 4. Persistence and sharing

- Storage is the owning `SuProjectView`'s extra state, not QcwSettings:
  `projectFilters` is a map from item id to boolean and `projectFilterPatterns` is the custom
  glob list. The view creator gives every view its own `SuProjectFilterState` and proxy, so two
  windows open on the same workspace filter independently; nothing is shared between views.
- `SuProjectView::saveExtraState()` extends `SuTreeView`'s state (expanded paths) with those two
  keys, and `restoreExtraState()` applies them through `SuProjectFilterState::apply()`. Restoring
  therefore uses the same announcement path as a dialog edit, so the proxy refilters and the
  view restores its expansion once.
- The generic `SuTreeView` state stores expanded rows as display labels, so a project row's
  label must stay stable across a VCS status refresh and a branch switch. It does: the model's
  `Qt::DisplayRole` is the plain project name, and the branch is a separate
  `SuProjectItemRoles::VcsBranchRole` that `SuProjectItemDelegate` paints after the name in a
  smaller muted font. The branch therefore never enters the saved path, sorting/filtering, or a
  rename, and expansion restores even when the branch is not known yet at window-restore time or
  changed since the save. `restoreExpansion()` retries after a model rebuild.
- `SuProjectFilterState` starts with the built-in defaults (all off) and compiles the enabled
  globs. `apply()` replaces the whole configuration and emits `aboutToChange()` before the new
  rules are visible and `changed()` afterwards; it does not write any store.
- A proxy built without a state (tests, standalone views) owns a private one with the same
  behavior.
- The filters are view preferences rather than project settings, and per-view storage keeps a
  saved window layout self-contained. Per-project filters would need a project lookup in the
  gate and a project picker in the dialog.

## 5. Interaction with expansion and lazy loading

- `SuProjectView` sets `filterMutating` between `aboutToChange()` and its `changed()` slot, so
  the `QTreeView::collapsed` reports that a refilter produces do not erase the user's expanded
  paths. After the refilter the view calls `restoreExpansion()`: directories that are visible
  again come back expanded, and hidden ones are skipped until their rule is unchecked.
- Expansion tracking is directory-only and scoped. `QTreeView::expandAll()` also reports leaf
  files as expanded; those are not recorded, so an Expand All tree does not multiply the tracked
  set by every file. A watched directory change replaces only that node's children, so
  `SuProjectModel::directoryRefreshed(directory)` lets the view re-resolve just the expanded
  paths below that directory; `rebuilt()` is reserved for a full tree rebuild, and filter changes
  still restore the whole set.
- Excluded directories are never fetched. The model's lazy loading and watcher setup therefore
  skip `build/`, `.git/` and the rest automatically; no extra scan is added to the filter pass.
- `SuProjectModel` debounces `QFileSystemWatcher::directoryChanged` notifications: the
  single-shot timer restarts on every notification, and each distinct pending directory is
  refreshed only after 100 ms of quiet. A build or another process continuously writing under
  expanded directories while the window is in the background therefore does not trigger a full
  ProjectView filter-cache rebuild every 100 ms while it runs; the tree refreshes once when the
  burst stops.
- `SuProjectModel` also announces the whole pending burst with
  `directoryRefreshBatchStarted()`/`directoryRefreshBatchFinished()`. During the batch,
  `SuProjectProxyModel` accepts source rows without consulting the dynamic filter cache and
  skips the interim `rowsRemoved()` refilters; one `beginFilterChange()`/`endFilterChange()`
  runs at the end. A batch therefore performs one filter change instead of rebuilding the
  recursive `QcwTreeProxyModel` cache once per directory. Keeping the inserted rows mapped
  during the batch also lets `SuProjectView::restoreExpansion()` find the refreshed subtree.
- `SuProjectProxyModel` suspends the hard gate while the source model removes rows: during
  `rowsAboutToBeRemoved`/`rowsRemoved` an index can still refer to an item that was just removed
  from the tree, so `mSourceMutating` accepts everything for that window and `rowsRemoved()`
  refilters with the final rows; no stale `SuProjectItem` is touched.

## 6. Limits

- No path patterns, no per-project filters, no "show only matches" mode.
- Hidden names remain hidden while the dynamic filter bar searches; the two filters are
  independent.
- Empty directories that only lost children to the hard filter remain visible as empty rows;
  hiding the container itself needs its own pattern.
- The filter is evaluated per row, so the compiled glob list stays small; a very long custom
  list would trade memory for breadth but not change correctness.

## 7. Tests

`tests/gusu_project_filter_test.cpp` covers:

- default states (every filter off, no name hidden) and matching after enabling the items
  (`*`, `?`, case-insensitivity, dot folders vs dot files, build names, `*.o`);
- the proxy gate over a real `SuProjectModel` / `TestProjectCreator` tree: `build` and `.git`
  hidden, dot files visible until enabled, compiled artifacts hidden after enabling, custom
  `*.log`, closed-project hiding and the `build` project row exemption;
- the view-state save and restore: a saved configuration restores into a second view while the first
  view keeps its own flags and patterns;
- the dialog's widget state, Add/Remove and the "editing does not touch the live state" rule;
- the view integration: the top-right toolbar exposes Expand All / Collapse All / Project
  Filters / Link with Editor, expansion survives a hard-filter change, and the context action
  opens the dialog, applies a check-box change and refilters the view's proxy.

`tests/gusu_project_manager_test.cpp` also emits three watcher notifications 60 ms apart and
expects one directory refresh after the quiet period, guarding the debounce behavior. A second
burst queues two loaded directories while a counting proxy's dynamic filter is active and checks
that `isRowExcluded()` is not called between the directory refreshes, then runs once at batch
end.
