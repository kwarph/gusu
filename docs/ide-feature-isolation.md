# IDE Feature Isolation and Cross-Language Editor Support

This document defines the isolation model for `gusu_cpp`, `gusu_rust`, `gusu_python` and the language/editor
plugins shared between them. Service discovery and lifecycle are defined in
[`services-design.md`](services-design.md).

## 1. Problem

A C/C++ IDE must be able to open a `.rs` file even though it is not the Rust IDE. If editor
support is packaged only as part of the Rust IDE, this is impossible. If all plugins are loaded
into every product, the C++ product also inherits Rust perspectives, project types, build
commands, services and preferences.

The isolation model therefore separates two concerns:

- **IDE profile**: what makes a product a C/C++ IDE, a Rust IDE, a Python IDE, and so on;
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

All products share one installation prefix and its resource directories:

```text
<prefix>/
  bin/gusu_cpp
  bin/gusu_rust
  bin/gusu_python
  lib/gusu/plugins/gusucommon/   # profile-neutral language/editor + shared plugins
  lib/gusu/plugins/gusucpp/      # C++ IDE profile
  lib/gusu/plugins/gusurust/     # Rust IDE profile
  lib/gusu/plugins/gusupython/   # Python IDE profile
  share/gusu/themes/
  share/gusu/translations/
```

All products load `gusucommon`; `gusu_cpp` also loads `gusucpp`, `gusu_rust` also loads
`gusurust`, and `gusu_python` also loads `gusupython`. `SuWorkbench::configureResourcePaths()` sets the QCW resource namespace `gusu` and
the application's bucket list; QCW's `QcwResourcePaths` resolves the directories and
`QcwWorkbench` loads them before any window exists. The prefix is the parent of the executable
directory, so the build tree (`build/debug`) and an installed prefix use the same relative
layout.

`QcwPluginLoader` expects a flat plugin directory and does not recurse by default. The paths
above are explicit plugin directories passed to the loader; do not rely on directory nesting
alone for isolation.

## 6. Plugin loading and profile filtering

Per-product plugin directories are the isolation mechanism because filtering happens before any
plugin registers contributions, services or preferences. CMake does not record a plugin kind or
profile: each plugin's `CMakeLists.txt` states its destination directly through
`gusu_deploy_plugin(target "lib/gusu/plugins/<bucket>")`. A profile-neutral plugin goes to
`gusucommon`; a product-specific plugin goes to `gusucpp`, `gusurust` or `gusupython`. The bucket is the only
deployment classification.

The loader itself does not inspect a plugin's kind or profile. If several products share one
plugin directory, every plugin in that directory is loaded. Filtering after registration is not
sufficient: command, service and preference registries are process-global.

The component test suite mirrors this through `tests/TestPluginPaths.h`: `GUSU_PLUGIN_DIR`
points at the build's plugin directory (conventionally `gusucommon`) and the helper searches
all sibling buckets (`gusucommon`, `gusucpp`, `gusurust`, `gusupython`) that exist, so a plugin can move
between buckets without changing a test's macros.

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

`SuIdeWindow` takes the Build UI capability as a constructor argument. C++ and Rust pass the
default (`true`); the Python profile passes `false`, so it creates no Build menu, build
configuration combo, Build Settings command or Refresh Executables entry and keeps the Build
service internal. The primary Run action is a protected virtual policy
(`runActionLabel()`, `canRunDefault()`, `runDefault()`): Python labels it
**Run Current File** and runs the active editor, while compiled products keep the
build-then-run artifact path. Python-specific commands and views stay in `gusupython`; the
language plugin does not claim the window's `Run` command, so opening a `.py` file in the
C/C++/Rust products does not change their Run behavior.
Profile-specific window-level controls enter the main toolbar through
`addProfileToolBarItems()`; Python uses that hook for its interpreter selector.

## 8. Projects and workspaces

- Each product uses its own application identity (`gusu_cpp`, `gusu_rust`, `gusu_python`). This keeps
  settings, window state and workspaces separate.
- The application shell declares the product identity as a `SuProductInfo` (`id` and user-visible
  `language`) and passes it to `SuWorkbench`. Core UI such as the About dialog and the
  shared-folder quick-start page reads it through `SuProduct::info()`; it must not read environment
  variables or infer the product from the display name.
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

Each plugin's `CMakeLists.txt` states its contribution directly, for example:

```cmake
gusu_deploy_plugin(gsoutline "lib/gusu/plugins/gusucommon")
gusu_deploy_plugin(gsrustperspective "lib/gusu/plugins/gusurust")
```

The helper sets both the build output directory and the install destination. There is no
plugin-kind or IDE-profile target property.

## 11. Verification

The test suite covers the isolation properties that exist today:

- a product starts without language plugins and opens unknown files in the generic editor;
- a missing language service degrades gracefully;
- the Rust and C++ applications load `gusucommon` plus their own profile bucket, and their
  application identities and window types are separate;
- the C++ and Rust window types, perspectives and project views are registered through their
  own contracts;
- component tests load `gusucommon` by default and the profile bucket explicitly where needed;
  application smoke tests exercise the `SuWorkbench` bucket configuration.
