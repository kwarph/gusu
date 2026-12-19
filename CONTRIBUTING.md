# Contributing to gusu

Thanks for considering a contribution. gusu is a Qt 6 desktop IDE with a plugin-based
architecture; small, focused changes with tests are the easiest to review.

## Before you start

- Read [AGENTS.md](AGENTS.md) for module boundaries, build commands and the current test
  conventions.
- Use the issue tracker to discuss a behaviour change or a large feature before implementing
  it. Bug reports should include the gusu version, platform, tool versions and reproduction
  steps.
- Keep changes scoped. Do not mix unrelated refactors, formatting rewrites or release metadata
  into a functional fix.

## Build and test

```bash
git clone https://github.com/kwarph/gusu.git
cd gusu
git submodule update --init
git -C thirdparty/qcw config submodule.third_party/qcw-docking.url https://github.com/kwarph/qcw-docking.git
git -C thirdparty/qcw submodule update --init --recursive
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug -G Ninja
cmake --build build/debug -j6
ctest --test-dir build/debug -j6 --output-on-failure
```

Tests are ordinary executables that print `ok:`/`FAIL:` lines and are registered with CTest.
They run offscreen and use a private `XDG_CONFIG_HOME`; keep new tests hermetic. A test that
needs an optional external tool should return skip code 77 when it is absent.

## Code style and architecture

- C++ sources follow the repository `.clang-format`. Run `clang-format` on the files you edit.
- Keep the existing direction of dependencies: core owns editors/services/contracts; language
  plugins attach syntax and language services through the documented interfaces; the project
  layer never depends on a concrete editor class.
- A new language editor should claim exact suffixes/file names through `SuFileTypeRegistry`,
  implement `SuSyntaxHighlightProvider`, provide highlights/folds resources, and add a plugin
  test. Do not add a language-specific branch to the Project view or editor service.
- Keep predicate-free tree-sitter queries. The engine does not evaluate query predicates, so a
  predicate would change what is highlighted and is rejected by the design conventions.
- Update the design document that owns a behaviour when you change that behaviour, and update
  the user manual when the change is user-visible.

## Pull requests

Describe what changed, why, and how you tested it. Include the behavior before/after when it is
user-visible. New public behaviour should have a regression test; a documentation-only change
should say so. Do not commit build directories, local configuration, screenshots containing
private paths, or vendored code without its license and provenance note.
