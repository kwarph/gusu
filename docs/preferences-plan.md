# Preferences 页面与键归属

本文描述 gusu Preferences 的页面树、设置键归属、项目级覆盖和测试；页面组织、类别注册、
工具链与调试器模型见 [`preferences-design.md`](preferences-design.md)。

## 1. 页面树

QCW 的 `QcwPreferencesWidget` 按 group 路径建树；顶层节点的标题和顺序由
`registerGusuPreferenceCategories()`（`core/workbench/SuPreferenceCategories.cpp`）通过
`QcwPreferencesManager::registerCategory()` 注册。

```text
Global                         global                         SuGlobalPreferencesPage
Appearance                     appearance                     QcwAppearancePreferencesPage（QCW）
  Editor                       appearance/editor              SuEditorAppearancePreferencesPage
  Version Control              appearance/version-control     SuVcsColorsPreferencesPage
C/C++                          cpp                            [类别]
  Build & Run                  cpp/build                      [类别]
    Tool Chains                cpp/build/toolchains           SuCompilerPreferencesPage
    Build Systems              cpp/build/systems              [类别]
      CMake                    cpp/build/systems/cmake        SuBuildSettingsPage
      Meson                    cpp/build/systems/meson        SuBuildSettingsPage
      Make                     cpp/build/systems/make         SuBuildSettingsPage
    Debugger                   cpp/build/debugger             SuDebuggerPreferencesPage（scope cpp）
  File Naming                  cpp/file-naming                SuCppFileNamingPreferencesPage
  File Header                  cpp/file-header                SuCppFileHeaderPreferencesPage
  File Templates               cpp/file-templates             SuCppTemplatesPreferencesPage
  Outline                      cpp/outline                    SuCppOutlinePreferencesPage
Rust                           rust                           [类别]
  Build & Run                  rust/build                     [类别]
    Tool Chains                rust/build/toolchains          SuRustToolchainPreferencesPage
    Build Systems              rust/build/systems             [类别]
      Cargo                    rust/build/systems/cargo       SuBuildSettingsPage（含默认 toolchain）
    Debugger                   rust/build/debugger            SuDebuggerPreferencesPage（scope rust）
Editor                         editor                         SuEditorPreferencesPage
  C/C++                        editor/cpp                     SuCppEditorPreferencesPage
Language Service               lsp                            [类别]
  C/C++                        lsp/cpp                        [类别]
    clangd                     lsp/cpp/clangd                 SuClangdPreferencesPage
  Rust                         lsp/rust                       [类别]
    rust-analyzer              lsp/rust/rust-analyzer         SuRustAnalyzerPreferencesPage
Notifications                  notification                   QcwNotificationPreferencesPage（QCW）
Version Control                vcs                            [类别]
  Git                          vcs/git                        SuVcsPreferencesPage
Key Bindings                   keys                           QcwKeysPreferencesPage（QCW）
```

- 带 `[类别]` 的行没有设置页，只做分组。QCW 的类别 API 让 `cpp` 显示为 `C/C++`、
  `lsp` 显示为 `Language Service`，并给出与文档一致的顺序。
- `SuWorkbench::postStart()` 在 QCW 内置页（Appearance/Notifications/Key Bindings）和所有插件页面都注册完后调用 `registerGusuPreferenceOverviews()`。
  每个没有 page 的中间类别都会得到一个 `SuPreferencesOverviewPage`，右侧显示该类别的
  描述和直接子页/子类别的超链接。点击链接通过 QCW 的
  `QcwPreferencesWidget::selectGroup()` 选中目标树行；链接可以进入另一个 overview，或
  一个真实设置页。新增的插件页面在启动时自动获得 overview，不需要自己注册；描述在
  `SuPreferenceCategories.cpp` 的表中维护，没有专门描述时使用通用文案。
- `editor` 是公共设置页，`editor/cpp` 是 C/C++ 专属页；其他编辑器类型没有专属设置页。
- Rust 的新建文件命名/文件头/模板/Outline 使用内置行为，没有独立设置页。

## 2. 键归属

| 域 | 键 | 说明 |
|---|---|---|
| Global | `gusu/global/askAtStartup` | **平台 QSettings**，workspace 选定前读取；其余 Global 键走 QcwSettings |
| Global | `gusu/build/saveBeforeBuild`、`gusu/build/buildBeforeRun` | 构建前保存、运行/调试前构建 |
| Global | `gusu/editor/autosave/enabled`、`intervalSeconds` | **只存设置，没有消费者** |
| Global | `gusu/tools/encoding` | 构建、运行和工具链扫描的输出解码；默认 `System`（当前 locale 编码） |
| C/C++ | `gusu/toolchain/cpp/entries` | 编译器列表 JSON（`SuCompilerEntry`） |
| C/C++ | `gusu/build/cmake/*` | 含 `parallelJobs`、`buildArguments`、`defaultToolchain`、generator、`configureAfterSave`（是否维护 target 源列表是项目级开关，见 ProjectView 右键 `Manage Project Files`） |
| C/C++ | `gusu/build/meson/*`、`gusu/build/make/*` | 含 `parallelJobs`、`buildArguments`、`defaultToolchain`；Meson 另有 backend/defaultLibrary/werror/wrapMode/nativeFile/crossFile/configureArguments，Make 另有 `makefile`、`exportCompileCommands`、`bearArguments` |
| C/C++ | `gusu/debug/cpp/debuggers`、`gusu/debug/cpp/default`、`gusu/debug/useDebuginfod` | 调试器列表 JSON、默认条目与 debuginfod 开关（默认 false，可能拖慢首次启动） |
| C/C++ | `gusu/cpp/fileNaming/{headerSuffix,sourceSuffix,style}` | File > New 命名 |
| C/C++ | `gusu/cpp/fileHeader/{enabled,template}` | License/文件头 |
| C/C++ | `gusu/cpp/templates/*` | File > New 模板 |
| C/C++ | `gusu/cpp/outline/*` | Outline 过滤 |
| Rust | `gusu/toolchain/rust/entries` | rustup toolchain 列表 JSON（`SuCompilerEntry`） |
| Rust | `gusu/build/cargo/*` | 含 `parallelJobs`、`buildArguments`、`defaultToolchain` |
| Rust | `gusu/debug/rust/debuggers`、`gusu/debug/rust/default` | Rust 调试器列表 |
| 工具 | `gusu/tools/<id>` | build-system 自己的工具（cmake/ninja/meson/make/bear/cargo） |
| Editor | `gusu/editor/*` | 公共编辑器设置（含 `gusu/editor/vim`，默认 false；也可从 Edit > Vim Mode 与主工具栏切换） |
| Editor | `gusu/editor/cpp/formatOnSave` | C/C++ 专属 format-on-save |
| 外观 | `gusu/colors/*`、`gusu/editor/theme/*` | 语义色与语法主题 |
| LSP | `gusu/lsp/clangd/*` | clangd 设置（键域保持 lsp） |
| LSP | `gusu/lsp/rust-analyzer/*` | rust-analyzer 设置（executable/extraArguments/checkOnSave/checkCommand） |
| VCS | `gusu/vcs/*` | Git 可执行文件、pullMode（`ff-only`/`merge`/`rebase`，workspace **默认值**；项目覆盖在 GusuProject.ini 的 `vcs/pullMode`，由 `Vcs > Pull Mode` 写入，见 `docs/vcs-design.md`） |
| 调试 | `gusu/debug/adapter`、`adapterArguments` | 显式 DAP adapter 覆盖，优先于 Debugger 页默认 |

约定：

- 页面 group 只决定 UI 位置；键按“谁消费”归属，两者不要求同前缀。
- 默认值写在模块内，页面 `restoreDefaults()` 调用同一份。
- 项目级键在 `GusuProject.ini` 中不带 `gusu/` 前缀。项目级页面由 build-system 页和
  Debugger 页提供。
- 机器级列表（编译器、调试器）只做 workspace 级；项目只选择默认条目。

## 3. 项目级 Preferences（Properties）

- `SuProjectPreferences` 工厂按项目类型过滤：
  - `cpp/build/systems/cmake` / `cpp/build/systems/meson` / `cpp/build/systems/make`（对应项目类型）
  - `rust/build/systems/cargo`（Cargo 项目）
  - `cpp/build/systems/{cmake,meson,make}/steps` / `rust/build/systems/cargo/steps`（项目 Steps：Configuration
    选择器 + Configure/Build/Install/Clean 四个有序列表；键 `build/configuration/<id>/steps` 与
    `build/activeConfiguration`，在子系统页下一层，见
    [`build-steps-design.md`](build-steps-design.md)）
  - `cpp/build/debugger` / `rust/build/debugger`（项目选择使用哪个机器级 debugger）
  - `editor/encoding`（File Encodings：项目编码覆盖与有序路径编码规则；键
    `gusu/editor/encoding/project`、`gusu/editor/encoding/rules`）
- Tool Chains 与 Debugger **列表**是机器级，不做项目页；项目通过 build-system 页的
  `defaultToolchain` 选择编译器，通过项目 Debugger 页的 `debug/debugger` 选择调试器。
  项目页只写 `GusuProject.ini` 的稀疏覆盖；空值继承 workspace 默认。
- File Naming / File Header / File Templates / Outline 只有 workspace 级，没有项目级覆盖。

## 4. 页面行为

1. 页面树使用 QCW 类别标签/排序：`QcwPreferencesManager::registerCategory()` +
   `registerGusuPreferenceCategories()`。
2. Global 页保存启动、构建前保存和运行前构建设置；`askAtStartup` 位于
   `gusu/global/askAtStartup`，在 workspace 选定前读取。
3. 并行 jobs 与额外构建参数位于各 build-system 页；`saveBeforeBuild` 控制构建前保存。
4. C/C++ Tool Chains：`SuCompilerEntry`/`SuCompilerStore`/`SuCompilerScanner`/
   `SuCompilerPreferencesPage`；GCC/Clang/MinGW/MSVC 扫描、手动条目、Re-detect。自动检测的
   条目在 details 区只读（路径/ABI/version 由扫描决定），需要可编辑的条目时用 Add 创建 manual
   条目。
5. Build Systems 默认 toolchain：`ToolchainChoice` 字段 + 派生 configure 参数预览；
   CMake 适配器用 `-DCMAKE_C_COMPILER:FILEPATH` / `-DCMAKE_CXX_COMPILER:FILEPATH`；
   Meson 填 `CC`/`CXX`（sysroot/target 进 CFLAGS/CXXFLAGS），Make 把 flags 并入 `CC`/`CXX`。
6. C/C++ Debugger：`SuDebuggerEntry`/`Store`/`Scanner`/`PreferencesPage`；
   GDB 14+ / lldb-dap 判断；默认条目通过 `SuDebugLaunchRequest::adapterScope` 接入 DAP。
   自动检测的条目在 details 区只读（name/path/working directory 由扫描决定），需要可编辑的
   条目时用 Add 创建 manual 条目；Rust Debugger 页共用同一规则。
7. File Naming：后缀 + `keep/lowercase/snake_case/camelCase/PascalCase`；
   `SuCppNewFile` 与对话框预览共用 `SuCppFileNaming`。
8. File Header 页位于 `gscppsupport`（`cpp/file-header`，键 `gusu/cpp/fileHeader/*`）。
9. `editor/cpp` 页承载 C/C++ 专属的 format-on-save；公共 Editor 页承载公共编辑器设置。
10. 外观、LSP、VCS 页按页面树归位；Rust Debugger 页接入 scope `rust`。
11. Rust Tool Chains 列表页：`SuRustToolchainPreferencesPage` 扫描 `rustup toolchain list`
    （rustc 路径、host、release），也支持手动 rustc；列表存 `gusu/toolchain/rust/entries`。
    自动检测的条目只读，手动 rustc 条目可编辑。
12. Cargo 页的 `defaultToolchain` 选择 Rust 条目；构建服务填
    `request.tools["rustc"]` 与 `request.toolchainOptions["toolchain"]`（RUSTUP_TOOLCHAIN），
    预览显示 `RUSTUP_TOOLCHAIN=…` / `rustc: …`。

## 5. 限制

- 项目级 File Naming / File Header / File Templates / Outline 覆盖不提供。
- `gusu/editor/autosave/*` 只保存设置，没有消费者。
- Rust 的 File Naming / File Header / File Templates / Outline 没有设置页。
- Meson/Make 的 Build Steps 页只展示适配器提供的字段。

## 6. 测试

- `gusu_preferences_tree_test`：页面树、类别标签与顺序、无 page 类别的 overview 描述/子链接与链接跳转。
- `gusu_compiler_preferences_test`：编译器扫描/ABI/JSON 存储/Tool Chains 页。
- `gusu_debugger_preferences_test`：GDB/LLDB 扫描/DAP 能力/JSON/默认选择/Debugger 页。
- `gusu_rust_toolchain_preferences_test`：rustup toolchain 扫描、rustc 详情、手动条目、
  Re-detect 与 Restore Defaults。
- `gusu_build_preferences_test`：CMake 页字段、并行 jobs/build 参数、项目 section 覆盖。
- `gusu_build_steps_page_test`：Steps 页（Configure/Build/Install/Clean 四个 tab、默认 System
  步骤、增删/移动、`build/configuration/<id>/steps` 持久化、Restore Defaults、按 configuration
  隔离）。
- `gusu_build_manager_test`：build-system options 解析；选中 toolchain 注入 compilers/options。
- `gusu_cmake_build_system_test`：`-DCMAKE_C_COMPILER:FILEPATH` 等参数与 cache 失效。
- `gusu_meson_build_system_test` / `gusu_make_build_system_test`：各自页面的描述符字段、命令、
  toolchain 环境、元数据与诊断；`gusu_meson_build_integration_test` /
  `gusu_make_build_integration_test` 在真实工具可用时跑通 configure/build/clean。
- `gusu_cpp_new_file_test`：File Naming 风格/后缀与显式后缀优先。
- `gusu_editor_settings_test`：公共 Editor 页、`editor/cpp`、File Header 页。
- 其余插件测试同步了页面 group。
