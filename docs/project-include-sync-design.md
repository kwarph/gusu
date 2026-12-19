# Project Header Rename and Include Synchronization

## Scope

Renaming a header from the C/C++ project tree rewrites `#include` directives in the open
projects (plus the project that owns the renamed header) that resolve to the old header. The
header rename is already committed to disk when the rewrite runs; a failure in the rewrite
never rolls the rename back.

## Contracts and wiring

- `SuProjectIncludeSync` (`core/project`) is an eager `SuService` with `pathsMoved(old, new)`.
- `SuProjectFileOperations` reports every rename/move to its optional include sync after the
  editor and build-file sinks. It does not know C++ include syntax.
- `gscppeditor` registers `SuCppIncludeSync` Eager. `SuCppProjectViewCreator` injects it with
  `SuProjectView::setIncludeSync()`. The Rust project view has no include synchronizer.
- `SuCppIncludeUpdater` owns the matching and rewriting. `SuCppIncludeSync` supplies the open
  project roots and excludes every configured build directory from the scan.

## Matching

Only files with a C/C++ source or header suffix are scanned; `.git`, `.cache`, `.gusu` and build
output directories are pruned. Open editors provide their current buffer instead of the disk
text.

An include is a candidate only when its basename is the old header's basename, so the rewrite
replaces just that basename and preserves the rest of the path and the `"..."`/`<...>`
delimiters. It matches when the path resolves to the old header through:

1. the including file's directory,
2. a project root (or an ancestor up to that root), or
3. a project-relative suffix (for example `foo.h` against `include/foo/bar.h`).

The suffix fallback is skipped when a candidate resolves to a different existing header, so a
same-named header in another directory is not silently rewritten. Only project roots that
contain the including file participate in that candidate lookup; a same-named header in a
different open project must not make the include ambiguous. A move to another directory is
deliberately not handled; changing a path prefix needs a different resolver.

## Editing

Matches become `SuSearchMatch` entries and go through `SuSearchResultApplier` in best-effort
mode. Open editors receive the edit in one undo block and are saved, closed files keep their BOM
and CRLF/LF convention, and every saved file feeds the existing language-service watched-file
and clangd refresh path. A stale or unwritable file is skipped rather than corrupting the file.

## Tests

`gusu_cpp_include_updater_test` covers suffix, file-relative, project-root and angle includes,
comments, spacing, BOM/CRLF, excluded build directories and a same-named local header.
`gusu_project_file_operations_test` verifies rename/move notify the include sync, and
`gusu_cpp_editor_plugin_test` verifies the service is registered and started.
