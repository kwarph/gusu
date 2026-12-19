# Project File Lifecycle and Editor Synchronization

Audience: gusu core and plugin developers.

Related documents: [`editor-design.md`](editor-design.md) (editor seams),
[`services-design.md`](services-design.md) (services), [`project-cmake-sync-design.md`](project-cmake-sync-design.md)
(build-file synchronization), and [`project-include-sync-design.md`](project-include-sync-design.md).

## 1. Rule

File operations performed in the project tree and changes performed outside the application must
keep the editor consistent: paths, titles, buffers and tabs. The editor and the project tree
never call each other directly. A small contract in `core/contracts` carries the boundary, and
the operations and their synchronization are testable headlessly.

The two sides have distinct ownership:

- the project side validates paths, changes the disk and refreshes the tree;
- the editor service tracks open documents and never changes the disk;
- `SuPathChangeSink` connects them.

## 2. Transaction model

Each operation has exactly one order.

### 2.1 Rename (file, directory, project)

1. Validate the target (exists, parent writable, name valid, no collision).
2. Rename on disk. On failure, stop; there is nothing to synchronize.
3. Tell the editor service that the path moved: `remapPaths(oldPath, newPath)`. Every open
   editor whose path is `oldPath` or below it moves to the same relative position under
   `newPath`. The buffer is **not** reloaded: dirty text, BOM, newline, read-only state and undo
   history stay; only the path, the tab title/tooltip and the watch target change.
4. Refresh the tree at the old and new parent.

Project rename is the same transaction with a directory prefix: the project manager moves
`<parent>/<oldName>` to `<parent>/<newName>` and announces it with both locations, and every
editor under the old location is remapped.

### 2.2 Delete (file, directory, project removed with its directory)

1. **Before** touching the disk, ask the editor service to prepare the removal for the selected
   paths. For every editor under them, a dirty editor gets a Discard/Cancel prompt (never Save,
   because the file is deleted immediately after approval); a Cancel aborts the whole operation.
   Clean and read-only editors need no prompt.
2. Delete on disk (never recurse through a symlink).
3. Close the affected tabs, then refresh the tree.

The prompt-first order keeps a Save from writing into a file that is being deleted. Because the
prompts are asynchronous, the delete command is asynchronous as well; it finishes in a callback
and tolerates the view being destroyed meanwhile.

### 2.3 Move and copy

- Move is a rename with another parent: disk first, then `remapPaths(source, target)`, then
  refresh both parents.
- Copy creates new paths only; no editor is affected.

### 2.4 Create file or folder

Creating a file or folder does not touch existing editors. A newly created file that is opened
afterwards goes through the normal `openFile()` path.

## 3. The seam: a path-change sink

The project side does not learn about editor classes, and the editor side does not learn about
project operations. `SuPathChangeSink` carries the boundary:

```cpp
// core/contracts/SuPathChangeSink.h — implemented by SuEditorService, used by the project tree
class SuPathChangeSink
{
public:
    virtual ~SuPathChangeSink() = default;

    /// Asks the owners of @p paths to accept their removal. Calls @p done exactly once; false
    /// cancels the filesystem operation.
    virtual void prepareRemoval(const QStringList& paths, std::function<void(bool)> done) = 0;

    /// The paths moved on disk; @p oldPath is a file or a directory prefix.
    virtual void pathsMoved(const QString& oldPath, const QString& newPath) = 0;

    /// The paths were removed; close what is left.
    virtual void pathsRemoved(const QStringList& paths) = 0;
};
```

- `SuEditorService` implements it: `prepareRemoval` runs the close-style prompts, `pathsMoved`
  delegates to `remapPaths()`, and `pathsRemoved` to `closeEditorsUnder()`.
- `SuProjectView` takes the sink through `setPathChangeSink()`; the creator injects the editor
  service, exactly as it wires `fileActivated` to `openFile()`.
- The project tree's filesystem code lives in `SuProjectFileOperations` (`core/project`), not in
  `SuProjectViewPrivate`. It performs rename, remove and move with a sink and no dialogs; the
  view keeps the dialogs and the refresh. A headless test drives the operations class with a fake
  sink.

A separate `SuProjectResourceSink` carries the same events plus creation to build-file
synchronizers and include rewriters; see the project build-file and include-sync design documents.

## 4. Editor-side behavior

| Where | Behavior |
|---|---|
| `SuDocument` | `setPath(newPath)` changes the path without reading or writing, re-arms the watch, keeps modified/BOM/newline/read-only state and emits `pathChanged`. `isMissingOnDisk()` reports a file that disappeared. |
| `SuEditor` | `fileMoved(newPath)` updates a path/title/tab and publishes the path-change topic; `SuTextEditor` implements it. |
| `SuTextEditor` | A missing file is reported when the tab is closed: Save As / Close Without Saving / Cancel, for clean and dirty buffers. Until then the buffer is untouched. |
| `SuEditorService` | `remapPaths(old, new)`, `prepareRemoval(paths, done)`, `closeEditorsUnder(paths)`; implements `SuPathChangeSink`. |
| `SuProjectManager` | `projectRelocated(oldLocation, newLocation)` is emitted with `projectRenamed`; the view creator connects it to the sink. |

Close mechanics: after a successful removal the service calls `canClose()` on each affected
editor (it answers synchronously because the buffer is clean or was saved/discarded in the
prepare step) and removes the tab with `QcwTabFolder::removeTab`. Tabs are found through the
window, as `SuTextEditor` already does.

## 5. External changes

- Open files keep `SuDocument`'s watch: clean reload, dirty prompt, missing report. A missing
  file is not a prompt on the spot; it is reported when the user closes the tab, which offers
  Save As.
- A file renamed *outside* the application cannot be paired into an old/new path by the watcher;
  the editor sees the old path disappear and reports it. The buffer is kept; the user can Save As.
  This is a limitation, not a lost buffer.
- The project tree watches loaded project directories (`SuProjectModel`) and refreshes the
  affected node; it does not infer renames either.
- Rule: in-app operations remap paths; external operations report. The two do not both try to
  repair the same event.

## 6. Failure and edge cases

- Rename fails on disk → no editor change and no refresh beyond the failure message.
- Delete: the sink vetoes the removal (Cancel) → abort before deleting; the file and tab stay.
- A directory delete with several dirty editors prompts per editor in tab order; Cancel in any
  prompt aborts the whole delete.
- Symlinks: delete the link, never its target; remap only exact/prefix paths, never through a
  symlinked directory.
- Editors in other windows: the service tracks per process, so all windows are remapped/closed.
- Documents without a path are never affected.
- The view may be destroyed while a delete prompt is open: the operation continues only on a live
  view, or aborts and leaves the file untouched (the disk was not touched before the prompt).

## 7. Rules

1. Closing a project keeps its editors open; the files remain on disk and no buffer is lost. Only
   removing a project *with* its directory closes tabs (after the prompts).
2. Deleting a directory with several dirty editors prompts once per editor, in path order; a
   Cancel in any prompt aborts the whole removal.
3. A file that disappeared from disk is announced when the user closes its tab, with Save As /
   Close Without Saving / Cancel, whether the buffer is dirty or clean. The prompt stays out of
   the way until then.
4. New File creates the file and opens it in the editor; New Folder only creates.
5. The project side talks to the editor service through `SuPathChangeSink`; `SuProjectView`
   does not include editor headers.
6. Cut + Paste and drag-drop both move files, and open files follow.

## 8. Testing

- `gusu_project_file_operations_test`: rename/move/remove against a temporary directory with a
  recording fake sink — no widgets, no dialogs.
- `gusu_editor_lifecycle_test`: `setPath` semantics (buffer, modified, BOM/newline, watch),
  `remapPaths` for files and directories, `closeEditorsUnder` on clean editors, and
  `fileMoved` title/tab/topic updates.
- `gusu_editor_service_test`: remap through a real window and tab (path, title, dirty marker) and
  a close after a fake removal.
- Project rename: a headless test over `SuProjectManager::rename` plus the `projectRelocated`
  signal payload; the tree and the editor are wiring on top of it.
