# CMake Editor Design

Scope: text editing, syntax highlighting, folding, Outline and snapshot highlighting for
`CMakeLists.txt` and `*.cmake`. Not in scope: completion, formatting, structured target/config
editing, `CMakePresets.json`.

Related: `docs/syntax-highlighting-design.md` (tree-sitter infrastructure and the capture
vocabulary), `docs/editor-design.md` (editor layering), `docs/folding-design.md`,
`docs/outline-design.md`, `docs/project-cmake-sync-design.md` (the same plugin also owns the
build-file synchronizer), `AGENTS.md`.

## 1. Why a separate language plugin

CMake is a language with its own grammar, queries and editor behavior; it is not C/C++ and must
not be smuggled into `gscppeditor`. Following the C++ plugin shape:

```text
plugins/languages/cmake/gscmakeeditor    one plugin target
  SuCmakeEditorCreator                   file type + view type + snapshot provider
  SuCmakeEditor : SuTextEditor           session, folding, Outline
  SuCmakeTreeSitter                      language data: grammar, queries, cap
  SuCmakeOutlineModel / ProxyModel       functions, macros and targets as rows
  SuCmakeFileModel                       CMake text model (shared with the synchronizer)
  SuCmakeProjectSync                     SuProjectBuildFileSync (docs/project-cmake-sync-design.md)
  treesitter/cmake/{highlights,folds}.scm  curated resources
```

`gusucore` links only the tree-sitter runtime; the grammar and the queries belong to the
plugin, exactly as for C++.

## 2. File identity

`SuFileTypeRegistry` resolves a path by exact file name, then by the longest registered suffix
(case-insensitive; an extension may contain dots, so `cmake.in` is a suffix of its own), and
for extension-less files by a content probe. Neither suffix nor probe claims `CMakeLists.txt`:
its suffix is `txt`, and the probe never runs for a suffixed path. `SuFileType` therefore
gains a **file-name** dimension:

```cpp
struct SuFileType
{
    QString id;
    QStringList extensions;   // "cmake", "cmake.in"
    QStringList fileNames;    // "CMakeLists.txt" — exact, case-sensitive basename
    // contentScore (content probe)
};
```

Resolution order becomes: exact file name -> longest registered suffix -> extension-less
content probe. The registry tests cover the order, compound suffixes and re-registration. The
dimension is general (`meson.build`, `Makefile` and `Cargo.lock` use the same field), so it
lives in core, not in the plugin.

The plugin registers:

| Field | Value |
|---|---|
| id | `cmake` |
| name | `CMake File` |
| extensions | `cmake`, `cmake.in` |
| fileNames | `CMakeLists.txt` |
| editor | `gusu.SuCmakeEditor` |

`CMakePresets.json` is not a CMake build file: with the JSON plugin installed it opens in
the JSON editor, not `SuCmakeEditor`. `*.cmake.in` files
open in the CMake editor, but they are templates: `isCmakeBuildFile()` limits
save-triggered configure to `CMakeLists.txt` and `*.cmake`.

## 3. Language data

`suCmakeTreeSitterLanguage()` returns an `SuTreeSitterLanguage` with:

| Item | Value |
|---|---|
| id | `cmake` |
| grammar | vendored `tree-sitter-cmake` v0.7.6 (MIT), target `treesittercmake`; local scanner patch (initial state is not `BRACKET_ARGUMENT_OPEN`) |
| `highlights` | curated, predicate-free query in the plugin resource |
| `folds` | upstream `folds.scm` (predicate-free) |
| `sizeLimit` | 128 KiB, the same cap as C++ |
| `sourceNormalizer` | none |
| lexical fallback | none |

**No lexical fallback.** CMake files are small, and a grammar failure produces a usable ERROR
tree: the rest of the file parses after the error, so one malformed line does not disable
highlighting for the whole file.
The local scanner patch is what makes that true for a leading `@PACKAGE_INIT@` placeholder in
`*.cmake.in`: without it, error recovery could consume the entire file as bracket content. A
second coloring engine is not provided. A file above the cap opens uncolored; this is a
documented limitation.

**Predicates are not evaluated.** `SuTreeSitterHighlighter` reads capture names and node ranges
only. A language that needs to color a node by its *value* sets
`SuTreeSitterLanguage::refineCaptureRoles` and overrides
`SuTreeSitterHighlighter::refineCaptureRole()`: the engine then hands each capture its node type
and text. `gscmakeeditor` uses it for CMake's source-list vocabulary (`PRIVATE`, `PUBLIC`,
`INTERFACE`, `FILE_SET`, `TYPE`, `HEADERS`, `BASE_DIRS`, `FILES`, `SHARED`, `STATIC`, `MODULE`,
`OBJECT`, `ALIAS`, `IMPORTED`, `GLOBAL`, `UNKNOWN`, `WIN32`, `MACOSX_BUNDLE`,
`EXCLUDE_FROM_ALL`), which are plain `unquoted_argument` nodes. The hook is opt-in, so C/C++
highlighting pays nothing. The upstream CMake query depends on `#match?`/`#any-of?`/`#lua-match?` and would paint
every argument with the last predicate-guarded capture; it is therefore vendored for reference
but not shipped. The curated query has no predicates and maps onto the existing capture
vocabulary:

| Capture | Role |
|---|---|
| `function` (command name) | Function |
| `keyword` (block keywords) | Keyword |
| `string` / `bracket_argument` / `escape_sequence` | String |
| `comment` | Comment |
| `variable` (the name inside `${...}`) | Variable |
| keyword values (`PRIVATE`, `FILE_SET`, `HEADERS`, ...) | Keyword (see below) |

Known limits: built-in commands and user functions share one color; `ON/OFF/TRUE/FALSE` and
numbers are not colored; function/macro *names* are not colored; the keyword rule is value-based,
so a file or directory literally named `PRIVATE` is colored like a keyword (accepted: CMake
keywords are case-sensitive and such names are pathological).

## 4. Editor behavior

`SuCmakeEditor : SuTextEditor` is deliberately small:

- `documentOpened()` / `documentSnapshotOpened()` call `installSyntaxForDocument()`, which
  replaces the session with `SuDocumentSyntax(document(), suCmakeTreeSitterLanguage())` and
  installs `SuTreeSitterHighlighter`. No language service is attached (no LSP exists for CMake
  in this tree), so the command handlers that need one stay disabled.
- Folding is free: `SuTextEditor::setDocumentSyntax()` builds a `SuFoldingController` whenever
  the language provides a `folds` query. The fold preview tooltip reuses
  `suCmakeHighlightSnapshot()`.
- Comment toggles are CMake's `#`: `toggleLineComment()` (Ctrl+/) prefixes the selected lines
  and `toggleEndOfLineComment()` (context menu) appends `#` after their code. Both are virtual on
  `SuTextEditor` and reuse its shared line helpers for the selection, indentation and single undo
  step; the base implementation stays C/C++'s `//` for the other editors.
- **Outline** rows: `function(...)` and `macro(...)` definitions, plus `add_executable` /
  `add_library` targets and Qt's `qt_add_executable` / `qt_add_library` / `qt_add_plugin`
  wrappers (`qt6_*` spellings included; their literal source arguments become children). The
  source model rebuilds from the document text, debounced, and only while the Outline view shows
  it. The parsed `SuCmakeFileModel` is cached in the editor per document revision and shared
  with link resolution, so switching tabs or hovering a reference does not re-parse unchanged
  text. `SuCmakeFileModel` indexes line starts once, keeping large-file parsing linear. Rows
  carry no filter keys, so the generic proxy shows every kind.
- `documentSaved()` schedules a background CMake configure (see
  `docs/project-cmake-sync-design.md` §8).

### 4.1 Opening a referenced file

Ctrl+click on a reference, or Edit > Go to Definition (F12) with the cursor on one, opens the
file it names. Both go through `SuCmakeEditor::openLinkAt()`, whose resolver is
`SuCmakeFileModel::referenceAt()`; opening uses `SuEditorService::openFile()` with the editor as
the origin, so the tab lands in the editor's window like Go to Definition does for C++.

Which offsets count as references:

| Command | Reference |
|---|---|
| `add_executable`, `add_library`, `qt_add_executable`, `qt_add_library`, `qt_add_plugin` (`qt6_*` spellings too), `target_sources` | a literal source/header argument; the target name, keywords, keyword values (`CLASS_NAME Foo`) and variables are not references |
| `add_subdirectory(<dir>)` | the directory; opens `<dir>/CMakeLists.txt` when it exists |
| `include(<path>)` | a path that resolves to an existing `.cmake` file; a module name such as `include(GNUInstallDirs)` is not resolvable without the module path and is ignored |

Paths are resolved against the build file's directory and must exist on disk. Nothing is
expanded: an argument containing `${...}`, `$<...>`, `@...@` or a `;` list separator is ignored,
so a variable-driven source list simply has no links. A miss keeps the click's normal meaning
(caret placement) and leaves the command disabled.

While Ctrl is held over a reference the editor draws it with the palette's link color, a single
underline and a pointing-hand cursor; moving off it, releasing Ctrl (the next move evaluates it
again), leaving the viewport or scrolling clears the feedback. The owner key is
`cmake/link-hover`, so the decoration never collides with search or diagnostics overlays.

## 5. Snapshot highlighting

`SuCmakeEditorCreator` implements `SuSyntaxHighlightProvider`, so the diff view, the History
view and the fold preview color CMake text through `suCmakeHighlightSnapshot()`. The function
builds a throw-away `QTextDocument`, session and highlighter, exactly like the C++ one.

## 6. Tests

| Test | Covers |
|---|---|
| `gusu_file_type_registry_test` | exact file-name match wins over suffix, suffix over probe, re-registration |
| `gusu_cmake_editor_plugin_test` | the real plugin: `CMakeLists.txt` and `*.cmake` open in `SuCmakeEditor`, a `.txt` file does not; command/keyword/variable/string/comment roles; fold ranges for `if`/`function`/`macro`; snapshot provider colors text; file with a parse error opens |
| `gusu_cmake_file_model_test` | the model below (shared with the synchronizer) |
| `gusu_cmake_sync_test` | the synchronizer (see its design doc) |

The editor tests use the deployed plugin directory and `QT_QPA_PLATFORM=offscreen`, like
`gusu_cpp_editor_plugin_test`. No test needs a real `cmake`; the synchronizer's integration test
does, and returns 77 when the tool is missing.

## 7. Design rationale

1. One plugin target for the CMake language (editor + file model + synchronizer) rather than two
   plugins that would have to link each other or duplicate the parse.
2. The grammar is vendored under `thirdparty/tree-sitter-cmake/`, same layout as
   `tree-sitter-cpp` (generated `parser.c`, `scanner.c`, `tree_sitter/parser.h`, upstream
   queries for reference).
3. The highlights query is curated in the plugin rather than shipped from upstream: the engine
   does not evaluate query predicates (see §3).
4. Folding and the highlighter read the same syntax session; the Outline and link resolver
   share one cached `SuCmakeFileModel` per document revision, so neither hover nor tab
   switching re-parses unchanged text.
5. No completion: there is no in-process CMake language service, and an external
   `cmake-language-server` would require an LSP client for build languages.
6. No formatting: `cmake-format` is an external Python tool; the editor does not invoke it.
