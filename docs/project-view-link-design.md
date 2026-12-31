# Project View Link with Editor Design

The Project view follows the current editor: it selects the editor's file, expands the lazy
ancestors and scrolls the row towards the vertical center. The behavior can be switched off
with the "Link with Editor" toggle.

## 1. Shape

```text
SuTextEditor / SuImageEditor
  └─ CurrentEditorTopic  (win/gusu/editor/current, payload: path)
       └─ SuProjectView::followCurrentEditor()
            └─ revealPath(): containingProject → lazy fetch → proxy mapping
                            → expand ancestors → select row → scrollTo(PositionAtCenter)

SuProjectView toolbar / context menu
  └─ "Link with Editor" checkable action (workspace setting, default on)
```

`CurrentEditorTopic` is a window-scope topic in `SuSelectionKeys`. Text editors publish it when
an editor becomes the window's current view, when a file is opened in the current editor, and
when the current editor's path changes; the image viewer publishes the same activation when it
becomes current. Cursor moves and edits do not republish it; that is why the Project view can
center the row on every activation without fighting the user while typing.

The selection topic (`win/gusu/selection/text`) carries cursor and selection updates. The
Outline consumes it because it follows the cursor and the selection; the Project view
deliberately uses the activation-only topic.

## 2. Publishing rules

- `SuTextEditor::openPath()` publishes the activation after loading the file.
- The editor's `currentViewChanged` handler publishes when `view == this`, and the deferred
  `showEvent` publish covers a view that was already current when it was shown.
- `SuDocument::pathChanged` publishes the activation, so rename and Save As follow the new path.
- When another text editor becomes current, the old editor publishes nothing; the new one
  publishes its own path.
- When a non-editor view becomes current, a text editor that is not current clears the topic
  with an empty payload. Consumers therefore never link to an editor that is no longer the
  current view.
- An editor without a path publishes an empty payload; the Project view ignores it.

## 3. Reveal algorithm

1. `SuProjectManager::containingProject(path)` must find the project. A path outside every
   project is ignored.
2. The project-relative path is split into components. For each component the model is asked to
   `fetchMore()` its parent, then the child is resolved with `indexForPath()`.
3. The whole source chain (project root down to the file) is mapped through
   `SuProjectProxyModel`. If any row has no proxy index — a hard-filtered file or folder, or a
   closed project — the reveal stops. The view never overrides the user's filter settings.
4. Every ancestor is expanded. The expanded signal records the paths in the view's existing
   expansion bookkeeping, so a model rebuild keeps them open.
5. The file row becomes the current row with `ClearAndSelect | Rows`, and
   `scrollTo(..., PositionAtCenter)` centers it as far as the viewport and the row's position
   allow.

The link never steals focus: it uses the selection model and `scrollTo`, not `setFocus`.

## 4. Toggle and persistence

- The checkable "Link with Editor" action is in the context menu and the view's top-right
  toolbar (after Expand All, Collapse All and Project Filters).
- The enabled state is stored in QcwSettings under `gusu/projectView/linkWithEditor` and defaults
  to on. Each view reads it during setup; it is a view preference, not a project setting.
- Switching the toggle on immediately follows the last published activation
  (`currentWindowTopic()`), so the tree does not wait for the next editor switch.

## 5. Limits

- A file under a hard-filtered folder stays hidden; the link does not temporarily reveal it.
  (the reference IDE behaves the same for filtered resources.) The same holds for a file hidden by its own
  pattern: the proxy has no row for it, so the link leaves the current selection alone. An
  active dynamic filter text can hide the row as well; the link does not clear what the user
  typed.
- A file in a closed project cannot be revealed because the model does not load a closed
  project's children.
- A deleted or renamed-away file has no model row; the next successful editor activation
  re-links.
- The toggle is per view. Two windows read the same workspace setting at startup but keep their
  current toggle state independently.
- The selection topic is not reused, so a plain cursor move does not scroll the tree.

## 6. Tests

- `tests/gusu_selection_topic_test.cpp`: the activation topic carries the path when an editor
  becomes current, stays unchanged on a cursor move and on an edit, and follows a tab switch
  and the return to the first editor.
- `tests/gusu_project_link_test.cpp`: the link loads unloaded ancestors, selects and centers the
  file, expands the ancestors, ignores a switched-off link, follows the current activation when
  switched back on, ignores a path outside every project, ignores a file hidden by its own
  pattern and a file below a hidden directory, and updates while the Project view is not the
  current view.
