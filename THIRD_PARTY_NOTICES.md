# Third-party notices

gusu is distributed under the BSD-3-Clause license; see [LICENSE](LICENSE). The components below
are included in the source tree or linked into the application under their own licenses. Their
full license texts sit next to the vendored code.

| Component | Version / source | License | License file |
|---|---|---|---|
| QCW | `thirdparty/qcw` submodule | BSD-3-Clause | `thirdparty/qcw/LICENSE` |
| qcw-docking | `thirdparty/qcw/third_party/qcw-docking` submodule | BSD-3-Clause | `thirdparty/qcw/third_party/qcw-docking/LICENSE` |
| litehtml | vendored; see `thirdparty/litehtml/UPSTREAM` | BSD-3-Clause | `thirdparty/litehtml/LICENSE` |
| md4c | vendored; see `thirdparty/md4c/UPSTREAM` | MIT | `thirdparty/md4c/LICENSE.md` |
| tree-sitter runtime | vendored | MIT | `thirdparty/tree-sitter/LICENSE` |
| tree-sitter grammars | cpp, cmake, meson, make, toml, json, sql, yaml, rust, python, xml, bash, css, html (versions in each `VERSION` file) | MIT | `<grammar>/LICENSE` |
| Codicons | Microsoft `vscode-codicons` | CC-BY-4.0 for the icon artwork; MIT for build/test code | `core/resources/icons/codicons/LICENSE`, `LICENSE-CODE` |
| Teenyicons Vim icon | vendored `vim.svg` | MIT | attribution in the file header and `core/contracts/SuIconNames.h` |

## Qt

gusu links against Qt 6 (Widgets, Concurrent, Svg, Core5Compat). Preview packages include the Qt runtime and
selected Qt plugins. Qt is available under the GNU LGPLv3, GNU GPLv3 or a commercial license;
see <https://www.qt.io/licensing/>. Binary distributors should follow the applicable Qt
license terms, including dynamic linking and license/notice distribution.

## Microsoft Visual C++ runtime

Windows MSVC packages include the redistributable Visual C++ runtime DLLs from the licensed
Visual Studio installation's `VC\Redist\MSVC\...\Microsoft.VC*.CRT` folder, deployed in the
application folder. They are subject to the Microsoft Visual Studio license terms; see
<https://learn.microsoft.com/cpp/windows/redistributing-visual-cpp-files>.

## Distribution note

The source tree carries the full license files for vendored components. Binary distributions
must ship this notice and the license files for components embedded in the package. The QCW
licenses are part of the submodules and are not present in a source archive that omits
submodules; use a recursive archive or include the submodule license files explicitly.
