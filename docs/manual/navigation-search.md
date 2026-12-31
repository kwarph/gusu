# Navigation and search

## Project navigation

Use the **Project** view as the starting point. Double-click or press Enter on a file to open it,
and use the toolbar's **Link with Editor** toggle to make the tree follow the active editor.
Project filters and the view's filter bar narrow the tree without modifying files.

The **Outline** view follows the active editor where the language provides one:

- C/C++ and Rust use language-server document symbols, with a syntax-tree fallback where
  available;
- SQL uses the DDL index;
- Markdown lists headings;
- CMake uses its parsed file model;
- XML, HTML, CSS, Shell, JSON, YAML, TOML, Make and Meson do not provide an Outline.

Selecting an Outline entry moves the editor to that symbol. For C/C++ and Rust, **F4** opens the
**Type Hierarchy** view for the type at the caret.

## Editing navigation

| Command | Shortcut |
|---|---|
| Go to Definition | `F12` or `Ctrl+click` |
| Find References | `Shift+F12` |
| Open Type Hierarchy | `F4` |
| Go to Line | `Ctrl+L` |
| Back / Forward | `Alt+Left` / `Alt+Right` |
| Previous / next edit location | `Ctrl+Alt+Left` / `Ctrl+Alt+Right` |
| Switch header/source (C/C++) | `Ctrl+Tab` |

Back and Forward restore a path and line/column. Previous/Next Edit Location walk the separate
edit-position history. History is per window and is not persisted across application restarts.

## Find and replace

`Ctrl+F` opens the editor's find bar and `Ctrl+H` opens replace. `F3` and `Shift+F3` move through
the matches. The find bar supports literal and regular-expression search, case matching, whole
words, preserve-case replacement, match counts, and an invalid-regex message.
In the Markdown and HTML previews, `Ctrl+F` searches the rendered preview when it has focus.

## Find in Files

`Ctrl+Shift+F` opens **Find in Files**. The dialog searches the current project or workspace with
configurable scopes and glob filters, supports case, word and regular-expression options, and
streams results into the **Search Results** panel. The search runs on a worker thread; closing the
dialog cancels it. Search files decode with the project path encoding rules, so legacy-encoded
files are searched and replaced with their encoding preserved; a file that cannot be decoded or
looks binary is skipped. Replace in Files applies changes through the same two-phase applier as
rename: all target files are validated first and nothing is written if a file is stale,
unreadable or read-only.

Search results are a window-local session, not persisted across restarts. Find References and
Find in Files share the same panel; one replaces the other. The panel supports grouped/local
result display, result navigation and a transform field for Rename or Replace.

## Occurrences and the overview ruler

At the caret, C/C++ and Rust ask the language service for document highlights; editors without a
language service compute lexical occurrences. Matching ranges are decorated in the editor and
shown in the right-side overview ruler, together with Problems, search matches and other
markers. The ruler can be toggled from the editor preferences.

## Clipboard and macros

The editors support Find/Replace, Expand/Shrink Selection, line movement, duplicate/delete line,
comment toggling, pair insertion and paired-text selection. Vim mode adds modal editing,
registers, marks, macros, `:` commands and search; see
[Preferences and key bindings](preferences-keybindings.md#vim-mode).
