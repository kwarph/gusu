# Workspace and projects

## Workspace basics

gusu runs one workspace per process. The workspace owns the project list, window layout, recent
state and a lock file so two processes do not open the same workspace at once. Start a specific
workspace with:

```bash
gusu_cpp --workspace my-workspace
gusu_rust --workspace my-workspace
gusu_python --workspace my-workspace
```

The Rust product uses the same workspace model and the same project types; language and view
plugins for the Rust product live in its own `plugins` directory. Switching workspaces at runtime
is not supported; start a new process instead.

## Creating or adding a project

Use **File > New Project...** and choose a project type. The wizard recognizes an existing
project when the selected directory already contains gusu project data or the type's marker file
(for example `CMakeLists.txt`), and adds it instead of overwriting it.

Supported project families are:

- CMake;
- Meson;
- Make;
- Cargo (Rust);
- Python (`pyproject.toml`, `requirements.txt` or existing Python files).

Each compiled family has its own build-system preferences and project-level settings. For
example, a CMake project can choose a generator, compiler toolchain and build directory; a
Cargo project uses the selected Rust toolchain and Cargo profile. A Python project chooses its
interpreter in the status bar and exposes no build-configuration settings.

## The Project view

The **Project** view is the tree for the current workspace's projects. Its toolbar offers
Expand All, Collapse All, **Project Filters...** and **Link with Editor**. Link with Editor
expands the active editor's parents, selects the file and scrolls it into view; it is on by
default and can be toggled.

The filter bar and **Project Filters...** hide rows without removing files from disk. The
built-in filters are:

- dot folders;
- dot files (`.gitignore`, `.clang-format`, `.clangd`, and similar files);
- build output under a project root;
- compiled artifacts;
- Python caches and environments (`__pycache__`, `*.pyc`, `*.pyo`, `.venv`, `venv`,
  `.mypy_cache`, `.ruff_cache`, `.pytest_cache`);
- custom glob patterns.

All built-in filters start **off** in the C/C++ and Rust project views; the Python project view
enables **Python caches and environments** by default. The filter state is per Project view, so
two views in the same window can show different trees. A case-insensitive custom glob such as
`*.log` hides matching files; a single leading or trailing `*` and `?` are supported without
expensive regular-expression matching.

## Project actions

Select a file or directory and use the context menu:

| Action | What it does |
|---|---|
| Open | Opens the file in its default editor; for multiple selected files, Enter opens every selected file |
| Open With | Offers **Text Editor**, the detected editor (when different), **System Editor**, and **Other...** |
| New File... / New Folder... | Creates an entry in the target directory and opens a new file in the appropriate editor |
| Add Existing Files... | Adds files to the project and (where supported) synchronizes the build file |
| Manage Project Files | Toggles automatic CMake/Meson source-list synchronization for the project |
| Rename... | Renames one entry; open documents follow the new path |
| Delete | Removes the selected entries; dirty buffers are prompted with **Discard/Cancel**, never Save, because the path is immediately deleted |
| Cut / Copy / Paste | Moves or copies entries, including directories |
| Project Filters... | Opens the filter editor described above |
| Open in File Manager | Opens the containing directory in the system file manager |
| Project Info... | Shows the project name, type, location, settings file and open/closed status |
| Properties... | Opens the project's build, language and toolchain settings pages |
| Open Project / Close Project | Opens or closes the project in the workspace |

Dragging local files onto the Project view imports or moves them. Dropping local files on the
shared editor area copies them and opens them as editor tabs.

## Open With and editor choice

The default editor comes from the file-type registry. For a file whose default is not what you
want (for example an extensionless YAML configuration such as `.clang-format`), use **Open
With**:

- **Text Editor** opens the generic editor;
- the detected editor is the default language editor when it differs from the generic editor;
- **System Editor** hands the file to the operating system;
- **Other...** opens a filterable dialog containing every text editor plus the detected viewer
  for the file.

Binary-only viewers such as the image viewer are not offered for unrelated text files. Choosing
another editor for an already-open file asks the normal close question first, closes the old tab
and creates the requested editor.

## New-file helpers

**File > New** can create C++ class, header and source files with a configurable naming style and
license header. The C++ file-header and file-template text are editable from the C/C++ preference
pages. The naming settings control the source/header suffix and the pairing style used by
`Ctrl+Tab` and the C++ header/source commands.

## Build-file synchronization

For CMake and Meson projects, the IDE can keep the build file's target source list in step with
created, renamed, moved and removed project files. It only edits a target when the target and
its source arguments are literal or can be resolved safely; variables, generated lists and
multiple ambiguous targets are refused and reported instead of being guessed. Use **Manage
Project Files** to turn the automatic behavior on or off, and **Add Existing Files...** for a
manual addition. Make projects do not have a portable source-list model and are not synchronized
by this feature.
