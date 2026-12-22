# Meson editor

## 1. Scope

The Meson language plugin (`gsmesoneditor`) owns:

- the exact file names `meson.build`, `meson.options` and `meson_options.txt`;
- the `gusu.SuMesonEditor` view type, built on `SuTextEditor`;
- tree-sitter highlighting and folding for those files;
- snapshot highlighting for diff/History through `SuSyntaxHighlightProvider`.

It does not provide completion, formatting, a Meson language server, or an Outline.
`meson.build` is a small declarative file; the editor reuses the shared text-editor
features (find, save, comment toggling, Vim mode) and adds only the language data.

## 2. Tree-sitter grammar

`thirdparty/tree-sitter-meson` vendors [tree-sitter-meson](https://github.com/tree-sitter-grammars/tree-sitter-meson)
v1.3.0 (MIT). The generated `src/parser.c` and the upstream `queries/highlights.scm` and
`queries/folds.scm` are checked in; `queries` are copied into the language plugin as Qt
resources so a deployment does not depend on a source tree.

The upstream queries are predicate-free. The engine maps:

| capture | role |
|---|---|
| `comment` | Comment |
| `string` | String |
| `number` | Number |
| `conditional`, `repeat` | Keyword |
| `boolean` | Builtin |
| `function` | Function |
| `variable` | Variable |
| `property` | Field |
| `operator` | Operator |

`SuMesonTreeSitter` supplies those three capture overrides; the rest uses
`suTreeSitterCaptureRole()`. There is no lexical fallback, matching the CMake editor policy:
above the shared tree-sitter cap the file stays uncoloured rather than showing a second,
possibly wrong, grammar.

## 3. Editor

`SuMesonEditor` mirrors the CMake lifecycle:

- `documentOpened()` / `documentSnapshotOpened()` install `SuDocumentSyntax` with
  `suMesonTreeSitterLanguage()`;
- `SuTreeSitterHighlighter` is the only highlighter, themed from `SuEditorThemeManager`;
- `#` is the line and end-of-line comment prefix;
- Ctrl+click on a literal path (source/header or a `subdir('dir')` argument) opens the file;
  a directory resolves to its `meson.build`. While Ctrl is held over a target it is underlined
  and shows a pointing hand, matching the CMake editor;
- the editor follows `app/gusu/editor/themeChanged` and palette changes.

No outline model is installed. `SuTextEditor` offers its generic outline (empty) and all
normal editor actions.

## 4. Synchronization

`SuProjectBuildFileSync` is one host service that acts as a router:
`suRegisterProjectBuildFileSync()` takes one backend per language, owns it, and routes
path-based calls to the first backend that claims the path. `pathsCreated/Moved/Removed`
fan out; each backend filters paths it does not understand. CMake registers
`SuCmakeProjectSync` through the same seam, so neither plugin knows about the other.

`SuMesonProjectSync` keeps the nearest `meson.build` in sync:

- only one executable/library target is accepted (`executable`, `library`,
  `shared_library`, `static_library`, `both_libraries`, `shared_module`);
- literal string sources and `files('...')` entries are editable;
- variables, lists, generated sources, multiple targets and syntax errors are refused
  rather than guessed;
- add inserts after the last source (before keyword arguments); remove drops the literal
  and its comma and refuses the last source; move replaces the literal in place;
- edits are one full-document `SuTextEdit` with `expected`, so an open buffer is one undo
  step and a concurrent external change is refused; a closed file goes through `SuDocument`;
- the project switch is `GusuProject.ini` `build/meson/manageBuildFiles` (default on) and
  is exposed by ProjectView's `Manage Project Files`; `Add Existing Files...` ignores it.

Make has no source-list concept and is intentionally outside this synchronizer. Automatic
Meson failures are not reported as Problems; explicit `addExistingFiles()` returns its reasons
to the ProjectView dialog.

## 5. Tests

`gusu_meson_highlighter_test` parses a representative `meson.build` with the vendored grammar
and checks comments, command/target functions, strings, `if`/`foreach`, keyword arguments and
booleans against the editor theme roles. Folding uses the same installed folds query.
