# Release checklist

This checklist applies to preview releases of gusu. Every item is either a verification step or
a maintainer action; a checked item records a completed step in the release run, not development
history.

## Release scope

- Linux, Windows and Apple Silicon (arm64) macOS are built and packaged by CI and the preview
  release workflow. The full ctest suite runs on Linux and in the macOS CI job; the Windows CI
  job runs the test suite, builds, packages and smoke-tests the applications. macOS packaging
  is arm64-only, and the package is unsigned and not notarized.
- CI builds a Qt 6.10 compatibility configuration to guard the source-build API floor and runs
  the full test and packaging flow with the pinned release Qt (currently 6.12.1). Release
  packages therefore bundle Qt 6.12.x even though source builds accept Qt 6.10 or newer.
- The Linux package bundles the Qt runtime, Qt plugins, Qt translations and the non-system
  shared libraries they need. It leaves the C/C++ runtime and the graphics/display-driver stack
  to the target system. It contains `gusu_cpp`, `gusu_rust` and `gusu_python` in `bin/`, shared libraries in
  `lib/`, the gusu plugin buckets under `lib/gusu/plugins/`, Qt plugins under
  `lib/qt6/plugins/`, editor themes and translations under `share/gusu/`, the user manual under
  `share/doc/gusu/` and third-party notices.
- The Windows package bundles the same application data. Because the Windows loader does not
  search `lib/` for an executable's imports, the Qt, gusu and QCW DLLs are in `bin/`; the gusu
  and Qt plugin buckets remain under `lib/`. The Linux and Windows packages include `bin/qt.conf`.
- The macOS package contains one self-contained `.app` per product. Each bundle carries the Qt
  frameworks and gusu/QCW dylibs in `Contents/Frameworks`, Qt plugins in `Contents/PlugIns`,
  the gusu plugins in `Contents/lib/gusu/plugins/`, and themes, translations and the manual in
  `Contents/share/`. The packages are unsigned and not notarized; Intel Macs are not packaged.
- With an MSVC build, the package carries the MSVC runtime DLLs in `bin/` (copied from
  the MSVC redistributable folder; app-local deployment). It does not ship the MSVC
  redistributable installer, and no machine-wide runtime installation is required. The Universal
  CRT is part of Windows 10 and 11.

## Pre-release verification

- [ ] `cmake --build build/release -j6` completes.
- [ ] The Linux test suite (`ctest --test-dir build/release -j6 --output-on-failure`) passes.
- [ ] On Windows 10 with the same MSVC/Qt toolchain as the package, the test suite
  (`ctest --test-dir build/release -j6 --output-on-failure`) passes; only documented
  tool-dependent tests may return the skip code.
- [ ] On macOS with the same arm64 Qt toolchain as the package, the test suite
  (`ctest --test-dir build/release -j6 --output-on-failure`) passes; only documented
  tool-dependent tests may return the skip code.
- [ ] `scripts/package-linux.sh --build-dir build/release` produces a tarball in `dist/` and
  its packaged smoke tests pass.
- [ ] `scripts/package-windows.ps1 -BuildDir build/release` produces a zip in `dist/` and its
  packaged smoke tests pass.
- [ ] `scripts/package-macos.sh --build-dir build/release` produces a tarball in `dist/` and
  its packaged smoke tests pass.
- [ ] The Linux, Windows and macOS release workflows pin Qt 6.12.1 (or the current 6.12.x) and the
  packages embed that version.
- [ ] The Linux archive has `gusu_cpp`, `gusu_rust` and `gusu_python` in `bin/`, the Qt runtime in `lib/`, the
  gusu plugins under `lib/gusu/plugins/{gusucommon,gusucpp,gusurust,gusupython}/`, the Qt plugins under
  `lib/qt6/plugins/`, and the themes/translations under `share/gusu/`.
- [ ] The Windows archive has the applications and their Qt/gusu/QCW DLLs in `bin/`, the gusu
  plugins in `lib/gusu/plugins/{gusucommon,gusucpp,gusurust,gusupython}/`, and the Qt plugins under
  `lib/qt6/plugins/`.
- [ ] The macOS archive has `gusu_cpp.app`, `gusu_rust.app` and `gusu_python.app`, each with
  `Contents/Info.plist`, `Contents/Resources/gusu.icns`, the Qt frameworks and Qt plugins, the
  gusu/QCW dylibs, its two gusu plugin buckets, themes/translations/manual and no `qt.conf`
  pointing at the build machine.
- [ ] A package starts from an extracted directory on a machine without the build tree; the
  Windows and macOS packages start without a Qt installation in `PATH`.
- [ ] The Windows package starts on a clean Windows 10/11 machine without the MSVC
  redistributable installed (the MSVC runtime DLLs are app-local in `bin/`).
- [ ] If the Windows package is an MSVC build, verify `bin/` contains the MSVC runtime
  DLLs (at least `vcruntime140.dll` and `msvcp140.dll`), contains no `vc_redist*.exe`, and has
  no runtime prerequisite left to document.
- [ ] The manual builds with MkDocs and all navigation entries resolve.
- [ ] README screenshots match the current UI and contain no private paths or credentials.
- [ ] No development-process records, draft status notes or links to local archives remain in
  the design documents.
- [ ] `THIRD_PARTY_NOTICES.md` matches the dependencies in the tree, including the bundled Qt
  runtime.

## Release actions

- [ ] Set `PROJECT_VERSION` in `CMakeLists.txt` to the release version and add the matching
  `CHANGELOG.md` section. Plugin metadata reads `GUSU_VERSION_STR` from `SuVersion.h`, so the
  plugin `PluginInfo.h` files do not need version edits.
- [ ] Create or configure the public repository at <https://github.com/kwarph/gusu> and push
  `main` there.
- [ ] Enable GitHub Pages with **Source: GitHub Actions**, then allow the `docs` workflow to
  publish the manual.
- [ ] Push a `v0.2.0` tag to trigger `.github/workflows/release.yml`; review the generated
  prerelease notes and the Linux, Windows and macOS packages before announcing the release.
- [ ] Confirm the QCW submodule setup documented in [README](../README.md) and
  [Getting started](manual/getting-started.md) works for a fresh clone, including the nested
  `qcw-docking` submodule.

## Verification commands

Linux:

```bash
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release -G Ninja
cmake --build build/release -j6
ctest --test-dir build/release -j6 --output-on-failure
scripts/package-linux.sh --build-dir build/release
```

Windows (from an MSVC developer environment):

```powershell
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DGUSU_BUILD_TESTS=OFF -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl
cmake --build build/release
.\scripts\package-windows.ps1 -BuildDir build/release
```

macOS (Apple Silicon):

```bash
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release -G Ninja -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build/release -j6
ctest --test-dir build/release -j6 --output-on-failure
scripts/package-macos.sh --build-dir build/release
```

## Manual verification

- [ ] Start `gusu_cpp`, create and open a C/C++ project, edit, save, build and run it.
- [ ] Open the manual's example workspaces and check the described views and commands.
- [ ] Exercise the non-language editors (Markdown, XML, HTML, CSS, Shell, JSON, YAML, SQL, TOML)
  and confirm their documented limitations.
- [ ] Start `gusu_rust`, create a Cargo project, edit, build and debug it.
- [ ] Start `gusu_python`, create a Python project, select an interpreter on the main toolbar, edit
  and run/debug the current file; save a script and module run configuration and run/debug both
  from the Run Configurations view. Confirm there is no Build menu, configuration selector,
  Debug/Release page, Executables view or Build console, and that `__pycache__`/`.venv` are
  hidden by default in the Project view.
- [ ] Check **Help > User Manual**, **Help > About** and **Help > About Plugins** in both products;
  the About dialog shows the version, Qt, platform and loaded plugins.
- [ ] On macOS, open each packaged `.app` from the extracted directory (right-click Open if
  Gatekeeper blocks the unsigned bundle), confirm the icon and that the product starts and
  loads its plugins.
- [ ] Check that each extracted release package works without the build tree and without a
  separately installed Qt.
