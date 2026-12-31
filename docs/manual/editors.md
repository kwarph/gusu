# Editors

## Common editor behavior

Every editor shares the same tab, close, save, search and session-restore behavior. The active
editor shows its path in the tab title, with a dirty marker when there are unsaved changes. A
file has one tab: opening the same path again activates that tab rather than creating a second
one.

Useful everyday actions:

| Action | Shortcut / entry |
|---|---|
| Find / Replace | `Ctrl+F` / `Ctrl+H` |
| Next / previous match | `F3` / `Shift+F3` |
| Go to line | `Ctrl+L` |
| Back / forward | `Alt+Left` / `Alt+Right` |
| Previous / next edit location | `Ctrl+Alt+Left` / `Ctrl+Alt+Right` |
| Toggle comment | `Ctrl+/` |
| Add / remove block comment | `Ctrl+Shift+/` / `Ctrl+Shift+\` |
| Expand / shrink selection | `Shift+Alt+Right` / `Shift+Alt+Left` |
| Indent / outdent | `Tab` / `Shift+Tab` |
| Delete / duplicate line | `Ctrl+D` / `Ctrl+Shift+D` |
| Move line | `Alt+Up` / `Alt+Down` |
| Format | `Ctrl+Shift+I` |
| Go to definition | `F12` or `Ctrl+click` |
| Find references | `Shift+F12` |
| Rename symbol | `F2` |
| Go to header/source (C/C++) | `Ctrl+Tab` |
| Completion | `Ctrl+Shift+Space` |

Ctrl+click and F12 open a definition; Shift+F12 opens Find References in the Search Results
panel. Rename is a WYSIWYG, reference-based rename: it first shows every reference, then applies
the replacement atomically only when every file can be read and written. If a file changed
since the reference query, nothing is written.

### Preview modes (Markdown and HTML)

The Markdown and HTML editors show the source and a rendered preview. Their top-right toolbar
offers **Editor Only**, **Editor and Preview** and **Preview Only**; **Preview Only** is the
default. The chosen mode is stored with the tab. The preview is read-only and offline: it does
not run JavaScript or fetch remote resources. Markdown uses md4c and a code-host-style stylesheet;
HTML renders the document's own HTML and embedded CSS through the same static HTML view. In Preview Only mode,
or when the preview has focus, Find searches the rendered preview in its own find strip. When the
preview has focus, Ctrl+C copies the preview selection, Ctrl+A selects the rendered preview and
the preview context menu offers Copy, Select All and Find.... The preview has its own zoom,
independent of the source editor: Ctrl++/Ctrl+=, Ctrl+-, Ctrl+0, Ctrl+wheel and the context-menu
Zoom actions scale the rendered preview only. The status-bar percentage still shows the source
editor's zoom.

### Comments

Comment syntax follows the language:

- C/C++, Rust, CSS and SQL use `/* ... */` block comments; C/C++, Rust and SQL also have line
  comments;
- XML `<!-- ... -->`; HTML `<!-- ... -->`; XML and HTML have no line-comment command;
- CSS `/* ... */`; no line-comment command;
- Shell, YAML, TOML, CMake, Make and Meson use `#` line comments;
- strict JSON has no comment command;
- SQL uses `--` and `/* ... */`.

The editor's context menu and the Edit commands are language-aware; a command that would
produce invalid syntax is not offered.

### Theme and font

Editor colors come from the selected editor theme and the UI palette. Changing the appearance
or editor theme updates open editors immediately. The current line highlight, problem underline
and gutter markers use the semantic color roles described in the preferences pages.

### Large files

Text above the syntax engine's 128 KiB limit opens without tree-sitter parsing. Some languages
have a viewport-driven lexical fallback (C/C++, Rust, Python, JSON, YAML); XML, HTML, CSS, Shell, CMake
and Meson currently open such files as plain text. Folding falls back to approximate
brace/comment ranges where the language uses braces and indentation ranges for the
indentation-oriented formats. Global Fold All, Unfold All and Fold Comments commands are
disabled above 20,000 blocks, but local fold markers still work.

Documents above 32 MB open read-only. Files that cannot be decoded with their encoding also open
read-only with an explanation; use **Encoding > Reopen with Encoding** from the editor context
menu to try another encoding. Saves preserve the detected encoding, BOM and CRLF/LF convention.

The editor supports UTF-8, UTF-16/UTF-32, Latin-1, the system locale codec and common legacy
encodings (GBK/GB18030, Big5, Shift-JIS, EUC-JP, EUC-KR and others). The status bar shows the
current encoding and line ending. **Encoding > Save with Encoding** writes the buffer in another
encoding immediately, and **Encoding > Convert to Encoding** changes the encoding for the next
save. New-file defaults (encoding, UTF-8 BOM and line ending) are under **Preferences > Editor**;
a project can override the encoding and add ordered **Path encoding overrides** under its
**File Encodings** project settings page. A path rule is checked before the project encoding;
rules use project-relative globs, the first match wins, and a BOM or an explicit **Reopen with
Encoding** still takes precedence.

### Language services

The C/C++ editor connects to clangd and the Rust editor connects to rust-analyzer. When the
server is available, you get diagnostics, completion, hover, definitions, references, Outline,
Workspace edits, code actions, rename and formatting. Language services are attached only to
files they can analyze; a missing server leaves the editor usable as text.

C/C++ has an optional **format on save** switch under **Preferences > Editor > C/C++**; it is off
by default. SQL has a built-in project-local DDL index for keyword/function/table/column
completion, hover and Definition jumps on `.sql` files. It does not connect to a database.

### Python

A Python editor shows **Run Current File** and **Debug Current File** at the top right and in its
context menu. They use the interpreter selected in the product's main toolbar and the same Run
console as the rest of the IDE; a modified buffer is saved first. Saved configurations (script
or module, arguments, working directory, environment) live in the **Run Configurations** view and
are listed in the Run menu. Python has no Build menu or Debug/Release configuration. See
[Build, run and debug](build-run-debug.md#python-projects).

Enter inside a single- or double-quoted Python string (including `r`, `b`, `f`, `u` and combined
prefixes) closes the first literal, adds a backslash line continuation and opens a second literal
on the next line at the same column, so the value is unchanged and the result is valid outside
parentheses too. Triple-quoted strings, f-string interpolation expressions and `#` comments keep
the normal newline behavior.

Folding markers appear on function and class headers, and on `if`/`elif`/`else`, `for`, `while`,
`with`, `try`/`except`/`finally` and `match`/`case` clauses. Folding a Python suite hides the
whole suite, including its last statement; folding a bracketed collection leaves its closing
bracket visible. A `try` fold hides only the `try` body; `except` and `finally` stay visible and
fold independently. The same applies to `if`/`elif`/`else`.

Consecutive `#` comments form one foldable paragraph when there are at least three lines; two
lines or fewer stay unfolded. A standalone multiline triple-quoted string expression (a module,
class or function docstring) folds as a comment block that keeps only its first line. Strings
assigned to variables or passed as arguments are not treated as comments.

**Format** (`Ctrl+Shift+I`, also in the Edit menu and main toolbar) runs Ruff or Black on the
current Python file when one is installed (the selected interpreter's environment, then PATH,
then uvx); Ruff is preferred and Black is the fallback. Without an external formatter it falls
back to the language server's `textDocument/formatting` support. The formatter and its
executable override can be chosen under **Preferences > Language Service > Python > Python
Tools**.

### Open With

The Project view's **Open With** menu is the escape hatch when the default editor is not what
you want. **Other...** shows every text editor in a filterable list; selecting an editor asks
the normal close confirmation for an already-open file. See
[Workspace and projects](workspace-projects.md#open-with-and-editor-choice).

### Vim mode

Enable **Edit > Vim Mode** or the main-toolbar toggle. Vim mode starts in normal mode and supports
normal/insert/visual modes, motions and counts, text objects, registers, marks, macros, search,
`:w`, `:q`, `:wq`, `:e`, `:saveas`, ranges and substitutions. It is off by default. The full
key list is in [Preferences and key bindings](preferences-keybindings.md#vim-mode).
