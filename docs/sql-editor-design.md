# gusu SQL Editor Design

Audience: gusu core and language-plugin developers.

Related documents: [`docs/language-features-design.md`](language-features-design.md) (the
`SuLanguageService` contract and completion/Outline seams), [`docs/syntax-highlighting-design.md`](syntax-highlighting-design.md),
[`docs/folding-design.md`](folding-design.md), [`docs/outline-design.md`](outline-design.md),
and [`AGENTS.md`](../AGENTS.md).

## 1. Scope

This is an **editor**, not a database client. It deliberately has no dialect setting,
connection profile, query execution, result grid, diagnostics, formatting, rename or server
process. It makes `.sql` files pleasant to read and gives them project-local DDL intelligence.

The editor provides:

- **Editing** — `.sql` file type, the `gusu.SuSqlEditor` view, tree-sitter highlighting
  and folding, SQL `--`/`/* */` comments, snapshot highlighting (diff/History), and an Outline.
- **Project-local intelligence** — `SuSqlLanguageService` under `SuLanguageIds::Sql`:
  indexes `CREATE` statements from the project's `.sql` files, provides keyword/function/table/
  column completion, hover for tables/columns, Go to Definition to the declaring DDL, and
  `textDocument/documentSymbol` for the Outline.

Out of scope: SQL dialect inference, `ALTER TABLE` merging, view-column inference, schema
validation, CTEs and full SQL scoping, syntax diagnostics, formatting, rename, references,
type hierarchy, database connections and query execution.

## 2. Plugins and ownership

| Part | Location | Responsibility |
| --- | --- | --- |
| `gsqleditor` | `plugins/languages/sql/editor` | `SuSqlEditor`, creator, syntax session, lexical fallback, Outline model/proxy |
| `gssqllanguage` | `plugins/languages/sql/language` | In-process `SuSqlLanguageService` and its `LanguageService` provider plugin |
| `treesitterSql` | `thirdparty/tree-sitter-sql` | Vendored `tree-sitter-sql` v0.3.13 (MIT, ABI 15), parser/scanner and queries |

The editor never links the provider plugin. It asks `SuServices` for the service registered
under `SuLanguageIds::Sql`, so a `.sql` file opens and edits when the provider is absent.
The service does not depend on editor code; it parses files with the shared `SuSyntaxTree`
coordinate mapper and the grammar's C API.

## 3. Editor

### 3.1 Syntax

`suSqlTreeSitterLanguage()` supplies the grammar, the upstream highlights query and a local folds
query. The upstream highlights query uses a few captures outside the shared vocabulary; the
language descriptor maps `attribute`/`storageclass`/`conditional` to Keyword, `boolean` to
Builtin, `parameter` to Variable and `float` to Number. Query-node names and the shared default
mapping are documented in `docs/syntax-highlighting-design.md`.

Folds cover the whole `statement`, `block`, `column_definitions`, `case`, `subquery`, `cte` and
SQL comments (consecutive `--` lines use the shared comment-paragraph fold). The fallback for
documents above the 128 KiB syntax cap is the shared brace/bracket scanner plus comments; SQL
has no lexical fallback folding for `BEGIN/END` statements.

SQL uses `--` for line comments and `/* ... */` for block comments. `SuSqlEditor` overrides the
shared comment toggles with `--`; `stringLineBreakMode` is `None` because SQL double quotes are
quoted identifiers, not multi-line string literals.

A stateless `SuSqlHighlighter` is the viewport fallback when the tree-sitter session is
unavailable (large files or a failed grammar). It recognizes SQL comments, quoted literals and
identifiers, numbers, keywords, common types and function calls. Multi-line block comments are
only fully recognized by tree-sitter; the fallback intentionally avoids a stateful pass for
large files.

### 3.2 Language support

`SuSqlEditor` attaches `SuLspEditorSupport` for hover, Go to Definition, completion and the
automatic `.`/identifier-prefix completion triggers. It exposes the `Go to Definition` and
`Complete Symbol` command handlers and the matching context-menu entries. There is no semantic
occurrence path: the shared lexical occurrence scan is in use because this service does not
implement `textDocument/documentHighlight`.

The Outline is `SuSqlOutlineModel`, a `SuLspOutlineModel` subclass. It requests
`textDocument/documentSymbol` only while the Outline is shown, reuses the base fingerprint/token
lifecycle, and nests table columns under their table. It has no syntax fallback: the built-in
service is the only Outline source.

Snapshot highlighting is exported through the usual `SuSyntaxHighlightProvider`; the editor
creator delegates it to `suSqlHighlightSnapshot()`.

## 4. SQL language service

### 4.1 Index

The service is idle until the first hover, completion or definition request. It chooses one
index root per request:

- when `SuProjectManager` is initialized and the requested path belongs to a project, the
  project location;
- otherwise the directory of the requested file.

The root is scanned recursively for `*.sql` (case-insensitive). Hidden directories, `build`,
`cmake-build-*`, `node_modules`, `target`, `out` and symlinked directories are skipped; a run is
capped at 2000 files. Open editor buffers are overlaid on the disk files, so unsaved DDL is
visible, and open documents outside the chosen root are added to the index.

The index is rebuilt lazily after a document opens/changes/closes, a save, or a reported on-disk
change. A document-symbol request parses only the requested file and does not rebuild the
project index.

### 4.2 Parsing

`parseFile()` builds a `SuSyntaxTree` with `tree_sitter_sql()`, walks top-level statements and
recognizes direct `create_*` children. It records:

- the object kind (`CREATE TABLE`, `VIEW`/`MATERIALIZED VIEW`, `INDEX`, `FUNCTION`,
  `PROCEDURE`, `TRIGGER`, or another `create_*`),
- optional schema and object name from the first direct `object_reference` (for `CREATE INDEX`
  the index name comes from the `column` field),
- the create node and name node as UTF-16 ranges,
- for `CREATE TABLE`, every `column_definition`: name, type words, definition text and ranges.

All positions are converted through `SuSyntaxTree::utf16PositionFromByte()` and per-file line
starts, so the service speaks the same UTF-16 `SuTextPosition`/`SuRange` contract as the LSP
providers.

### 4.3 Requests

Answers are computed synchronously from the immutable index snapshot and emitted through a
`QTimer::singleShot(0, ...)` callback after the request returns a token. The editor's existing
token checks therefore apply unchanged.

- **Completion** — always offers SQL keywords and common functions; offers project tables/views
  (with schema in the detail) and columns. A dotted qualifier resolves through the current
  statement's `FROM`/`JOIN`/`UPDATE`/`INTO` aliases, a table/view name, or a schema name (which
  lists that schema's tables). An unqualified completion prefers columns of referenced tables;
  without references it offers project columns, capped by the shared 600-item budget.
- **Hover** — resolves qualified columns and schema-qualified objects first, then unqualified
  tables/aliases, then unqualified columns in referenced tables (falling back to all project
  tables). The Markdown answer includes column type/definition and the declaration path/line;
  table answers include their columns.
- **Definition** — returns the declaration range of the resolved object or column. Unqualified
  columns may return several locations when more than one table has that column; the existing
  `SuLspEditorSupport` chooser handles multiple results. Cross-file DDL definitions are the
  intended case.
- **Document symbols** — one symbol per `CREATE` object, with table columns as children. The
  service uses LSP `SymbolKind` values (table class, view interface, index property, columns
  field, functions/procedures/triggers function, other objects variable-like), which the SQL
  Outline maps to codicons.

References, rename, formatting, range formatting, code actions and document highlights return
0. There is no Problems connector.

### 4.4 Statement context

Statement boundaries and referenced tables use the service's small lexer over the document
text: semicolons inside quotes/comments are ignored, and a case-insensitive `from|join|update|
into <name> [AS] [alias]` expression builds the alias map. Clause words are not mistaken for
aliases. This is a deliberate boundary: the DDL schema index and this reference map are the two
bounded inputs to project-local intelligence, not full SQL semantic analysis.

## 5. Tests

`tests/gusu_sql_editor_plugin_test.cpp` loads the SQL service provider and editor plugin and
covers:

- `.sql` suffix/file-type/editor mapping;
- cross-file `documentSymbols` (table with columns and a view);
- hover for a referenced column, a table alias-qualified column, and definition of a referenced
  table in another `.sql` file;
- completion with keywords, project table and columns, and columns after an alias dot;
- `SuSqlEditor` syntax-session/fold presence, keyword/type/string/comment colors;
- `--` comment toggle through Ctrl+/;
- semantic Outline from the language service (table with nested columns);
- SQL snapshot highlighting through the `SuSyntaxHighlightProvider`.

The test is hermetic (temporary directory, independent `XDG_CONFIG_HOME` from ctest) and does not
need a database or external server.
