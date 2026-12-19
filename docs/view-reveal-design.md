# View reveal in gusu

The reveal policy and its implementation live in **QCW**:
`QcwWindow::viewOfType()`, `QcwWindow::revealView(QcwView*)` and
`QcwWindow::revealViewOfType(const QString&)`. The framework-side rationale, the four hidden
states and the exact call sequence are documented in
[`thirdparty/qcw/docs/qcw-view-reveal-design.md`](../thirdparty/qcw/docs/qcw-view-reveal-design.md).

This note records the gusu side: which gestures reveal which view, the deferred-view case, and
the one place a closed view is recreated.

## Consumers

| Gesture | View | Where |
|---|---|---|
| Find References (Shift+F12) | Search Results | `SuSearchResultsServiceImpl::showSearchResults()` → `activateView()` → `window->revealView(view)` |
| Rename Symbol (F2) | Search Results with the rename field | same path; the service focuses the field after the reveal |
| Find in Files Search / Replace | Search Results | same path (`beginSearch()` → `activateView()`) |
| Build / Configure / Rebuild / Clean | Build console | `SuIdeWindow::startBuild()` calls `revealViewOfType(SuConsoleTypes::BuildConsole)` after the build service accepts the request |
| Run | Run console host | `SuRunServiceImpl` reuses the window's Run console host (creating it through the view creator and `placementFolder()` when it is missing) and calls `window->revealView(host)` |
| VCS Fetch / Pull / Push | VCS console | `revealVcsConsole()` reveals it, or first inserts it into the current perspective when the saved layout has no such view |
| VCS Show Changes | Changes view | `SuWindowPrivate::showChanges()` reveals it; when the view is unavailable the user gets a notification |
| VCS diff and file compare | Diff view | `SuVcsDiffOpener` / `SuDiffServiceImpl` create or reuse the view in the shared folder, then reveal it |
| VCS History | History view | `SuVcsHistoryOpener` reuses or creates the view in the shared folder, then reveals it |
| Open Type Hierarchy (F4) | Type Hierarchy view | the C++/Rust editor requests the hierarchy and calls `revealViewOfType(SuTypeHierarchyTypes::View)` |
| Processes indicator activation | Processes view | `SuWindow` reveals it and then focuses it |

- `viewOfType()` prefers the current perspective, so a panel in a hidden perspective cannot
  shadow the one that is actually on screen.
- Reveal does not change keyboard focus: the Build console becomes visible while the caret
  stays in the editor. The Search Results rename/replace field asks for focus itself after the
  panel is revealed; the Processes indicator explicitly focuses the view it revealed.
- The Build action reveals the console only in the window that started the build.
- Build failure does **not** reveal the Problems view; the policy is "Build ensures the
  console is visible", and Problems is a deliberate user switch.

## Closed and deferred views

A closed Search Results tab is a different case from a hidden one: the service recreates the
view in `ensureView()` (using `placementFolder()`: the named Bottom folder, then the Problems
folder, then the Build console folder, otherwise the shared folder) and then calls
`revealView()` on the new view. Reveal itself never adds a view to a layout: it only reveals a
view that a perspective already holds.

A restored layout can hold a deferred view placeholder instead of a live view. Both
`QcwWindow::viewOfType()` and `QcwWindow::revealView()` materialize such a view through its
`QcwViewCreator` before using it; materialization replaces the placeholder in its tab folder
and restores the view's extra state. This is not view creation in the "closed panel" sense: a
view that is absent from every perspective is still recreated only by the owner (for example
the Search Results service).

## Tests

`gusu_search_plugin_test` loads the real services, view plugins and C++ perspective, then:

- closes the Search Results tab and asserts the next result recreates the panel;
- minimizes the Bottom folder and asserts the next Search Results result restores it;
- minimizes it again and asserts `revealViewOfType(SuConsoleTypes::BuildConsole)` restores it
  for the Build console;
- runs the C++ window's Build command with the console folder minimized and asserts the
  console's folder is restored.

The QCW side has its own `view_reveal_test` (find by type, tab selection, minimized folder,
perspective switch).
