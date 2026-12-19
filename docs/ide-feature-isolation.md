# IDE Feature Isolation and Cross-Language Editor Support

This document defines the isolation model for `gusu_cpp`, `gusu_rust` and the language/editor
plugins shared between them. Service discovery and lifecycle are defined in
[`services-design.md`](services-design.md).

## 1. Problem

A C/C++ IDE must be able to open a `.rs` file even though it is not the Rust IDE. If editor
support is packaged only as part of the Rust IDE, this is impossible. If all plugins are loaded
into every product, the C++ product also inherits Rust perspectives, project types, build
commands, services and preferences.

The isolation model therefore separates two concerns:

- **IDE profile**: what makes a product a C/C++ IDE, a Rust IDE, and so on;
- **Language/editor support**: how a file of a given language is opened, highlighted,
  completed, navigated and formatted.

The window subclass is the composition root of an IDE profile. It is not, by itself, the
complete isolation boundary.

## 2. Layers

| Layer | Responsibility | Deployment |
| --- | --- | --- |
| Core / QCW | Generic workbench, project manager, workspace, editor infrastructure | Shared by every product |
| Language/editor support | File-type registration, editor selection, highlighter, language server, outline, language preferences | Included per product as needed; profile-neutral |
| IDE profile | Window type, perspectives, project types, build/run/debug, IDE commands, IDE preferences, IDE services | One set per product |
| Application shell | Selects app identity, window creator and plugin set | One executable per product |

The important rule is:

> Language/editor support must not depend on an IDE profile. IDE profile plugins may depend on
> language contracts and services, but not the other way around.

## 3. Plugin taxonomy

### 3.1 Language/editor plugins

A language plugin provides capabilities for files of one language, independent of which IDE
is hosting them:

- file type and editor selection (for example `.rs` -> Rust editor);
- syntax highlighting and document features;
- language server, completion, diagnostics, hover, definitions and references;
- outline and symbol support;
- language-level commands and preferences;
- optional editor extensions specific to that language;
- build-file synchronization and other editor-owned resources where the language has a build-file
  model.

A language plugin must not register:

- a product perspective;
- project types or a project creation wizard;
- build/run/debug commands for a product;
- product-level menus or action sets;
- services that only make sense in one IDE product.

A language plugin is optional. If it is absent, the file type falls back to the generic
editor and the IDE still starts and works.

### 3.2 IDE profile plugins

An IDE profile plugin provides product-level behavior:

- `SuWindow`-derived window class and `SuWindowCreator`;
- initial perspective and perspective set;
- product-specific perspectives and action sets;
- project types and project creation panels;
- build, run and debug integration;
- product-level commands, menus and preferences;
- product-level services.

## 4. Cross-language editor support

Example: `gusu_cpp` opens a Rust file.

`gusu_cpp` includes the Rust language/editor plugins but its window is the C++ IDE profile.

Expected behavior:

1. The project view opens `.rs`.
2. The file-type registry selects the Rust editor.
3. The Rust language service starts lazily if it is installed and needed.
4. The current C++ perspective remains active.
5. If the Rust language plugin is not installed, the file opens in the generic editor.

The inverse case is also valid: `gusu_rust` can include the C++ language/editor plugins to
open `.cpp` files while its window remains the Rust IDE profile.

Opening a file of another language does **not** imply creating a project of that language.
Project types, build systems and run configurations belong to the product's IDE profile.

## 5. Deployment layout

Each product owns its executable, application identity and window type:

```text
gusu_cpp/
  bin/gusu_cpp
  bin/plugins/             # canonical build-tree plugin directory
  bin/themes/
  bin/translations/

gusu_rust/
  bin/rust/gusu_rust
  bin/rust/plugins/        # language/shared plugins + Rust IDE profile
  bin/rust/themes/
  bin/rust/translations/
```

`gusu_rust` has a private plugin directory populated from the CMake plugin taxonomy: language
and shared plugins plus the Rust IDE profile. `gusu_cpp` uses the canonical `bin/plugins`
directory, which is also used by the test suite; the C++ product does not have a separate private
plugin directory. Language plugins may appear in both products. The important property is that
each application loads a known plugin set and a single window type.

`QcwPluginLoader` expects a flat plugin directory and does not recurse by default. The paths
above are packaging paths; the loader is configured with the plugin directory for the product.
Do not rely on directory nesting alone for isolation.

## 6. Plugin loading and profile filtering

Per-product plugin directories are the isolation mechanism because filtering happens before any
plugin registers contributions, services or preferences. CMake records each plugin's kind
(`language`, `shared`, `ide`) and IDE profile (`cpp`, `rust`); the deploy/install rules use those
properties to populate the product directories.

The loader itself does not inspect a plugin's kind or profile. If several products share one
plugin directory, every plugin in that directory is loaded. Filtering after registration is not
sufficient: command, service and preference registries are process-global.

## 7. Commands, menus and action sets

IDE-level commands belong to IDE profiles and are selected through perspectives and action
sets:

- a C++ perspective exposes C++ IDE action sets;
- a Rust perspective exposes Rust IDE action sets;
- a product does not inherit another product's IDE menus merely because a language plugin is
  loaded.

Editor-level commands belong to the active editor and are resolved through the current view's
handlers. They may be available while editing a `.rs` file in the C++ IDE, but they do not
become Rust IDE global commands.

`SuWindow` registers the New Project command, its contribution, the File > New submenu and the
generic handler. The handler opens `SuProjectCreatingDialog` without a profile filter; the set
of registered project creators is the deployment's project type set. `SuProjectView` exposes the
same File > New submenu in its context menu.

The same rule applies to command IDs:

- `core/contracts/`: commands that every IDE profile genuinely shares;
- `plugins/contracts/`: language- or IDE-specific command, perspective and view-type IDs.

## 8. Projects and workspaces

- Each product uses its own application identity (`gusu_cpp`, `gusu_rust`). This keeps
  settings, window state and workspaces separate.
- Project types, project creation and build/run integration belong to the product's IDE
  profile.
- A C++ workspace may contain Rust files; those files use Rust language support if available.
  They do not become Rust projects.
- Cross-language project creation or mixed-language project models are not implied by
  cross-language editing.

## 9. Contracts and dependencies

- Language plugins publish language contracts under `plugins/contracts/` only when another
  plugin consumes them.
- Shared types and command IDs go to `core/contracts/`.
- IDE profile plugins may consume language services and file-type registries.
- Language plugins must not link to IDE profile plugins.
- Plugins communicate through services and topics, not by linking to each other.
- Each application's window type lives in a contract (`SuCppWindowTypes`, `SuRustWindowTypes`),
  not as a literal in the application entry point.

## 10. Source layout

```text
apps/
  gusu_cpp/                # C/C++ IDE entry point
  gusu_rust/               # Rust IDE entry point
plugins/
  contracts/               # shared view types, window types, action ids
  languages/
    cpp/
      cppeditor/           # C/C++ editor view
      clangd/              # clangd language service provider
    rust/
      editor/              # Rust editor view
      analyzer/            # rust-analyzer language service provider
    cmake/ meson/ make/    # build-file editors (CMake also owns project sync)
    ...
  ide/
    cpp/                   # C++ window, project types, build systems, preferences
    rust/                  # Rust window, Cargo project, toolchain, preferences
```

CMake marks plugin targets with `GUSU_PLUGIN_KIND` and `GUSU_LANGUAGE` or `GUSU_IDE_PROFILE`:

- `gusu_mark_language_plugin(target cpp)`
- `gusu_mark_ide_plugin(target rust)`
- `gusu_mark_shared_plugin(target)`

## 11. Verification

The test suite covers the isolation properties that exist today:

- a product starts without language plugins and opens unknown files in the generic editor;
- a missing language service degrades gracefully;
- the Rust product's plugin directory contains the language/shared plugins and the Rust IDE
  profile, and its application identity and window type are separate from `gusu_cpp`;
- the C++ and Rust window types, perspectives and project views are registered through their
  own contracts;
- the full suite runs with the canonical `bin/plugins` directory.
