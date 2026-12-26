# gusu Console Design

Audience: gusu core and plugin developers.

Related documents: `docs/editor-design.md` (the viewer the console reuses),
`docs/run-design.md` (Run service and page lifecycle), and `AGENTS.md`.

## 1. Shape

The console is a view over an in-memory document, not an editor:

| Piece | Where | Role |
|---|---|---|
| `SuConsole : QcwView` | `core/common` | Read-only, append-only output view: `append()`, `clear()`, `text()`, find actions and the optional top-right Stop/Clear/Word Wrap toolbar. |
| `SuPlainTextViewer` | `core/editor` | The text surface over a `QTextDocument` (via the `SuTextViewer` interface). |
| `SuFindBar` | `core/editor` | The find strip; the console shows it in find mode only. |
| `SuFindController` | `core/editor` | Matching, next/previous and the status line for one viewer + bar. |

`SuBuildConsole : SuConsole` in `plugins/console/buildconsole` is only the build wiring: it
clears the console when a build prepares, appends the output, reports a rejected request through
`errorOccurred()` and announces the result.

`SuRunConsoleHost : QcwView` in `plugins/console/runconsole` owns one Run host tab per window;
each page is a `SuRunConsole : SuConsole` wired to one run id. The host owns the page toolbar and
the run console adds a stdin input row while a normal run is active.

`SuVcsConsole : SuConsole` in `plugins/vcs/console` is the same shape for network-facing Git
commands (fetch/pull/push): it clears on the service's `remoteStarted`, appends Git's raw
stdout/stderr (carriage-return progress updates become separate lines), and announces completion
or failure from `remoteFinished`. It has no Stop, so the shared toolbar's Stop stays
disabled. The command is also registered in the Processes view and the status bar through
`SuProcessRunner`'s process metadata.

`SuDebugConsoleView : SuConsole` in `plugins/debug/debugconsole` is the debugger console: adapter
messages, evaluate results and a REPL input line evaluate in the selected frame; its Stop action
is wired to `SuDebugService::stopSession()`. Debuggee stdout/stderr goes to the Run console page,
not here.

### Run console: one host tab, one page per process

The full run design, including executable collection, `SuRunService` and page lifecycle, is in
[`docs/run-design.md`](run-design.md).

The run feature does not create one top-level Bottom tab per process. It adds one **Run
host** view (`SuRunConsoleHost : QcwView`) whose content is a local `QcwTabFolder`; each page
is a `SuRunConsole` (a `SuConsole` wired to one run id). The host owns the top-right
Run Again/Stop/Clear/Close Page/Word Wrap toolbar and applies it to the selected page; the inner consoles
do not contribute their own top-right toolbar. The folder is deliberately not used for docking: the
host disables MRU order, tab movement, tab detaching and dropped tabs, so the folder is only a
tab bar for the host's ordered page history. The tab icon is a status dot: green while the
page's process runs, gray after it finished.

The run service delivers **run-id-scoped** state, output and finished events. Each page
filters for its own run id; Stop maps to `terminate(runId)`; Clear only clears that page.
Build and run remain independent services and may run at the same time. The build service runs
one active build for the workspace: a request while one is active is rejected with an error
rather than queued, and the build console's Stop targets that active build.

A normal run page shows a bottom stdin input row while its process is running; Enter sends the
line to `SuRunService::writeInput(runId)` and the row is disabled otherwise. The host also
creates one debuggee page on demand for a debug session; debuggee stdout/stderr is appended
there and its input row stays hidden.

Reuse follows a run-configuration key (project, canonical executable path, configuration,
arguments, working directory and relevant environment), not just the target name:

- only a **finished** page the user has not closed is reusable; the most recently created one wins;
- a second run with the same key while one is running opens a new page/tab (`gusu_cpp`,
  `gusu_cpp (2)`);
- reusing a page clears its old output before the new run (the same policy as Build's
  `Preparing`);
- closing a page removes it from the reuse pool; finished pages are capped at ten and the oldest
  finished page (preferring a page that is not on screen) is retired when the cap is exceeded;
- the host is per window; reuse does not cross windows.

Closing semantics are the same shape as closing an editor:

- closing the host tab asks for confirmation when any page is active; closing an individual
  active page asks for confirmation ("The program is still running. Terminate it and close the
  page?"); both default to **Cancel**;
- a confirmed close terminates the affected run id (or every active run when the host closes)
  through the run service, then removes the page/host;
- a finished page closes without a prompt;
- the host uses `QcwView::canClose()` for the asynchronous host-close flow; the inner
  `QcwTabFolder::tabCloseRequested` path owns the per-page prompt;
- if the run finishes while the prompt is open, closing does not send a second terminate;
- run consoles and processes are not restored after an application restart; the restored host
  starts with no pages.

The view puts the find bar above the viewer, gives the viewer the editor font and tab width
(through `SuEditorSettings::applyTo()`) and follows the editor Word Wrap setting, and owns a
plain `QTextDocument`. It does
not use `SuDocument` or `SuTextEditor`: those carry file semantics (path, encoding, save/save-as,
dirty state, external-change watch, tab actions, close prompts, session restore, language hooks),
none of which an output pane has.

The viewer must be destroyed before the document it shows; the console's private state
deletes them in that order in its destructor even though both are its children.

### Construction and translation

The constructor allocates the private state but builds no widgets. The creator calls
`setupUi(bool withToolBar)` after construction: the build and VCS consoles and the debugger
console use `setupUi(true)`, and each run page uses `setupUi(false)` because its host owns the
page toolbar. The split is a lifecycle requirement, not a style choice: `setupUi()` ends with the
virtual `retranslateUi()`, and a
virtual called from a constructor dispatches to `SuConsole::retranslateUi()` rather than to a
subclass override, so an override would never see its first translation. `postSetupUi()` is
the subclass hook that runs after the shared widgets exist and before that first translation.

## 2. Output policy

`append()` inserts at the end of the document through its own cursor (it never moves the
reader's cursor or clears a selection), and scrolls to the last line only when the viewport was
already at the bottom. Scrolling back through a running build therefore stays put; new output
follows only while the reader is at the end.

The build console clears on `SuBuildState::Preparing`, which keeps one build's output in the
console instead of an unbounded session log.

## 3. Top-right toolbar

When created with its own toolbar, `SuConsole::topRightToolBar()` contributes three icon-only
actions (tooltips carry the labels):

| Action | Object name | Behavior |
|---|---|---|
| Stop | `consoleStop` | Starts disabled; a producer enables it with `setStopEnabled(true)` while it has a process to terminate. Triggering emits `stopRequested()`; the producer decides what that means. |
| Clear | `consoleClear` | Calls `clear()` immediately. It never stops a running process; a producer that keeps writing after the clear simply appends again. |
| Word Wrap | `consoleWordWrap` | Checkable; mirrors and writes `gusu/editor/wordWrap`, so every open console follows it immediately. Toolbar-less run pages get the equivalent action from their host. |

`SuBuildConsole` tracks the `buildId` of the active state from
`SuBuildService::stateChanged` (Queued/Preparing/Configuring/Building/Cleaning/Installing),
enables Stop while that build runs, and connects `stopRequested` to
`SuBuildService::cancel(buildId)`. Stop disables itself as soon as the cancel is requested and
again on `finished`, so a double click cannot send a second cancel. While the build is active
its Stop icon is painted with the same fixed red the Run console uses (`0xe5484d`); the palette-
tinted icon returns as soon as it is disabled. The run host owns its own toolbar actions, and
the debugger console wires Stop to the debug service's session stop.

## 4. Context menu

`SuTextViewer::createContextMenu()` builds the text surface's standard menu (undo/redo,
clipboard, select all) and emits `contextMenuAboutToShow(QMenu*)` before returning it; the
caller owns the menu. `SuPlainTextViewer` fills the standard actions with codicons
(`discard`/`redo`/`screen-cut`/`copy`/`clippy`/`trash`/`list-selection`) and shows the menu from
the wrapped edit's `contextMenuEvent()`.

The signal is the injection point. `SuConsole` connects to it and appends Find, and (when it
owns Stop/Clear) Stop and Clear after a separator, so right-clicking the output offers the
console actions alongside the clipboard entries. A host that only needs the actions can call
`createContextMenu()` and inspect the returned menu without showing it.

## 5. Find

`Ctrl+F` (the `QKeySequence::Find` action on the view) shows `SuFindBar` and seeds its pattern
from a single-line selection. `SuFindController` recomputes the matches 150 ms after the
pattern, an option or the document changes, and caps the list at 20 000 matches. Enter and
Shift+Enter in the pattern field drive next/previous; F3 and Shift+F3 work through the view's
actions; Escape closes the bar and drops the matches. The status line reports the match count,
`No results`, or `%1 of %2` while walking the matches.

Matching is a literal substring search by default; the Regex toggle compiles the pattern as a
single-line `QRegularExpression`. Match-case and whole-word still apply in both modes, and an
invalid pattern reports `Invalid regular expression`. Two details matter:

- `QTextDocument::find()` applies **its own** case flags: without
  `QTextDocument::FindCaseSensitively` it matches case-insensitively even when the expression is
  case-sensitive, so the option travels in the flags, not only in the regular expression.
- The console is read-only, so its find bar hides the replace toggle. The shared controller
  still performs Replace for writable viewers.
- A read-only console still navigates with the keyboard. Qt 6's
  `QPlainTextEdit::setReadOnly()` narrows the interaction flags to `TextSelectableByMouse`,
  which also disables Home/End/Ctrl+Home/Ctrl+End; `SuPlainTextViewer::setReadOnly(true)` puts
  `TextSelectableByKeyboard` back, so the caret moves and the end keys reach the document
  boundaries while edits stay rejected.

## 6. Viewer additions

The console uses three viewer primitives: word wrap, scrolling to the end without moving the
text cursor, and a "was the reader at the bottom?" test. They are part of
`SuTextViewer` (`setWordWrap()`, `scrollToBottom()`, `isScrolledToBottom()`) rather than
`QPlainTextEdit` casts, so another presentation can implement them.

The viewer supplies two defaults: one that is never given a font starts on
`QFontDatabase::systemFont(QFontDatabase::FixedFont)`, and the current-line highlight
(`setCurrentLineHighlighted()`) is off until a consumer asks for it.
`setupUi()` then applies `SuEditorSettings` (font + tab width + word wrap) on top and subscribes to
`app/gusu/editor/settingsChanged`, so a console opened after the setting change, or already
open, keeps the same code font and wrap choice as the editors. Line numbers and the overview
ruler remain editor-only.

## 7. Tests

`gusu_console_test` covers append/clear/text, the Stop/Clear/Word Wrap toolbar (initial Stop state,
producer enablement, the `stopRequested` signal and Clear), the hidden find bar, selection
seeding, match count and status, next/previous including wrap-around, case-sensitive and
whole-word matching, that finding does not modify the output, and that the console follows the
editor font, tab width and word wrap (including live settings changes).
`gusu_search_plugin_test` covers the real Build console: a running build enables Stop, Stop
cancels the active `buildId`, the action disables itself, and Clear empties the output.
