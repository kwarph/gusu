# Release checklist

This checklist applies to preview releases of gusu. Every item is either a verification step or
a maintainer action; a checked item records a completed step in the release run, not development
history.

## Release scope

- Linux is the supported platform for the preview release. Windows and macOS jobs are added only
  after the POSIX path, plugin suffix and settings-location assumptions are resolved.
- The preview package contains `gusu_cpp` and `gusu_rust` in `bin/`, shared libraries in `lib/`,
  the gusu plugin buckets under `lib/gusu/plugins/`, editor themes and translations under
  `share/gusu/`, the user manual under `share/doc/gusu/` and third-party notices.

## Pre-release verification

- [ ] `cmake --build build/debug -j6` completes.
- [ ] `ctest --test-dir build/debug -j6 --output-on-failure` passes.
- [ ] `cmake --install build/debug --prefix "$PWD/build/install-test"` produces a staged tree
  whose `gusu_cpp` and `gusu_rust` start in offscreen mode with that layout.
- [ ] The staged tree has `bin/gusu_cpp` and `bin/gusu_rust` directly in `bin/`, all gusu
  plugins under `lib/gusu/plugins/{gusucommon,gusucpp,gusurust}/`, and the QCW/editor themes and
  translations under `share/gusu/`.
- [ ] `QT_QPA_PLATFORM=offscreen build/install-test/bin/gusu_cpp --help` and
  `QT_QPA_PLATFORM=offscreen build/install-test/bin/gusu_rust --help` exit successfully.
- [ ] `cpack --config build/debug/CPackConfig.cmake -B build/packages` produces the release
  tarball.
- [ ] The manual builds with MkDocs and all navigation entries resolve.
- [ ] README screenshots match the current UI and contain no private paths or credentials.
- [ ] No development-process records, draft status notes or links to local archives remain in
  the design documents.
- [ ] `THIRD_PARTY_NOTICES.md` matches the dependencies in the tree.

## Release actions

- [ ] Create or configure the public repository at <https://github.com/kwarph/gusu> and push
  `main` there.
- [ ] Enable GitHub Pages with **Source: GitHub Actions**, then allow the `docs` workflow to
  publish the manual.
- [ ] Push a `v0.1.0` tag to trigger `.github/workflows/release.yml`; review the generated
  prerelease notes and tarball before announcing the release.
- [ ] Confirm the QCW submodule setup documented in [README](../README.md) and
  [Getting started](manual/getting-started.md) works for a fresh clone. The nested
  `qcw-docking` URL is SSH; the documented explicit HTTPS configuration works around it.

## Verification commands

```bash
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug -G Ninja
cmake --build build/debug -j6
ctest --test-dir build/debug -j6 --output-on-failure
cmake --install build/debug --prefix "$PWD/build/install-test"
cpack --config build/debug/CPackConfig.cmake -B build/packages
```

## Manual verification

- [ ] Start `gusu_cpp`, create and open a C/C++ project, edit, save, build and run it.
- [ ] Open the manual's example workspaces and check the described views and commands.
- [ ] Exercise the non-language editors (Markdown, XML, HTML, CSS, Shell, JSON, YAML, SQL, TOML)
  and confirm their documented limitations.
- [ ] Start `gusu_rust`, create a Cargo project, edit, build and debug it.
- [ ] Check **Help > User Manual**, **Help > About** and **Help > About Plugins** in both products;
  the About dialog shows the version, Qt, platform and loaded plugins.
- [ ] Check that the installation tree works without the build tree.
