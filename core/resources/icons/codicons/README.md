# Codicons (vendored)

Icons by Microsoft, taken from <https://github.com/microsoft/vscode-codicons> and vendored so
that gusu has a complete icon set that does not depend on the desktop icon theme.

| Item | Value |
|---|---|
| Upstream | `microsoft/vscode-codicons`, branch `main` |
| Commit | `8d1826a9bce0a52283ecaeb63499c149e97a4f14` (2026-11-12) |
| npm package | `@vscode/codicons@0.0.46-24` |
| Files | `src/icons/*.svg` — 659 icons, each 16x16, paths filled with `currentColor` |
| Icons license | CC-BY-4.0, see `LICENSE` |
| Build/test code license | MIT, see `LICENSE-CODE` |

Upstream ships the same artwork as an icon font (`codicon.ttf`) built with fantasticon. gusu
uses the **SVG** sources instead: `SuIcons` (`core/common/SuIcons.h`) rasterizes them per
requested size and device pixel ratio and substitutes `currentColor` with the palette color,
which gives crisp glyphs at 16/20/24 px and automatic light/dark theming. Do not add the font
here; it would only duplicate the artwork.

## How gusu uses them

- `core/resources/codicons.qrc` compiles every SVG into `:/gusu/icons/codicons/<name>.svg`.
- The icon name is the file stem (`folder-opened`, `debug-step-over`, ...). Any name in the
  bundle can be requested; `core/contracts/SuIconNames.h` lists the subset gusu code uses.
- `tests/gusu_icons_test.cpp` fails if a name in `SuIconNames` has no bundled SVG.

## Updating

```bash
core/resources/icons/codicons/update-codicons.sh <ref>   # ref = branch, tag or commit
```

The script replaces the SVGs and both license files and regenerates `codicons.qrc`. Afterwards
update the commit/version row above, rebuild, and run `gusu_icons_test`.

Fetching the full upstream archive is unnecessary: the zip from
`https://codeload.github.com/microsoft/vscode-codicons/zip/<ref>` is about 0.8 MB and contains
exactly what we vendor. Do not vendor the repository as a submodule.

## Attribution

Icons: *Codicons* by Microsoft Corporation, licensed under CC BY 4.0. Distribution must keep
the attribution and license text in this directory; when gusu grows an About/third-party
notices dialog, link to `LICENSE` and name the CC BY 4.0 license.
