# Version control

gusu contains a Git client for local repositories and remote operations. The Git executable is
configured on the **Version Control > Git** preferences page; the VCS service is optional, and
the IDE continues to work without it.

## Status and changes

Open a repository in the Project view to see status decoration on files and folders. The
**Changes** view lists modified, added, deleted and untracked files (as reported by Git), with
staged and unstaged state. Selecting a change opens a side-by-side or unified diff in the shared
diff view; the diff highlights additions, deletions and changed lines. Diff and history sides
decode files with the project path encoding rules, so legacy-encoded files compare as text.

Use the Changes view's actions to stage, unstage, revert a hunk/file or stage all. The diff
viewer is shared with History, so the same navigation and highlighting apply.

## Commit, history and branches

The commit area takes a commit message and commits the staged changes; **Amend** is available
for the last commit. The **History** view shows commits and changed files; selecting a commit
opens its diff, and **Open This Version** opens a read-only snapshot editor for a file (the
snapshot is not the working file). Branch and tag actions live in the **Vcs** menu and the
repository bar. Checkout, branch creation, merge, rebase, stash, and remote operations use the
configured Git executable; progress and raw output stream to the VCS console and the Processes
view.

Remote operations (Fetch, Pull, Push) use the same credential and SSH configuration as Git in a
terminal. **Vcs > Pull Mode** chooses Fast-forward only, Merge or Rebase per project;
the workspace default is used when a project has no override.

## Stash and conflict handling

Stash create/apply/pop/ drop actions are available from the Vcs commands and the Changes view.
Merge and rebase conflicts are handed to Git and reported in the VCS console; resolve them in an
external tool or the diff view, stage the resolved files and continue the operation. The IDE does
not invent a conflict-resolution strategy for you.

## Snapshot and decoration boundaries

Editor VCS decoration and Project decoration are connector plugins: Core VCS owns the service
and UI, while the Project view and editor painters consume decorated roles. The Changes view and
History view are optional plugins, so a deployment without them still offers the VCS service to
the rest of the IDE.
