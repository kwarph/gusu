# Type Hierarchy View

classic IDE-style type hierarchy for the C/C++ and Rust editors, backed by the language-service
contract.

## 1. Scope

The view shows the **complete hierarchy of the type under the cursor** in one tree: every
transitive base type above it (the most distant base at the top), the current type on that
path, and every transitive derived type below it. It is a view plugin
(`gusu.SuTypeHierarchyView`, target `gstypehierarchyview`) in the same `Right` TabFolder as the
Outline. It does not have its own member list and does not issue `textDocument/rename`; it
only consumes the generic language-service contract and has no local type-analysis backend.

## 2. Request contract

`SuLanguageService` exposes three optional requests and three signals:

| Request | Protocol method | Signal |
|---|---|---|
| `requestTypeHierarchy(path, position)` | `textDocument/prepareTypeHierarchy` | `typeHierarchyReady(token, item)` |
| `requestSupertypes(contextPath, item)` | `typeHierarchy/supertypes` | `supertypesReady(token, items)` |
| `requestSubtypes(contextPath, item)` | `typeHierarchy/subtypes` | `subtypesReady(token, items)` |

`SuTypeHierarchyItem` carries `name`, LSP `kind`, `detail`, absolute `path`, `range`,
`selectionRange` and the server's opaque `data` JSON value. `data` is sent back unchanged in
the subsequent type-hierarchy requests. The default implementations return 0, so a provider
that does not support type hierarchy needs no changes.

`SuLspSessionService` gates the requests on the server's `typeHierarchyProvider` capability: a
missing/false capability makes the request return 0 instead of sending an unsupported request.
Supertypes and subtypes use the session of the original `contextPath`, so a hierarchy item
that points into a file that is not open can still be navigated within the same server
session.

The fake language server exercises the prepare answer, the item round trip and both
directions; `gusu_lsp_conversions_test` covers the JSON conversion and the opaque `data` round
trip.

## 3. View and model

`SuTypeHierarchyView` is a `SuTreeView` over `SuTypeHierarchyModel` and a `QcwTreeProxyModel`.
After `prepareTypeHierarchy` answers the current type, the view collects the graph before
building the rows:

- it requests the direct supertypes of each discovered supertype recursively (up to the top
  types) and the direct subtypes of the current type and each discovered subtype recursively;
- visited keys stop cycles and duplicate requests, and the two directions are requested in
  parallel while an in-flight counter waits for every level;
- the tree puts each base chain above the current type and attaches the descendant subtree below
  it, then expands every row so the complete hierarchy is visible at once;
- very large hierarchies are capped (5 000 distinct types / 5 000 displayed rows); the status
  line reports the truncation instead of issuing unbounded requests.

- The top-right toolbar has **Refresh**.
- The status label above the tree carries the initial hint, the "resolving"/"loading" states,
  the current type name after loading, the non-type answer and request failures.
- Double-clicking a row opens its file through `SuEditorService::openFileRange()` at the item's
  `selectionRange`, with the item name as the `matchedText` anchor.
- A root request is triggered by the window topic
  `win/gusu/typehierarchy/request` (payload: path plus zero-based line/character); the same topic
  is replayed when a view is attached late.

Perspectives create the view in `SuNamedFolders::Right` next to the Outline (C++/Rust main and
debug perspectives). `gusu_debug_perspective_test` checks that Outline and Type Hierarchy share
the right TabFolder.

## 4. Editor command

The C++ and Rust editors contribute `gusu/Edit/typeHierarchy` ("Open Type Hierarchy", F4) to the
Edit menu and their context menus. The handler resolves the current cursor offset to a zero-based
line/character, reveals `gusu.SuTypeHierarchyView` in the owning window and publishes the request
topic. It is enabled only while the editor's language service is synchronized.

## 5. Tests and limits

| Test | What it pins |
|---|---|
| `gusu_type_hierarchy_view_test` | request topic/cursor payload, both recursive directions, complete tree ordering (bases above the current type, descendants below), auto-expansion, failure status and non-type status |
| `gusu_lsp_conversions_test` | item fields, empty-name dropping, encoding round trip including `data` |
| `gusu_lsp_client_integration_test` | prepare/supertypes/subtypes protocol methods against the fake server |
| `gusu_debug_perspective_test` | Outline and Type Hierarchy share the Right TabFolder |
| `gusu_cpp_editor_plugin_test`, `gusu_rust_editor_plugin_test` | the editor contributes the type-hierarchy command handler |

Limits: no member list, no persisted hierarchy across sessions, and a 5 000-type/row display
cap. A provider that does not advertise `typeHierarchyProvider` returns 0; when no provider
can schedule the request, the view reports that no language service is available for type
hierarchy rather than a local fallback.
