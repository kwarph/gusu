# Shared-folder welcome page

The shared-folder placeholder is `SuWelcomePage` (`core/workbench/SuWelcomePage.*`).
`SuWindow::createSharedFolder()` installs it with `QcwTabFolder::setPlaceholder()`, so it fills
the central area while no editor or view occupies the shared folder. Opening a tab hides it;
closing the last tab brings it back.

## Layout

- **Header:** the gusu icon, `Welcome to <application display name>` and the product summary
  supplied by `SuWindow::welcomeSummary()`. The C/C++, Rust and Python profile windows override
  that summary, so the same page names the right product without the page knowing any language.
- **Left column:** `Quick Start` with `New Project...`, `Open File...` and `Find in Files...`,
  followed by `Help` with `User Manual`, `Project Home` and `Report an Issue`. All six entries
  are flat `QPushButton`s left aligned and coloured with `QPalette::Link`; they look like links
  but keep button focus and click semantics.
- **Right column:** `Recent Files`, populated from the persistent Open Recent Files list
  (`gusu/editor/recentFiles`). A row reads `file @ directory`, carries the full path as its
  tooltip and opens through `SuWindow::openRecentFile()` on click. With no recent files the list
  shows a disabled `No recent files` row.

The header stays centred; the Quick Start/Help column and the recent-files column fill the width
below it. The page is rebuilt by `SuWelcomePage::retranslateUi()`, which
`SuWindow::retranslateUi()` calls on a language change.

## Data and command sources

- Quick Start entries read the window's command actions for
  `SuWindowActionIds::NewProjectCommand`, `OpenFileCommand` and `FindInFiles`. Labels, shortcut
  tooltips, enabled state and handlers stay single-sourced; the menu label `Project...` is
  presented as `New Project...` on this page.
- Help entries use `SuHelp::openUserManual()`, `projectUrl()` and `issueTrackerUrl()`.
- Recent files use `SuWindow::recentFiles()` and `SuWindow::openRecentFile()`, the same
  existence-checked path as File > Open Recent Files.
- The page does not show Saved Sessions or a "show on new window" checkbox; its visibility is
  the shared folder's empty state.

## Files and tests

- `core/workbench/SuWelcomePage.*`: the page, its layout and retranslation.
- `core/workbench/SuWindow.*`: placeholder installation, recent-file access and the product
  summary virtual.
- `core/workbench/SuHelp.*`: Help URLs.
- `tests/gusu_welcome_page_test.cpp`: placeholder installation, header/product summary,
  Quick Start labels, Help links, flat link styling, and the recent-files rows.
