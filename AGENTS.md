# gusu — 项目约定（AGENTS.md）

本文件描述 gusu 当前树的结构、约定、构建与测试方式、架构接缝和协作规则；详细设计以
`docs/` 下的权威文档为准。

## 1. 项目定位

gusu 是一个 **C/C++ IDE**，基于 QCW 工作台框架，Qt 6 Widgets / C++17 原生桌面应用。
当前 `gusu_cpp` 树包含：

- workspace 选择与锁、项目创建/管理、ProjectView 过滤与 Link with Editor；
- 编辑器 + 项目文件同步 + LSP（clangd 诊断/导航/补全/符号/references）+ 语法高亮
  （tree-sitter + 词法回退）、折叠、Outline、Find/Replace、Find in Files、通用 diff；
- Build（`SuBuildService` + CMake/Meson/Make/Cargo 适配器）、Build Steps、Build Console、Problems、
  Run 与 Executables；
- Rust/Cargo 项目创建、构建与工具链设置、Rust 编辑器与 rust-analyzer LSP（诊断/hover/定义/符号/补全/references/rename/格式化）；
  独立 Rust IDE 产品 `gusu_rust`（RustWindow/perspective/debugperspective/projectview、`bin/gusu_rust` 与 `gusurust` 插件 bucket；Rust Run/Debug 走通用服务）；
- Python 项目创建、解释器/工具管理、Python 编辑器与环境优先工具模型的类型检查器 LSP、debugpy 调试、
  Python 运行配置与编辑器 Run/Debug 当前文件；
  独立 Python IDE 产品 `gusu_python`（PythonWindow/perspective/debugperspective/projectview、`bin/gusu_python` 与 `gusupython` 插件 bucket）；
- 语言编辑器：C/C++、Rust、CMake、Meson、Makefile、Cargo.toml/TOML、JSON、YAML、XML、HTML、CSS、
  Shell、Markdown、SQL（tree-sitter 高亮/折叠/快照，能力见 §4）；只读图片查看器、Outline、Type Hierarchy；
- Debug（DAP + gdb/lldb-dap/cdt-gdb-adapter 的线程/栈/变量/寄存器/断点/调试控制台；C/C++ 与 Rust 共用）；
- VCS（Git 状态装饰、Changes、diff/stage/commit、History、remote/merge/rebase/stash、
  branch、tag、amend 等）。

项目路径：

- 本仓库：`~/Projects/Clients/gusu`
- QCW：`~/Projects/Clients/qcw`（独立 git 项目，构建目录 `../qcw/build`）

## 2. 构建、运行与测试

> 构建与测试的并行数使用 `-j6`（机器 8 核/15 GiB）。

```bash
# 首次或子模块更新
git submodule update --init --recursive

# 配置与构建（build/debug）
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug -G Ninja
cmake --build build/debug -j6

# 运行 C/C++ IDE
./build/debug/bin/gusu_cpp --workspace gusu

# 运行 Rust IDE
./build/debug/bin/gusu_rust --workspace gusu

# 运行 Python IDE
./build/debug/bin/gusu_python --workspace gusu

# 全量测试（189 个 ctest）
ctest --test-dir build/debug -j6 --output-on-failure

# 单个测试
QT_QPA_PLATFORM=offscreen \
  XDG_CONFIG_HOME=$PWD/build/debug/test-config/<test-name> \
  ./build/debug/bin/<test-name>
```

- MSVC 构建给 gusu 自己的 C++ 源加 `/utf-8`（源码/执行字符集 UTF-8）；工具诊断输出不靠它，
  而是按 Global 的 `gusu/tools/encoding`（默认 System）由每流独立的 `SuTextStreamDecoder` 解码。
- 测试默认 `QT_QPA_PLATFORM=offscreen`；每个测试使用独立的配置根。CTest 在 Linux 设置
  `XDG_CONFIG_HOME`，在 Windows 设置 `APPDATA`/`LOCALAPPDATA`，`tests/TestBootstrap.cpp` 还把
  `QSettings` 固定到进程级临时 INI 目录，避免 workspace 状态和注册表状态互相污染。
- 测试用 `tests/TestPluginPaths.h` 按插件目标名（如 `gsomething`）查找平台库，不写死 `libgs*.so`；
  `tests/TestTool.cpp`（`gusu_test_tool`）既是 native executable fixture，也用于替代测试里的
  `/bin/sh` 假工具。新增测试不要写 shell 脚本或硬编码 `.so`/`.dll`/`.exe`。
- 涉及真实 Git 的测试使用临时仓库；涉及 clangd/gdb 的测试在工具缺失时返回 77（ctest skip）。
- 默认使用源码子模块的 QCW。若要用已安装的 QCW：
  `cmake -S . -B build/debug -DGUSU_USE_SYSTEM_QCW=ON -DQCW_PREFIX="$HOME/Libs"`。
- QCW 及其嵌套 `qcw-docking` 跟随 main、不钉 tag；更新顺序：先 qcw-docking，再 qcw 指针，
  最后 gusu 的 `thirdparty/qcw` 指针。提交信息用 `deps: ...`。
- 构建树和安装树就是应用前缀：`bin/` 放可执行文件，gusu 插件放
  `lib/gusu/plugins/<bucket>/`（`gusucommon`、`gusucpp`、`gusurust`、`gusupython`），主题/翻译放
  `share/gusu/{themes,translations}`，文档放 `share/doc/gusu`。`gusu_rust` 与
  `gusu_cpp` 同在 `bin/`；构建树不复制 Qt。Linux 的共享库在 `lib/`；Windows 的加载器
  不会搜索 `lib/` 来解析 exe 的导入表，因此 Windows 构建/安装把 gusu/QCW 的 DLL 放
  `bin/`，gusu 与 Qt 插件仍放 `lib/`。
- 发布包由 `scripts/package-linux.sh`（Release build，需要 `patchelf`）和
  `scripts/package-windows.ps1`（`windeployqt`）生成到 `dist/`；CI 和 release workflow
  调用同一套脚本。Linux 包把 Qt 库和非系统依赖收进 `lib/`（系统仍需提供 C/C++ 运行时和
  图形/显示驱动栈），Windows 包把 Qt DLL 与应用 DLL 一起放在 `bin/`。
- `SuWorkbench::configureResourcePaths()` 把资源命名空间设为 `gusu` 并给出本应用的
  plugin bucket；QCW 的 `QcwResourcePaths` 解析 `lib/gusu/plugins`、`share/gusu` 等目录。
  每个插件 CMakeLists 直接调用 `gusu_deploy_plugin(target "lib/gusu/plugins/<bucket>")`，
  不再使用 kind/profile 元数据。
- 测试把 `GUSU_PLUGIN_DIR` 指向构建树的插件目录（通常是 `gusucommon`），并用
  `tests/TestPluginPaths.h` 的 `loadGusuTestPlugin()` 查找；helper 会在同级的
  `gusucommon`/`gusucpp`/`gusurust`/`gusupython` bucket 中查找，所以插件换 bucket 不需要改测试宏。
- gusu 以 `EXCLUDE_FROM_ALL` 嵌入 QCW；`QCW_BUILD_TESTS` 和 `QCWDOCK_BUILD_TESTS` 在
  gusu 构建中强制关闭，避免 CTest 注册没有构建的 QCW 测试。QCW 测试在 QCW 仓库单独构建。
- **只有目录结构变更才默认全量重建；普通修改/新增文件用增量构建。** 移动或重命名源文件/目录、
  增删插件目标、把源文件加入或移出 target 时，先 `cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug`，
  再 `cmake --build build/debug -j6`；只有增量构建出现无法解释的陈旧符号、链接错误或 ABI 崩溃时，
  才追加 `--clean-first`。修改现有源文件、在已有 target 中新增源文件、修改公共头文件或
  `Q_OBJECT`/继承关系，默认都由 CMake/ninja 的依赖关系增量处理，不要预先 clean。
- 所有 plugin 头文件中的类或函数前 **不要加 GUSU_EXPORT** 宏，否则在 Windows 下会链接失败。

## 3. 权威文档

仓库以这些文档为准：

| 文档 | 内容 |
|---|---|
| `docs/services-design.md` | 服务协议、host、生命周期、Problems store、依赖规则 |
| `docs/editor-design.md` | `SuDocument`/`SuTextViewer`/`SuEditor` 分层、`SuEditorService`、tab/持久化 |
| `docs/lsp-design.md` | 通用 LSP 契约、clangd 插件、诊断回路、设置 |
| `docs/language-features-design.md` | hover/definition/符号/Outline/completion/references |
| `docs/search-design.md` | Search Results、Find in Files、Replace、scope/caps |
| `docs/syntax-highlighting-design.md` | tree-sitter/词法、主题、viewer decorations、cap |
| `docs/folding-design.md` | folds query、gutter/快捷键、折叠状态 |
| `docs/outline-design.md` | Outline 模型/过滤/刷新 |
| `docs/diff-design.md` | `SuDiffEngine`/`SuDiffModel`/`SuDiffView`，side-by-side/unified/高亮 |
| `docs/console-design.md` | `SuConsole`、find bar、输出跟随 |
| `docs/build-system-design.md` | Build service、CMake/Meson/Make 适配器、artifact 与 CTest/Meson introspect 元数据 |
| `docs/build-steps-design.md` | 每 configuration 的 configure/build/install/clean 步骤：契约、INI 持久化、执行、子系统页与 Build 菜单配置显示 |
| `docs/run-design.md` | Run service、Executables、Run console |
| `docs/process-management-design.md` | 活动进程注册表/Processes 视图、Build/Run/Debug/LSP 的 Stop/Kill、Run console stdin |
| `docs/debug-design.md` | DAP、launch/attach、断点、变量/栈 |
| `docs/debug-views-design.md` | Debug 视图拆分与布局 |
| `docs/vcs-design.md` | VCS 设计（Git 可选模块、状态装饰、Changes、History、remote/merge/rebase/stash、branch/tag） |
| `docs/project-view-filters-design.md` | ProjectView 硬过滤与状态持久化 |
| `docs/project-view-link-design.md` | Link with Editor |
| `docs/view-reveal-design.md` | Search/Build/Run 等视图的 reveal 行为 |
| `docs/editor-usability-design.md` | 编辑器 Find/Replace、快捷键、设置 |
| `docs/editor-problems-design.md` | 编辑器内诊断呈现与导航 |
| `docs/new-file-templates-design.md` | File > New 的 C++ Class/Header/Source、模板键与占位符、创建/不覆盖规则 |
| `docs/cmake-editor-design.md` | CMake 编辑器：文件名识别、vendored tree-sitter-cmake、curated 高亮/折叠/Outline、快照高亮与限制 |
| `docs/meson-editor-design.md` | Meson 编辑器：精确文件名、vendored tree-sitter-meson、capture 映射、快照高亮；项目资源同步设计 |
| `docs/make-editor-design.md` | Makefile 编辑器：精确文件名/`*.mk`、vendored tree-sitter-make、高亮/折叠/Ctrl+click/F12；不做源列表同步 |
| `docs/cargo-editor-design.md` | Cargo.toml 编辑器：精确文件名、vendored tree-sitter-toml、高亮/折叠/Ctrl+click/F12（path/workspace 目录）；不解析 Cargo 元数据 |
| `docs/json-editor-design.md` | JSON 编辑器：`.json`、vendored tree-sitter-json、key/string/number/builtin 高亮、object/array 折叠；严格 JSON 不提供注释切换；不做校验/格式化/LSP；超 128 KiB 用无状态 `SuJsonHighlighter` 视口词法回退（跨行 JSONC block comment 不跟踪） |
| `docs/yaml-editor-design.md` | YAML 编辑器：`.yaml`/`.yml`、vendored tree-sitter-yaml、键值/标量/注释/锚点高亮、mapping/sequence 折叠；`#` 注释；不做 schema 校验/格式化/LSP；超 128 KiB 用无状态 `SuYamlHighlighter` 视口词法回退（block scalar 逐行近似、flow 不处理） |
| `docs/xml-editor-design.md` | XML 编辑器：`.xml`/`.xsd`/`.xsl`/`.xslt`/`.plist`、vendored tree-sitter-xml、元素/注释/CDATA/声明折叠；`<!-- -->` 块注释；不做校验/格式化/LSP；超 128 KiB 用缩进折叠 fallback |
| `docs/html-editor-design.md` | HTML 编辑器：`.html`/`.htm`、vendored tree-sitter-html、元素/script/style/注释折叠；`<!-- -->` 块注释；script/style 内容不高亮、不做嵌入语言/LSP；三种源码/预览模式（默认仅预览）、静态 `SuHtmlView` 预览与预览 Find；超 128 KiB 用缩进折叠 fallback |
| `docs/css-editor-design.md` | CSS 编辑器：`.css`、vendored tree-sitter-css、块折叠；`/* */` 块注释；不声明 SCSS/Less，不做校验/格式化/LSP；超 128 KiB 用缩进折叠 fallback |
| `docs/shell-editor-design.md` | Shell 编辑器：`.sh`/`.bash`/`.zsh`/`.ksh`、常见 dotfile 精确文件名、无后缀 shebang 探针、vendored tree-sitter-bash、函数/条件/循环/heredoc 折叠；`#` 行注释；不声明 Fish，不做执行/shellcheck/LSP；超 128 KiB 用缩进折叠 fallback |
| `docs/markdown-editor-design.md` | Markdown 编辑器：`.md`/`.markdown`、词法高亮、三种源码/预览显示模式（默认仅预览）、md4c → HTML → `SuHtmlView`（litehtml + QPainter）实时预览、调色板生成的代码托管平台风格 CSS、标题 id/页内 anchor/本地图片/文件链接、`gusu-copy:N` 代码块复制链接、代码块横向/纵向滚动（`max-height: 60vh`、litehtml overlay scrollbar、Shift+滚轮）、图片点击 lightbox（`SuMarkdownImageViewer` 包装 core `SuImageViewer`；链接图片 Ctrl+点击）、预览跟随当前 editor theme、md4c 单次解析同时产出 HTML 与标题元数据（本地 md4c 扩展提供标题源偏移；预览与 Outline 共享缓存结果，raw HTML 标题不入 Outline）、Outline 当前索引变化（单击/键盘）同步 source 与 preview（revealPosition/revealRange）、Editor/Preview 独立 Find（预览侧走 `SuHtmlView` 搜索索引与高亮）、标题 Outline；无 LSP/折叠 |
| `docs/html-view-design.md` | 静态 HTML 视图：独立共享库 `gusuhtmlview`（`SuHtmlView` + 内部 `SuHtmlContainer`，litehtml + QPainter），md4c 渲染器的标题 id/代码复制后处理，单次 md4c 解析的标题元数据（标题 id/源偏移；本地 md4c/md4c-html 扩展），预览查找索引，内嵌 overflow 滚动（`on_scroll` + `draw_scrollbar`）、图片点击信号（`imageClicked`，链接图片 Ctrl+点击命中测试） |
| `docs/image-viewer-design.md` | 通用图片查看：`gusucore` 的 `SuImageViewer` widget、Markdown lightbox 对话框包装、只读图片编辑器插件 `gsimageeditor`（文件后缀/标签/激活 topic），不做缩放/编辑 |
| `docs/sql-editor-design.md` | SQL 编辑器：`.sql`、vendored tree-sitter-sql、高亮/折叠、`--`/`/* */` 注释、快照高亮、Outline；内置 `gssqllanguage` 扫描项目 `.sql` DDL，提供关键字/函数/表/列补全、hover、跳转 DDL、documentSymbol；不做方言/连接/执行/格式化/诊断 |
| `docs/type-hierarchy-design.md` | Type Hierarchy View：经典 IDE 风格完整层级树（各级基类在上、当前类型居中、各级派生类在下）、语言服务 LSP 递归请求、与 Outline 同一 Right TabFolder、F4 命令 |
| `docs/rust-language-design.md` | Rust 语言支持与 Rust IDE profile：tree-sitter-rust、词法回退、语法树 Outline、rust-analyzer provider、分离的 gusu_rust、关键接缝 |
| `docs/rust-debug-design.md` | Rust Debug：Rust debug 透视、lldb-dap 懒发现与默认选择、launch request 字段、Cargo + lldb-dap 集成测试 |
| `docs/project-cmake-sync-design.md` | 项目资源↔CMakeLists 同步：ProjectView 的项目级 `Manage Project Files` 开关、`Add Existing Files...`、target 定位/拒绝策略、后台 configure |
| `docs/project-editor-sync-design.md` | 项目文件生命周期与编辑器路径同步（经 `SuPathChangeSink`） |
| `docs/project-include-sync-design.md` | 头文件重命名后重写解析到旧头文件的 `#include` |
| `docs/ide-feature-isolation.md` | `gusu_cpp`/`gusu_rust`/`gusu_python` 与共享语言/编辑器插件的隔离模型 |
| `docs/navigation-design.md` | Navigate 菜单、Back/Forward 访问历史、编辑位置列表、导航主题接缝 |
| `docs/main-toolbar-design.md` | MainToolBar 的条目、来源、图标与插件贡献方式 |
| `docs/help-design.md` | Help 菜单与 About 对话框：User Manual（安装的 HTML 手册优先，否则在线手册）、About/About Plugins 两个 QCW 命令的 gusu handler、`SuAboutDialog` 的 About/Plugins 两页与 `SuHelp` URL 解析 |
| `docs/welcome-page-design.md` | SharedFolder 欢迎页：产品标题/描述、Quick Start 与 Help 链接、最近文件列表、命令与语言切换接缝 |
| `docs/translations.md` | gusu 的 zh_CN/zh_TW 目录、QCW catalog base 注册与部署、lupdate/lrelease 流程、`tr()` context 约定 |
| `docs/editor-overview-ruler-design.md` | 编辑器右侧 ruler 的位置、标记模型、颜色角色 |
| `docs/editor-colors-design.md` | 编辑器语义色角色、`gusu/colors/*`、Appearance/VCS Colors 页 |
| `docs/editor-theme-design.md` | 语法主题 JSON、内置/用户主题、follow-UI 选择与角色字形 |
| `docs/editor-file-header-design.md` | 新文件 License/文件头插入、占位符与页面 |
| `docs/vim-mode-design.md` | Vim 模态编辑（默认关）：状态机、按键/`:` 命令、集成 |
| `docs/preferences-plan.md` | Preferences 页面树、键归属、项目级页与测试 |
| `docs/preferences-design.md` | Preferences 页面组织、类别注册、工具链/调试器模型与测试 |
| `docs/pimpl-conventions.md` | pimpl、命名、导出约定 |

## 4. 架构与契约决策

| 决策 | 结论 |
|---|---|
| 技术栈 | Qt 6 Widgets + C++17，CMake；与 QCW 一致（Qt6 Widgets+Svg） |
| QCW 边界 | QCW 是通用工作台，**不引入编辑器概念**；gusu 通过 `QcwView`/`QcwViewCreator`/`SuWindowCreator` 接入 |
| 命名/导出 | `core/` 公共接口/类加 `GUSU_EXPORT`（纯数据 struct、header-only 纯接口除外）；gusu 类用 `Su` 前缀，`Qcw` 前缀只属于框架；pimpl/命名遵循 `docs/pimpl-conventions.md` |
| 契约组织 | 跨模块稳定 id/主题/路径契约在 `core/contracts`；Build 数据/SPI 在 `core/build`；通用 view type 常量在 `plugins/contracts`（header-only，`gusuplugincontracts`），VCS view type 常量在 `core/contracts/SuVcsViewTypes.h` 因为 core 的 `SuWindow` 直接构建 Vcs 菜单；Processes view type 在 `core/contracts/SuProcessViewTypes.h` 因为 `SuWindow` 的状态栏指示器直接 reveal 它；插件不得互链 |
| ID 命名 | 遵循 `../qcw/docs/qcw-id-naming-conventions.md`：类型 `<owner>.<TypeName>`；路径 id 用 `/`（如 `gusu/File/newProject`）；名字段 UpperCamel、动作段 lowerCamel |
| 服务层 | host + 纯接口 `SuService` + `get<T>()`/`ensure<T>()`（契约可再加实例 key：`get<T>(key)`，语言服务按 `SuLanguageIds` 注册）；provider 插件在 `doRegisterContributions()` 注册；`SuWorkbench` 只 `startEager()`，不知道具体类型。Build/Editor/Language/SearchResults/FindInFiles/Run/VCS 是服务；Problems 是进程级 store（`SuProblemManager`），不是服务。见 `docs/services-design.md` |
| SPI | `QcwPluginManager` 按 category + id 解析（`SuBuildSystem`、`SuProjectCreator`） |
| 视图模型 | 归 view creator：Problems 模型一份共享；ProjectModel 进程内一份、持有 `QFileSystemWatcher`；ProjectProxy 每视图一个；两者经 `setupUi()` 注入。例外：Outline 模型归编辑器（`SuEditor::outlineModel()`）；SearchResults 面板（view+model）在 `gssearchresultsview` 插件内、模型每窗口一份，**服务持有会话状态**。项目树只跟踪目录展开（Expand All 报告的叶文件不记录）：`rebuild()` 后恢复全部，`directoryRefreshed(directory)` 只恢复该目录下的展开路径；删除支持多选 |
| 项目树 | `SuProjectItem::path` 是相对项目根的路径：空=项目节点，非空=目录/文件（`isFile` 区分）；`isProjectClosed`/`isVirtualNode` 不参与种类判断。项目根 VCS 分支用 `VcsBranchRole` 单独携带（含未 push/pending 的 `↑n`/`↓n`，工作区干净时也能看到），delegate 在名字后以较小字、棕色绘制；不进入 `DisplayRole`，因此排序/过滤/重命名/展开状态不受 VCS 影响 |
| 项目树过滤 | 硬过滤在 `SuProjectProxyModel::isRowExcluded()`：dot folders/files、build output、compiled artifacts、closed projects、自定义 glob；**默认全部关闭**。Build output 只匹配项目根下的条目。每个 ProjectView 自己的 `SuProjectFilterState` 存在 extraState（`projectFilters`/`projectFilterPatterns`），视图间不共享；`Project Filters...` 编辑；工具栏有 Expand/Collapse/Project Filters；文件系统 watcher 通知按 100 ms 静默期防抖，一批目录刷新用 `directoryRefreshBatchStarted/Finished` 标记，proxy 在批内跳过动态过滤缓存重建、批末 refilter 一次。见 `docs/project-view-filters-design.md` |
| Link with Editor | `SuTextEditor` 在成为当前视图/打开文件/路径变化时发 `win/gusu/editor/current`（只 path）；ProjectView 展开祖先、选中并 `scrollTo(PositionAtCenter)`。toggle 默认开，设置键 `gusu/projectView/linkWithEditor`；隐藏/关闭/项目外路径不强行揭示 |
| Workspace | 一进程一个 workspace，多窗口共享；`<workspace>/.workspace/lock` 用 `QLockFile`；启动顺序 `--workspace` → 最近 → 对话框；取消 0、冲突 2、无效 3、其他失败 1。运行时切换 workspace 不支持 |
| 项目设置 | `.gusu/` 是项目内用户私有状态，不随版本库；`GusuProject.ini` 只存稀疏覆盖；workspace 级 QcwSettings 作为默认值，项目覆盖无效时回退并显示原因；项目不可写时落到 `<workspace>/.workspace/project-settings/` |
| 构建 | `SuBuildService`（`gsbuildservice`）+ `SuBuildSystem` 插件适配器；当前 CMake、Meson、Make、Cargo。Build/Rebuild/Install 前同步保存项目根下所有脏编辑器，保存失败拒绝启动；build 输出进 Build Console，诊断进 Problems；通用诊断解析器支持 GCC/Clang 与 MSVC（编译/链接，含 MSBuild `1>` 前缀），Cargo 用 `SuCargoOutputParser` 关联 rustc 头行与 `-->` 位置；`requestForProject()` 支持显式 configurationId。全 workspace 同一时刻只有一个活动构建进程；运行期间新的 build/configure 请求直接拒绝（`build()` 返回 false + `errorOccurred()` 指明正在构建的项目），不会取消当前构建；后台 CMake reconfigure 与 Run/Debug 的 build gate 也遵守这条 |
| Run | Build artifact cache（`SuBuildArtifact`、CMake File API、CTest 元数据）；Executables 按 project > configuration > application/test 分组，`Show Tests` 默认隐藏；`SuRunService` 每 run 一个 runner/run-id；Run console 每窗口 host、每 run 一页、10 页上限、关闭确认、状态圆点；运行输出按每流 `SuTextStreamDecoder` 与 `gusu/tools/encoding` 解码，stdin 输入按同一编码编码；正常 Run 页底部有 stdin 输入行（显示时自动聚焦），`stdinOpen` + `writeInput()` 把 Enter 的一行写入子进程（debug 页不启用）；Run/Debug 启动前先构建（`SuBuildGate`），失败/取消不启动；Run Again 与 Debug Relaunch 共用 gate；每个 target 的 launch configuration（arguments/workingDirectory/environment，项目 INI `run/<target>/...`）由 Run、Debug 与 Executables 的 `Run Configuration...` 共用（`SuLaunchConfiguration`，见 `docs/run-design.md` §5.9）。见 `docs/process-management-design.md` |
| 进程管理 | `SuProcessRegistry` 进程级活动列表（Build/Run/Debug/LSP；短暂工具命令不登记）；`SuProcessRunner` 的 `processLabel/processKind/originWindowId` 在 started 时自动登记、结束时注销，`SuLspClient` 直接登记；`gsprocessesview` 表显示 Process/Type/PID/Started，Stop（graceful）与 Kill（立即），只显示活动进程，不保留已结束记录；`SuWindow` 状态栏常驻两个 `SuProcessStatusWidget`：LanguageServer 单独显示 `Language servers (N)`（无进度条），其它进程用忙进度条 + 单进程标签/`N processes`/`No processes`；两个 widget 即使对应进程为空也始终显示，tooltip 各列自己这一类的进程，点击都 reveal Processes 视图。见 `docs/process-management-design.md` |
| Problems | `SuProblemManager` 进程级 store：owner 分域 + revisioned snapshot/increment；`SuProblemsModel` 在 view creator；构建与 clangd 通过各自 connector 写入 |
| 文件类型识别 | `SuFileTypeRegistry` 精确文件名优先，其次是最长已注册后缀（大小写不敏感；后缀可含点，如 `cmake.in`）；无后缀时按已注册的 `contentScore` 探针读取文件头（≤8 KiB）判定。`gscppeditor` 注册 C/C++ 探针：shebang 直接排除；include 类路径 1 个强信号即可，否则要 2 个独立信号（`#pragma once`、include guard、`#include`、`namespace`、`template<`、`extern "C"`、`std::` 等）。`gsshelleditor` 注册 shell shebang 探针（直接解释器或经过 `env` 的 `sh`/`bash`/`zsh`/`ksh`/`dash`，Python/Fish 不命中）。探针只对无后缀文件运行，已有后缀行为不变 |
| 编辑器 | `SuDocument`（文本/文件语义）→ `SuTextViewer`/`SuPlainTextViewer`（呈现）→ `SuEditor`/`SuTextEditor`（组合）；`SuEditorService` 进程级服务、编辑器只由 view creator 经 `SuFileTypeRegistry` 创建；tab 在 `window->sharedFolder()`；`openFile()` 发 `fileOpened(path)` 供 Recent Files。`openFile/openFileAt/openFileRange` 可带 `contextPath`（导航来源文档），经 creator args[1] 传给编辑器，供语言服务继承 session；ProjectView 的 `Open`/`Open With`（Text Editor、检测到的编辑器、System Editor、`Other...` 过滤对话框）通过 `openFileWithEditor()` 在已打开时先按正常关闭流程关闭再重启目标编辑器；`Shift+Alt+Right/Left` 按 tree-sitter 节点扩展/收缩选区，双击 `{ [ ( " '` 或反引号选中配对内部，均单光标（不做多光标）。会话恢复走 QCW 的 opt-in lazy view restore：编辑器 creator 对存在的文件返回 `restoreLazily()` true，只物化当前透视中各可见 folder 的 current tab 与 shared folder 的 current tab，隐藏 tab 是 `QcwView` 占位；`SuEditorService::openFile()` 会先物化并激活同路径的 pending tab 而不是重复建 tab，`editorForFile/editorsUnder/openEditors` 只见已物化编辑器，rename/remove 通过 `updateDeferredViewArguments/discardDeferredView` 同步 pending tab。文本编码由 `SuTextEncoding` 处理：BOM 优先，其次 UTF-16 NUL 启发式、声明的项目/工作区编码、严格 UTF-8 回退；支持 UTF-8/16/32、Latin-1、System 与 Qt Core5Compat 的旧编码，无法解码时只读；`SuDocument` 保存时按原编码/BOM/换行回写，提供 reopen/save/convert with encoding，状态栏显示编码与换行；上下文菜单有 Encoding 子菜单。默认值在 Editor 页，项目覆盖在项目 File Encodings 页；该页还有有序路径编码规则（`gusu/editor/encoding/rules`，JSON）。超过语法 cap 的 C++/Rust/Python 文件用视口驱动的 lexical formatting：`SuDocumentSyntax::isSizeCapped()` 触发 `SuCppHighlighter`/`SuRustHighlighter`/`SuPythonHighlighter` + `SuViewportHighlighter`（只格式化可见区 + 80 块 margin，滚动时 `rehighlightBlock` 补新可见块；lexer 状态仍全量推进）；>512 KiB 文档跳过 lexical occurrences；LSP 文本同步监听 `QTextDocument::contentsChange`，格式刷新不再触发全文拷贝；size-capped 语法会话的折叠由 `SuFoldingController` fallback 提供：C/C++/JSON/Rust 用 brace/comment 扫描（匹配的 `{`/`}`、JSON `[`/`]`、块注释、连续 `//` 段落、C++ `#if…#endif`，字符串/注释里的括号忽略），YAML 等缩进格式用缩进范围（近似折叠，无 comment-only range）；扫描在 worker 线程，结果按 revision 应用，不阻塞打开；超过 20 000 blocks 的文档禁用/忽略 Fold All、Unfold All 与两类 Comments 全局命令，光标/折叠标记处的局部折叠仍可用；视口刷新和 placeholder 只处理可见块/可见范围，不重新高亮被折叠隐藏的块；`SuPlainTextViewer::textChanged` 由 `contentsChange` 发出，格式重绘不再触发编辑侧配对/occurrence 扫描；JSON/YAML 超 cap 用无状态视口词法 fallback，Rust 用保留嵌套块注释/raw string 状态的视口词法 fallback，Python 用保留三引号/续行字符串状态的视口词法 fallback。缩放是每编辑器状态：Ctrl++/Ctrl+=、Ctrl+-、Ctrl+0、Ctrl+滚轮，50–300%（步进 10%），状态栏 `editorZoomButton` 显示百分比并左键复位；折行时行号 gutter 的续行画 `word-wrap` 图标；`gusu/editor/showWhitespace` 控制空格/Tab 可见性，由 Edit > Show Whitespace 与 MainToolBar 的 checkable 命令共用，`wordWrap` 也有 Edit 菜单命令、MainToolBar 按钮和各 TextViewer view 的 top-right Word Wrap 按钮。见 `docs/editor-design.md` §3.1、`docs/syntax-highlighting-design.md`、`docs/folding-design.md` 与 `docs/editor-usability-design.md` §3/§6 |
| 文本编码读取 | `SuTextEncoding::defaultForPath()` 的解析顺序是 BOM → 手动 Reopen → 项目路径规则（`gusu/editor/encoding/rules`，JSON `pattern`/`encoding`，glob 语义与 Find in Files 相同，按顺序首个匹配）→ 项目编码（`gusu/editor/encoding/project`）→ 工作区默认（`gusu/editor/encoding/default`）；`SuTextEncoding::snapshot()`/`encodingForPath()` 是不访问 QSettings/project manager 的可跨线程快照。编辑器经 `SuDocument`；Find in Files 的 controller 在 GUI 线程取快照后通过 query 的 `encodingForPath` 注入 worker；VCS 工作区/历史内容、通用 diff、SQL 索引、LSP 伴随文件/预览读取、CMake/Meson 同步读取和 include 更新使用同一解析，写入仍经 `SuDocument` 保留原编码；LSP/DAP 协议、JSON 元数据、pyproject 等格式固定 UTF-8；构建 worker 线程解析的 Makefile/CTest 与 CMake/Meson 构建元数据也保持 UTF-8。路径规则只影响之后打开/重新加载的文件。见 `docs/editor-design.md` §10、`docs/search-design.md` §8.4 |
| Vim 模式 | 默认关（`gusu/editor/vim`）；实现于 `core/editor/SuVimMode.*`（每编辑器一个状态机，由 `SuTextEditorPrivate : public SuVimHost` 驱动，`eventFilter` 在补全之后、编辑器按键处理之前接管）；Normal/Insert/Replace/Visual/VisualLine/VisualBlock/OperatorPending/CommandLine；`i/a/I/A/o/O/Esc`、motions、counts、`d/c/y` + motions、text objects、`x/s/dd/cc/yy/D/C/S/Y`、`p/P`、visual `v/V/o` 与选区操作、visual block `Ctrl+V`（block motions/`d/c/y`/`I/A`/`>/<`，host 用 decoration 绘制矩形）、`r`/`R`、`.` 重复、宏 `q{a-z}`/`@{a-z}`/`@@`（按键序列记录重放）、named/append/black-hole/clipboard registers（`"a`-`"z`/`"A`-`"Z`/`"0`/`"1`-`"9`/`"_`/`"+`/`"*`）、`f/t/F/T`/`;`/`,`、`za/zR/zM`、`%`/`d%`、`>>/<<`（normal/visual/count）与 `J`、`u/Ctrl+R`、`Ctrl+D/U/E/Y`/`Ctrl+B` 滚动、`zz/zt/zb`、`H/M/L`、`/ ? n N * # g* g#`、marks `m{a-z}`/`'{a-z}`/`` `{a-z} ``/`''` 与 `Ctrl+O/I` jumplist、visual `gv`/`'<,'>` 范围、insert/change/replace 会话 undo 分组（`u` 恢复光标到变更起点）、底部 `:` 行（`QLineEdit` + 分隔线）与 `:w/:q/:q!/:wq/:x/:e/:e!/:noh`/行号/范围地址/正则 `:s`（QRegularExpression、`&`/`\1`-`\9`、`g`/`i`）/`:t/:m/:d`/`:g`/`:v`（逐行 `d`/`s`）/`:e {file}`（dirty 检查、相对路径与 `~/`）/命令行 ex/search 历史（Up/Down，QSettings 持久化，`gusu/vim/{ex,search}History`）/`:e`/`:w`/`:saveas` 路径 Tab 补全/`:normal`（A/I/dd/x/>>/<< 子集）/`:saveas`/`:w {file}`；`:q!` 走现有关闭询问；状态栏 `editorVimLabel`（录制时显示 `REC @x`）；Edit > Vim Mode 与 MainToolBar 共用同一个 checkable action（`gusu/Edit/vimMode`），直接写 `gusu/editor/vim` 并 publish；Normal/Visual/OperatorPending 画反色方块光标（`SuTextViewer::SuCursorStyle`，`CompositionMode_Difference`），Insert/Replace 保持原生细竖线。见 `docs/vim-mode-design.md` |
| 语言服务 | 通用 LSP 在 `core/lsp`（`SuLspSessionService` 会话引擎 + 各 provider 策略），**core 不含 clang 字样/策略**；`gscppclangd` 以 key `cpp`、`gsrustanalyzer` 以 key `rust` 注册 `SuLanguageService`（Eager），编辑器按 `SuLanguageIds` 消费；诊断经各自 connector + `SuLspProblems` 写入 Problems；设置键 `gusu/lsp/clangd/*`、`gusu/lsp/rust-analyzer/*`。`ensureDocumentOpenForContext()` 让导航打开的外部头文件/标准库源码复用来源工程的 session，无 context 时退回 root discovery |
| Rust 语言服务 | provider 插件 `gsrustanalyzer`（`plugins/languages/rust/analyzer`），key `rust`；root discovery 为最近 `Cargo.toml`/`rust-project.json`、不越过 project；用项目 Cargo toolchain 的 `RUSTUP_TOOLCHAIN`/`RUSTC` 起 rust-analyzer；initOptions 开 diagnostics、`files.watcher=server`、可选 checkOnSave（默认关，避免与 Build 抢 target/）、补全 resolve 支持；接受 session root 下未打开 `.rs` 文件的诊断（Problems 全工作区，session stop 清理）；owner `rust-analyzer/<path>`；设置页 `lsp/rust/rust-analyzer`。真实集成测试工具缺失时 77 skip。见 `docs/rust-language-design.md` §6 |
| Python 语言服务 | 语言插件 `gspythonanalyzer`（`plugins/languages/python/analyzer`），key `python`；按环境优先的工具模型选择主类型检查器 basedpyright/pyright/pyrefly/ty，查找顺序 Env（项目解释器环境）→ PATH → uvx，支持可执行文件覆盖；通过 `workspace/configuration` 返回 `python.pythonPath`；root discovery 为 `pyproject.toml`/`setup.py`/`setup.cfg`/`requirements.txt`/`Pipfile`/`poetry.lock`/`uv.lock`/`hatch.toml`/`.git` 且不越 project；设置页 `lsp/python/tools` 同时选择 Ruff/Black 格式化工具及其可执行文件覆盖（`gusu/python/tools/formatter`、`gusu/python/tools/<id>/executable`），显示类型检查器/格式化工具查找状态，表单标签随语言事件重译；owner `python-lsp/<path>`。真实集成测试工具缺失时 77 skip。工作稿见 `devlog/gusu-python-ide/design.md` |
| 搜索 | `SuSearchResultsService` 是 `QObject`+`SuService`：服务持有每窗口会话（`SuSearchSessionState`）并发 `searchResultsShown`/`searchingStarted`/`searchMatchesAppended`/`searchCancelling`/`searchingEnded`/`searchCleared`，面板是纯消费者；view/model 位于 `gssearchresultsview`，不是公共头文件。Find References 是一次 search；Find in Files 用同一面板的流式会话；四种 scope + glob + 未保存 buffer 快照 + regex/Replace；结果会话内、不持久化；Rename/Replace 走 `SuSearchResultApplier`。见 `docs/search-design.md` |
| Diff/Console | diff 属于 editor（`SuDiffEngine`/`SuDiffModel`/`SuDiffView`），VCS 只消费；`SuConsole` 是只读 append-only 视图（viewer + find bar + Stop/Clear），不复用 `SuTextEditor`/`SuDocument`；console 与 unified diff 跟随 `gusu/editor/wordWrap`，side-by-side diff 固定 NoWrap 以保持左右行对齐 |
| Debug | Debug 拆为 Debug/Variables/Registers/Break Points/Debugger Console 视图；Debug/Variables 用 `SuTreeView`，Registers/Break Points 用 `SuTableView`；原始状态在 `SuDebugSession`；Variables 按 DAP `presentationHint` 只合并 locals/arguments（过滤 globals/registers），C++ pointer/reference 的合成 `value` 层折叠为对象字段（指针行显示为 `*this`/`*ptr`，Type 显示目标类型而不是指针类型）；Variables 在同一 thread/frame 内跨 stop 按变量名原地合并值/类型/reference（不清树，只 dataChanged），并保留展开路径；换 frame 清空；从 Executables 启动，origin window 自动切到本 profile 的 Debug 透视（C++ `gusu.SuCppDebugPerspective` / Rust `gusu.SuRustDebugPerspective`）；Rust 首次调试时按 scope 懒扫描 debugger，优先 LLDB/lldb-dap；debuggee 输出进 Run console，adapter 输出/REPL 在 Debugger Console；断点用 line+anchorText，打开文档期间用游标跟随行移动；Break Points 首列按 `SuProjectManager::displayPathFor()` 显示 `project/relative/path:line`（项目外文件保留原路径） |
| VCS | Git 可选模块；提供状态装饰 + Changes + diff/stage/commit + History + remote/merge/rebase/stash + branch/tag + amend；Pull 策略 `ff-only`/`merge`/`rebase` 按**项目**存（GusuProject.ini `vcs/pullMode`，workspace `gusu/vcs/pullMode` 是默认值），`Vcs > Pull Mode` 子菜单三项互斥切换、外加 `Use Workspace Default` 清除项目覆盖；Fetch/Pull/Push 带 `--progress`，命令执行期间登记到 Processes/状态栏，原始输出经服务 `remoteStarted`/`remoteOutput` 流到 VCS console（`gsvcsconsole`，视图 `gusu.SuVcsConsole`，Vcs 菜单触发时 reveal），无 `gsvcsservice` 时全部降级。Project/Editor 装饰是消费方插件自己的 connector（ProjectView 侧、Editor 侧各一份），`core/vcs` 只保留 service 契约和 VCS 自身 UI，不反向包含 Project/Editor 模型。见 `docs/vcs-design.md` |
| 新建文件 | `File > New` 的 `C++ Class` / `C/C++ Header File` / `C/C++ Source File` 由 `SuCppWindow` 注册命令 + 窗口级 handler（不依赖 ProjectView 为当前视图）；模板文本在 `plugins/contracts/SuCppTemplates.h`，用户覆盖键 `gusu/cpp/templates/*`、空值=用内置默认；占位符 `${name}/${namespace}/${namespaceOpen}/${namespaceClose}/${guard}/${year}/${user}/${project}`；目标目录优先取 `SuProjectView::targetDirectory()`（选中文件夹/文件所在目录/项目根），其次当前编辑器目录；`SuCppNewFile` 负责命名、不覆盖（`NewOnly`）与失败回滚；创建成功后经 `SuProjectBuildFileSync::pathsCreated()` 同步构建文件（见下文“项目资源↔构建文件同步”）。见 `docs/new-file-templates-design.md` |
| CMake 编辑器 | 语言插件 `gscmakeeditor`（`gusu.SuCmakeEditor`），`plugins/languages/cmake`；`SuFileType` 支持**精确文件名**维度（`CMakeLists.txt`，`.txt` 后缀不会被后缀表抢走），`*.cmake`/`*.cmake.in` 走后缀；语言数据 `suCmakeTreeSitterLanguage()` 用 vendored tree-sitter-cmake v0.7.6（本地 scanner 补丁：初始 token 非 `BRACKET_ARGUMENT_OPEN`，避免错误恢复把整文件吞成 bracket content）、curated 无谓词 highlights 查询与上游 folds 查询、128 KiB cap、**无词法回退**（引擎不求值谓词，上游查询不可直接用）；源列表关键字（`PRIVATE`/`FILE_SET`/`HEADERS` 等）由 `SuTreeSitterLanguage::refineCaptureRoles` + `SuCmakeHighlighter::refineCaptureRole()` 按值着色（引擎钩子，C/C++ 不受影响）；折叠由 `setDocumentSyntax()` 自动装，Outline 行来自共享的 `SuCmakeFileModel`，diff/History 走 `SuSyntaxHighlightProvider`；注释用 `#`（`toggleLineComment()` 与行尾注释 `toggleEndOfLineComment()` 都是 `SuTextEditor` 的虚操作，CMake editor override 并复用共享行处理；两个动作都在右键菜单里）；不做补全/格式化/结构化编辑；Ctrl+click / F12 打开引用的源/头文件、`add_subdirectory` 的 CMakeLists 与 `include()` 路径（Ctrl 悬停加下划线与手型光标，变量/生成器表达式不展开）；保存 CMake 文件后按设置后台 configure（`*.cmake.in` 是模板，不触发 configure）。见 `docs/cmake-editor-design.md` |
| Meson 编辑器 | 语言插件 `gsmesoneditor`（`gusu.SuMesonEditor`），`plugins/languages/meson`；精确文件名 `meson.build`/`meson.options`/`meson_options.txt`；vendored tree-sitter-meson v1.3.0（MIT），上游 predicate-free highlights/folds，`conditional`/`repeat`→Keyword、`boolean`→Builtin；无词法回退；折叠、diff/History 快照高亮，注释用 `#`；Ctrl+click 打开字面路径/`subdir()` 目录的 `meson.build`（悬停下划线/手型）；不做完成/格式化/Outline/语言服务。项目资源同步：host `SuProjectBuildFileSync` 路由 + `SuMesonProjectSync`/`SuMesonFileModel`，只改最近 `meson.build` 的唯一 target 的字面源与 `files()`，变量/list/多 target 拒绝。见 `docs/meson-editor-design.md` §4 |
| Makefile 编辑器 | 语言插件 `gsmakeeditor`（`gusu.SuMakeEditor`），`plugins/languages/make`；精确文件名 `GNUmakefile`/`Makefile`/`makefile` 与 `*.mk`；vendored tree-sitter-make v1.1.1（MIT），curated predicate-free highlights/folds；Ctrl+click/F12 打开 prerequisite/`include` 路径（`$`/`%`/`*`/`?` 不展开，悬停下划线/手型）；`#` 注释；Tab 始终插入真实 TAB（recipe 要求，不受全局 Insert spaces 影响）；diff/History 快照高亮；不做 Makefile 源列表同步（Make 无可移植源列表模型）。见 `docs/make-editor-design.md` |
| Rust 编辑器 | 语言插件 `gsrusteditor`（`gusu.SuRustEditor`），`plugins/languages/rust/editor`；后缀 `rs`（`build.rs`/`main.rs` 同等）；vendored tree-sitter-rust v0.24.2（MIT，ABI 15，含 raw-string scanner），curated 无谓词 highlights/folds，`captureRoles` 把 `function.macro`→Macro、`attribute`→Preprocessor、`label`→Type、`type.builtin`/`variable.builtin`→Builtin；SCREAMING_SNAKE/CamelCase 值由 `SuRustTreeSitterHighlighter::refineCaptureRole()` 按值改 Builtin；宏 `token_tree` 内后跟 `(` token tree 的函数调用（含 turbofish）捕获为 Function；超 128 KiB 或 grammar/query 不可用时用词法回退 `SuRustHighlighter`（嵌套块注释/raw string 跨行状态、viewport 驱动），折叠走共享 brace/comment fallback；折叠 block/declaration_list/field_declaration_list/enum_variant_list/use_list、多行块注释，连续 `//` 注释（≥3 行）作为段落折叠；Outline 由共享基类 `SuLspOutlineModel`（C/C++ 共用）请求 rust-analyzer `documentSymbol`，`SuRustOutlineModel` 先用语法树行（mod/impl/trait/struct/enum+variants/fields/fn/const/static/type/macro_rules，300ms debounce）立即兜底，LSP 不可用/失败/空答案时保留语法树行；diff/History 走快照高亮；LSP 支持按 `SuLanguageIds::Rust` 取服务。见 `docs/rust-language-design.md` |
| Python 编辑器 | 语言插件 `gspythoneditor`（`gusu.SuPythonEditor`），`plugins/languages/python/pythoneditor`；后缀 `py`/`pyi`；vendored tree-sitter-python v0.25.0（MIT，ABI 15），curated 无谓词 highlights/folds，`SuPythonTreeSitterHighlighter` 细化 builtin 函数/类型、`self`/`cls` 与 SCREAMING_SNAKE 常量；超 128 KiB 或 grammar/query 不可用时 `SuPythonHighlighter` 视口词法回退（三引号/续行字符串跨 block 状态），折叠走 indentation fallback；tree-sitter 折叠用 `(block) @fold_suite`，由 controller 将 range 锚到 block 的父 header 并隐藏整个 suite：def/class/if/elif/else/for/while/with/try/except/finally/case 各只折叠自己的 body，try 的 except/finally 保持可见；bracket（list/dict/set/tuple/参数/实参）保留闭合括号；不直接捕获 `block` 或 `decorated_definition`；`(comment) @comment` 折叠连续 ≥3 行 `#` 段落，独立的 module/block 多行三引号字符串用 `@comment_fold_full` 按注释块折叠（只留首行）；Outline 由共享 `SuLspOutlineModel` + 语法树 class/function 兜底；diff/History 快照高亮；LSP 按 `SuLanguageIds::Python` 取服务；右上角工具栏和右键菜单提供 Run/Debug Current File（不经 `SuIdeWindow` 的通用 Run 命令，避免影响 C++/Rust profile）；Enter 在单/双引号及前缀字符串内通过 `stringLineBreakInsertion()` 加续行反斜杠拆成两个相邻字面量，三引号、f-string 插值和 `#` 注释保持普通换行，大文件走词法 fallback；Format 命令用外部 Ruff/Black（`SuPythonTool::locateFormatter()`，Env→PATH→uvx，Ruff 优先、Black 回退，`--stdin-filename` 保留文件上下文），外部工具缺失时回退 LSP `textDocument/formatting`；所有编辑器的可见空白字符沿用注释色（`SuHighlighter::highlightBlock()`），通用纯文本编辑器安装同名基础高亮器 |
| Python IDE profile | 独立产品 `gusu_python`（`apps/gusu_python`，`gusupython` bucket）：`SuPythonWindow`/perspective/debugperspective/projectview、`SuPythonProjectCreator`（`pyproject.toml`/`requirements.txt`/`main.py`）、`SuPythonToolchainProvider` + Interpreter 页（System/Virtualenv/Conda/Pipenv/Poetry/uv/Hatch，`SuInterpreterStore`）、`SuPythonBuildSystem`（id `python`，无 configure/build，`.py` 作为 `Script` artifact，`runnerProgram`=选定解释器，`debugAdapterProgram`=debugpy）。`SuPythonWindow` 以 Build UI 关闭构造：无 Build 菜单/构建配置下拉框/Build Settings/Refresh Executables，不注册 Python Build 或 Steps 页；主工具栏 `pythonInterpreterSelector` 写项目 `build/python/defaultToolchain`（通过 `SuIdeWindow::addProfileToolBarItems()` 插入）。编辑器、Run 菜单与 `gspythonrun` 视图共享 `SuPythonExecution` 运行配置和 debugpy 请求；类型检查器 LSP 通过 build request 的 `interpreter`/`toolchainOptions` 解析项目解释器；Python 项目视图默认启用 `pythonCaches` 过滤 |
| TOML 编辑器 | 语言插件 `gstomleditor`（`SuTomlEditor`，视图类型 `gusu.SuCargoTomlEditor` 为会话兼容名），`plugins/languages/toml`；`.toml` 后缀加精确文件名 `Cargo.lock`；vendored tree-sitter-toml v0.7.0（MIT），table/key/string/number/boolean 高亮与 table/array/inline-table 折叠；Ctrl+click/F12 打开存在的字面路径，目录解析到其 `Cargo.toml`（`path = "../dep"`、workspace members）；`#` 注释；diff/History 快照高亮；不解析依赖解析/特性/workspace 继承，不做依赖同步。见 `docs/cargo-editor-design.md` |
| JSON 编辑器 | 语言插件 `gsjsoneditor`（`SuJsonEditor`，视图类型 `gusu.SuJsonEditor`），`plugins/languages/json`；`.json` 后缀；vendored tree-sitter-json v0.24.8（MIT），key→Field、string/number、true/false/null→Builtin、escape/comment 高亮与 object/array 折叠；严格 JSON 不支持注释切换（`supportsLineComments()`/`supportsBlockComments()` 为 false）；diff/History 快照高亮；不做校验/格式化/LSP/Outline；超 128 KiB 不建 tree-sitter session，`SuJsonHighlighter` 无状态视口词法回退，折叠走共享 brace/comment fallback。见 `docs/json-editor-design.md` |
| YAML 编辑器 | 语言插件 `gsyamleditor`（`SuYamlEditor`，视图类型 `gusu.SuYamlEditor`），`plugins/languages/yaml`；`.yaml`/`.yml` 后缀；vendored tree-sitter-yaml v0.7.2（MIT，core schema），key→Field、标量、comment、anchor/alias→Variable、tag→Type、directive→Keyword 高亮与 mapping/sequence 嵌套值折叠（key/dash 行起折）；`#` 行注释，无块注释；diff/History 快照高亮；不做 schema 校验/格式化/LSP/Outline；超 128 KiB 不建 tree-sitter session，`SuYamlHighlighter` 无状态视口词法回退（block scalar body 不高亮；block scalar 前缀扫描按 `contentsChange` 失效，视口查询为 O(1)），折叠走共享缩进 fallback；tree-sitter 折叠按 mapping pair/sequence item 的 key/dash 行起折并隐藏整个嵌套值（`@fold_full`）。见 `docs/yaml-editor-design.md` |
| XML 编辑器 | 语言插件 `gsxmleditor`（`SuXmlEditor`，视图类型 `gusu.SuXmlEditor`），`plugins/languages/xml`；`.xml`/`.xsd`/`.xsl`/`.xslt`/`.plist`（不声明 `.svg`，图片查看器保持默认）；vendored tree-sitter-xml v0.7.0（MIT，XML grammar；scanner include 适配扁平 `src/` 布局）；元素/注释/CDATA/声明折叠；`<!-- -->` 块注释、无行注释；diff/History 快照高亮；无 LSP/校验/格式化/Outline；超 128 KiB 纯文本 + 缩进折叠 fallback。见 `docs/xml-editor-design.md` |
| HTML 编辑器 | 语言插件 `gshtmleditor`（`SuHtmlEditor`，视图类型 `gusu.SuHtmlEditor`），`plugins/languages/html`；`.html`/`.htm`（不声明 `.xhtml`）；vendored tree-sitter-html v0.23.2（MIT）；tag/attribute/comment/entity 高亮，元素/script/style/注释折叠；`<!-- -->` 块注释、无行注释；script/style 内容保持 raw text，不做嵌入语言；三种源码/预览模式（默认仅预览）、静态 `SuHtmlView` 预览、预览 Find；无 LSP/校验/Outline；超 128 KiB 纯文本 + 缩进折叠 fallback。见 `docs/html-editor-design.md` |
| CSS 编辑器 | 语言插件 `gscsseditor`（`SuCssEditor`，视图类型 `gusu.SuCssEditor`），`plugins/languages/css`；`.css` 后缀（不声明 SCSS/Less）；vendored tree-sitter-css v0.25.0（MIT）；selector/property/value/at-rule/function 高亮，块折叠；`/* */` 块注释、无行注释；无 LSP/校验/格式化/Outline；超 128 KiB 纯文本 + 缩进折叠 fallback。见 `docs/css-editor-design.md` |
| Shell 编辑器 | 语言插件 `gsshelleditor`（`SuShellEditor`，视图类型 `gusu.SuShellEditor`），`plugins/languages/shell`；`.sh`/`.bash`/`.zsh`/`.ksh` 后缀、常见 dotfile 精确文件名和无后缀 shebang 探针（Fish 不声明）；vendored tree-sitter-bash v0.25.1（MIT）；comment/string/command/variable/keyword/number/operator 高亮，函数/条件/循环/case/compound/subshell/heredoc 折叠；`#` 行注释、无块注释；无 LSP/执行/shellcheck/Outline；超 128 KiB 纯文本 + 缩进折叠 fallback。见 `docs/shell-editor-design.md` |
| SQL 编辑器 | 语言插件 `gsqleditor`（`gusu.SuSqlEditor`，`plugins/languages/sql/editor`）与内置语言服务插件 `gssqllanguage`（key `sql`，`plugins/languages/sql/language`）；`.sql` 后缀；vendored tree-sitter-sql v0.3.13（MIT，ABI 15），上游 highlights + 本地 folds，`--` 行注释 / `/* */` 块注释，128 KiB 以上用无状态 `SuSqlHighlighter` 视口词法回退；范围：语法/折叠/快照高亮、`SuLspOutlineModel` Outline、项目 `.sql` DDL 索引、关键字/函数/表/列补全（`FROM`/`JOIN`/`UPDATE`/`INTO` alias 解析）、表/列 hover、跳转 DDL 定义；不做方言设置、数据库连接、查询执行、格式化、诊断、references、rename、type hierarchy；不做 `ALTER TABLE` 合并/视图列推断。见 `docs/sql-editor-design.md` |
| 项目资源↔构建文件同步 | `core/project/SuProjectResourceSink` 由 `SuProjectFileOperations` 在磁盘操作成功后上报（创建/移动/删除；删除目录先展开成文件）；服务契约 `SuProjectBuildFileSync`（含 `pathsCreated/Moved/Removed` 与 `addExistingFiles`）由 host router 注册：`gscmakeeditor` 与 `gsmesoneditor` 各注册一个 backend，按 path 路由，ProjectView 经 `setResourceSync()` 注入并驱动右键 `Add Existing Files...`；引擎 `SuCmakeFileModel` 做文本级编辑（`SuTextEdit` + expected，打开中的 buffer 一个 undo 步骤，未打开走 `SuDocument`）；策略：最近 CMakeLists、唯一 target（字面或同文件 `set()` 解析）才改，`target_sources`/FILE_SET 优先，`add_executable`/`add_library` 与 Qt 的 `qt_add_executable`/`qt_add_library`/`qt_add_plugin`（含 `qt6_*`）同等对待（其 `CLASS_NAME` 等关键字值不算源），变量/glob 不猜，头文件也加入，删最后一个源/多 target/语法错误一律拒绝并写 Problems（owner `cmake-sync/<project>`）；项目开关是 ProjectView 右键可勾选项 `Manage Project Files`（默认开，写 `GusuProject.ini` 的 `build/cmake/manageBuildFiles`，**不在 Preferences 里**），关掉后只保留手动动作。Meson 同样参与：`SuMesonProjectSync` 只改最近 `meson.build` 的唯一 target 的字面源/`files()`，拒绝变量、list 与多 target；Make 没有可由 IDE 持有的源列表概念，明确不参与（见 `docs/meson-editor-design.md` §4）。见 `docs/project-cmake-sync-design.md` |
| Build 设置 | 构建输出、诊断解析和运行输出使用每流独立的 `SuTextStreamDecoder`，按 Global `gusu/tools/encoding`（默认 `System`，即 locale 编码）解码；编译器/调试器/解释器扫描也用同一键；stdin 按同一编码编码，无法表示的字符报错且不发送。MSVC 构建给 gusu 源文件加 `/utf-8`。没有通用 `build` 页；并行 jobs、额外 build 参数、默认 toolchain 是每个 build-system 页的字段（`gusu/build/<systemId>/{parallelJobs,buildArguments,defaultToolchain}`，项目 INI 去 `gusu/`）。构建前保存/运行前构建在 Global 页（`gusu/build/saveBeforeBuild`、`buildBeforeRun`）。`SuBuildSystemDescriptor`/`SuToolchainDescriptor` 声明 tools/options/compilerKinds；`SuToolchainProvider` 的 tools/options 保留为发现回退。`SuBuildSettingsPage` 渲染描述符、section 覆盖与 `ToolchainChoice` 预览。`SuCompilerStore`（`gusu/toolchain/cpp/entries` 与 `gusu/toolchain/rust/entries` JSON）保存编译器/工具链列表；选中条目由 `SuBuildServiceImpl::resolveRequest()` 填入 `request.tools`/`toolchainOptions`：C/C++ 条目填 `cc`/`c++`，CMake 生成 `-DCMAKE_C_COMPILER:FILEPATH` / `-DCMAKE_CXX_COMPILER:FILEPATH` / `-DCMAKE_TOOLCHAIN_FILE:FILEPATH`；Rust 条目填 `rustc` 与 `RUSTUP_TOOLCHAIN`。Python 解释器列表存于 `SuInterpreterStore`（`gusu/toolchain/python/interpreters`），`SuToolchainDescriptor::entriesAreInterpreters` 为 true 时把选中条目填成 `request.tools["python"]` 与 `toolchainOptions/interpreter`；Python profile 不注册 Build/Steps 页，解释器由主工具栏 selector 写入项目 `build/python/defaultToolchain`，运行配置见 `gspythonrun`，适配器 `hasBuildStep=false`。Cargo 页：cargo/profile/features/target/locked/offline + parallelJobs/buildArguments + defaultToolchain。Build Steps 是每个 configuration 的四条有序步骤列表（`SuBuildSteps`：configure/build/install/clean，`SuBuildConfiguration::steps`，项目 INI `build/configuration/<id>/steps` JSON 对象）：默认每条只有 System 步骤（适配器对应动作的命令），用户可加 Custom Process Step 并调整顺序；`SuBuildServiceImpl` 按 Action 展开（Build = configure→build，Rebuild = clean→configure→build），命令步骤输出不进诊断解析器，失败为 `<Action> step '<name>' failed.`；项目页在子系统页下一层 `cpp/build/systems/{cmake,meson,make}/steps` / `rust/build/systems/cargo/steps`（`SuBuildStepsPage`，四个 tab），System 行用 `buildCommandPreview(project, configuration, action)` 显示真实命令；主工具栏 combobox 与 Build Settings 命令（`SuProjectSettingsDialog`，列出 `cpp/build/systems/` 下的项目页）入口；Configure/Build/Rebuild/Clean 命令标签带当前 configuration（如 `Build (Debug)`），ProjectView 右键共享同一批 QAction。见 `docs/build-steps-design.md`。generator/compiler/toolchain file 变化清 CMake cache 并自动 reconfigure；Meson 编译器/backend 变化清 Meson 配置状态（meson-private 等，不删目录本身）；Make 生成项目默认 build 目录=`build/<configuration>`（`build/debug`、`build/release` 各有 Makefile/sources.mk，根 Makefile 按 BUILD_TYPE 分发）；现有项目识别根 Makefile、`Debug`/`Release`、`build/*/` 配置目录并自动选用对应 build dir，手写项目没有配置目录 Makefile 时回退项目根，无内置 configure，可选 Bear（`gusu/build/make/exportCompileCommands` + `bearArguments`，工具 `bear`）在显式 Configure 时执行 `bear -- make` 生成 compile_commands.json；configuration 的 `buildType` 默认以 `BUILD_TYPE=Debug|Release` 传给 make（`buildTypeVariable` 可改名，空值禁用），Makefile 自行映射到 flags |
| Preferences | 页面树按 Global / Appearance / C/C++ / Rust / Editor / Language Service / Notifications / Version Control 组织；QCW `QcwPreferencesManager::registerCategory()` 提供类别标题与同级顺序，`registerGusuPreferenceCategories()`（`core/workbench/SuPreferenceCategories.cpp`）注册；无 page 的中间类别由 `registerGusuPreferenceOverviews()` 自动注册 `SuPreferencesOverviewPage`，显示描述和子页链接。Global 页：`gusu/global/askAtStartup`（平台 QSettings，启动前可读）、`gusu/build/saveBeforeBuild`、`buildBeforeRun`、autosave 键（`gusu/editor/autosave/*`；页面标注自动保存未启用）、`gusu/tools/encoding`（构建/运行/工具链输出解码，默认 System）。C/C++：`cpp/build/toolchains`（`SuCompilerPreferencesPage`；GCC/Clang/MinGW/MSVC 扫描、手动条目、Re-detect；`gusu/toolchain/cpp/entries` JSON）、`cpp/build/systems/cmake`、`cpp/build/systems/meson`、`cpp/build/systems/make`、`cpp/build/debugger`（`SuDebuggerPreferencesPage`；GDB 14+/`lldb-dap`；`gusu/debug/cpp/*`）、`cpp/file-naming`（`gusu/cpp/fileNaming/*`）、`cpp/file-header`（`gusu/cpp/fileHeader/*`）、`cpp/file-templates`、`cpp/outline`。Rust：`rust/build/toolchains`（`SuRustToolchainPreferencesPage`；`rustup toolchain list` 扫描 + 手动 rustc + Re-detect，`gusu/toolchain/rust/entries` JSON）、`rust/build/systems/cargo`（含 `defaultToolchain`，填 rustc/RUSTUP_TOOLCHAIN）、`rust/build/debugger`。Editor：`editor` 公共页（含 `gusu/editor/encoding/{default,newFileBom,newFileLineEnding}`）+ `editor/cpp`（`gusu/editor/cpp/formatOnSave`）。Language Service：`lsp/cpp/clangd`（键仍是 `gusu/lsp/clangd/*`）。Version Control：`vcs/git` + `appearance/version-control`。项目级 Preferences 由 `SuProjectPreferences` 工厂注册：`cpp/build/systems/cmake`、`cpp/build/systems/meson`、`cpp/build/systems/make`、`rust/build/systems/cargo`、对应的 `.../steps`（Steps，键 `build/configuration/<id>/steps`），以及 `cpp/build/debugger`/`rust/build/debugger`（项目只写 `debug/debugger` 选择机器级列表中的一个 debugger）和 `editor/encoding` File Encodings 页（项目键 `gusu/editor/encoding/{project,rules}`；路径规则见“文本编码读取”行）；toolchain/debugger 列表本身是机器级。页面/键细节见 `docs/preferences-plan.md` 与 `docs/preferences-design.md` |
| Occurrences | 两类：①搜索/Find References 结果由 Search Results 面板通过窗口主题 `win/gusu/search/matches`（payload `path` + `ranges` = 1-based `[startLine,startColumn,endLine,endColumn]`）发布给当前编辑器，编辑器在 owner `search/results` 下画命中，上限 2000；②光标所在 symbol 的 occurrences 由编辑器自己算（owner `occurrences`，有 LSP 时用 documentHighlight，否则 lexical）。右侧 ruler：`SuOverviewRuler` 按 block 比例绘制，owner 分别为 `problems`/`search/results`/`occurrences`，按 kind 优先级 Error > Warning > Info > Note > Search > Occurrence 合并，tooltip 聚合；每个 mark 携带来源 range 的字符偏移，点击跳到精确位置（occurrence 落在 symbol 上，所以 occurrences 不会因定位消失）并居中；设置键 `gusu/editor/overviewRuler`（默认开），与左侧 gutter/inline 开关独立 |
| 主工具栏 | `SuIdeWindow::setupMainToolBar()` 在 `postSetupUi()` 建一条窗口级 `mainToolBar`，`addTopToolBar()` 放进 top area（perspective tool bar 之前），**不随 perspective 变化**；单 action 用窗口 command action 本体，New/Open Recent 是手工菜单按钮（contribution 不能带菜单），Back/Forward 是带方向历史列表下拉的 `MenuButtonPopup`，Previous/Next Edit Location 是普通按钮（经典 IDE 无列表）；Build 组含 Build、`mainToolBarBuildConfiguration` combobox（活动 configuration，切换写 `build/activeConfiguration` 并刷新 artifact）与 Build Settings（`SuBuildActionIds::Settings`，打开 `SuProjectSettingsDialog`，同时是 Build 菜单第一项）；Build 组只在 profile 以 Build UI 开启构造时加入；`addProfileToolBarItems(QToolBar*)` 在 Build 组后、Edit 组前插入 profile 控件（Python 放 `Python:` 标签和 `pythonInterpreterSelector`）；Edit 组含 Find References、Find in Files、Format、Vim Mode、Word Wrap 与 Show Whitespace，后三者是 Edit 菜单共用的 checkable 命令（分别写 `gusu/editor/vim`、`gusu/editor/wordWrap`、`gusu/editor/showWhitespace`）。见 `docs/main-toolbar-design.md` |
| Window 标题 | `SuIdeWindow` 统一维护：当前 perspective 任一可见 Folder（shared / docked / floating，排除 minimized）的 **current tab 是 editor** 时，就用该 editor 的 tab text（优先 current-view editor，其次仍为所在 Folder current tab 的 last active editor，再否则任一可见 Folder 的 current tab editor；同名文件带消歧目录）加 ` - <application display name>`，与 current view 当前是哪个无关；没有这样的 editor 时用当前项目名（ProjectView 当前选中项目，否则第一个打开的 project）加同样后缀，再否则只显示 application display name；跟随 current view、编辑器标题、ProjectView 选择与 project 增删/开关/重命名/迁移更新 |
| 导航 | Navigate 菜单由 `SuWindow` 创建（`gusu/Navigate`），位于 Run 与 Vcs 之间：Go to Definition（复用 Edit 命令）、Go to Line（Ctrl+L）、Back/Forward（Alt+←/→）、Previous/Next Edit Location（Ctrl+Alt+←/→）与两个列表子菜单；C++ 窗口只追加 Switch Header/Source（插在 Go to Line 与 Back 之间）。访问历史由每窗口一份的 `SuNavigationHistory` 维护（不持久化），按经典 IDE 语义：Back/Forward 是**位置级**导航历史（`path+line+column`，同一文件可多条，容量 50；`currentViewChanged`、`NavigationStartTopic`、`NavigationTopic` 记录，新导航截断 forward，回放用 `openFileAt` 精确恢复并抑制记录）；Previous/Next Edit Location 是**追加式**编辑位置历史（容量 15、同文件 30 字符内邻近合并、新编辑重置 anchor，Previous/Next 在两端停留；`SelectionTopic` 的光标移动只结束遍历方向）。经典 IDE 的编辑历史是 workbench 全局，gusu 中每窗口一份。历史快照（`.gusu-history-*`）不记录。见 `docs/navigation-design.md` |
| 视图外观 | 树/表统一 26px 行高（`QcwFixedRowHeightItemDelegate::RowHeight`）、16px 图标、树缩进 16px（`QcwTreeView::Indentation`）、overlay scrollbar；树/表由 `QcwTreeView`/`QcwTableView` 构造时给默认值，子类自绘 delegate 必须派生自 `QcwFixedRowHeightItemDelegate`；不在 Su 家族的对话框视图（`QTreeWidget`/`QListWidget`）调 `SuItemViewDefaults::apply()`；`SuTreeView` 的 pane 用 `QcwSplitter`；`sortable=false` 的 `SuTreeView` 必须清掉 QcwTreeView 继承来的 column-0 排序，保持模型行序。`gusu_view_defaults_test` 守护这些不变量 |
| 图标 | 统一用 vendored codicons（`core/resources/icons/codicons/`，659 个 16×16 SVG）+ `SuIcons` palette 着色；例外：`vim.svg` 是 vendored Teenyicons Vim 线框图标（MIT，文件头保留通知），不是 codicon；名字契约在 `core/contracts/SuIconNames.h`；不依赖桌面图标主题，不新增 `QIcon::fromTheme`/`:/gusu/icons/*.svg`（应用 logo 例外）。诊断严重级用固定色 `SuIcons::pixmap/icon`。view toolbar 显式 16，主题 `QToolBar { icon-size: 16px; }` 兜底 |
| 界面翻译 | gusu 自带 `translations/gusu_zh_CN.ts/.qm` 与 `gusu_zh_TW.ts/.qm`；`SuWorkbench::configureResourcePaths()` 注册 catalog base `gusu`，QCW 在创建插件/窗口前应用 `appearance/language`；CMake 把 catalogs 复制到 `share/gusu/translations`，构建树、安装与打包共用。`tr()` 的 context 由 `Q_OBJECT` 决定；私有 helper 用 `Q_DECLARE_TR_FUNCTIONS(Owner)`，不要用 `owner->tr()`，否则 lupdate 提取不到。实时切换：偏好页经 `SuPreferencesPage` 虚钩子 `retranslateUi()`；`SuWindow`/`SuIdeWindow` 覆盖 `QcwWindow::retranslateUi()` 重注册命令元数据并重设菜单/工具栏；`QcwView` 子类只覆盖 `retranslateUi()`；`SuWorkbench::retranslateGlobalActions()` 重注册偏好类别与 overview。模态对话框阻断语言切换，下次打开即用新语言；non-modal 的 Find In Files 与 Preferences 对话框实时刷新。详见 `docs/translations.md`；`gusu_translations_test` 与 `gusu_rust_window_test` 守护目录发现、真实页面事件路径和已打开主窗口的实时切换 |
| 测试 | `GUSU_BUILD_TESTS` 默认 ON；测试是普通可执行、打印 `ok:`/`FAIL:`；ctest 共 189 个测试。真实 Git/clangd/gdb/lldb/meson/make 测试在工具缺失时 skip；不依赖网络 |

## 5. 仓库布局

```text
apps/gusu_cpp/        应用入口；SuWorkbench 负责 workspace 解析/锁/启动
apps/gusu_rust/       Rust IDE 入口（app 名 gusu_rust，窗口 gusu.SuRustWindow）
apps/gusu_python/     Python IDE 入口（app 名 gusu_python，窗口 gusu.SuPythonWindow）
core/common/          服务宿主、通用视图基类/Console/Outline、SuProcessRunner、Problems、搜索服务/类型、SuIcons
core/contracts/       稳定 id/主题/路径/文本/diff/VCS 契约
htmlview/             独立共享库 gusuhtmlview：SuHtmlView（litehtml + QPainter 的静态 HTML 视图）与内部 SuHtmlContainer
core/project/         SuProject、ProjectManager、ProjectView、过滤、workspace/settings
core/editor/          SuDocument/SuTextViewer/SuEditor、diff、find、completion、语法树/高亮、折叠
core/lsp/             通用 LSP 契约/会话引擎（SuLspSessionService）/客户端/帧解析/编辑器支持/诊断
core/build/           SuBuildService、构建类型/parser/SPI/artifact/gate、Build Steps（SuBuildSteps*）
core/run/             SuRunService、SuDebugService、DAP client、debug session、断点
core/vcs/             VCS service 契约、diff/history opener、文件/仓库 controller、装饰
core/workbench/       SuWorkbench、SuWindow、SuPerspective
plugins/contracts/    view type/窗口 key/语法高亮 provider 常量（header-only）
plugins/ide/common/   共享 IDE profile 窗口：SuIdeWindow（Build/Run/Debug 菜单、主工具栏、导航历史）
plugins/              buildservice/editorservice/console/runservice/executablesview/problemsview/processesview/searchservice/searchresultsview/diffview/debug/vcs/outline/typehierarchy/languages/ide 插件
                      languages/cpp：C/C++ 编辑器与 clangd；languages/cmake：CMake 编辑器 + 构建文件同步；languages/meson：Meson 编辑器；languages/make：Makefile 编辑器；languages/toml：TOML 编辑器；languages/json：JSON 编辑器；languages/yaml：YAML 编辑器；languages/xml：XML 编辑器；languages/html：HTML 编辑器；languages/css：CSS 编辑器；languages/shell：Shell 编辑器；languages/sql：SQL 编辑器与内置 DDL 语言服务；languages/rust：Rust 编辑器（高亮/折叠/快照/Outline）；languages/python：Python 编辑器与类型检查器 LSP；languages/image：只读图片查看器编辑器（`gsimageeditor`，共用 core `SuImageViewer`）；languages/markdown：Markdown 编辑器（词法高亮、源码/预览、`SuHtmlView` 预览）；languages/generic：默认纯文本编辑器（`gsgenericeditor`）
                      ide/rust：Rust 项目/Cargo 构建/Rust 工具链 + Rust IDE profile（window/perspective/debugperspective/projectview）；ide/python：Python 项目/解释器/构建 + Python IDE profile
thirdparty/           QCW 子模块（含 qcw-docking）、vendored tree-sitter、md4c、litehtml（含 gumbo）
tests/                测试可执行；见 `tests/CMakeLists.txt` 与各测试源码
docs/                 设计文档；见 §3
```

## 6. 关键接缝

- **QCW**：`QcwView` 提供 `commandHandlers()`、`statusBarWidget()`、`topRightToolBar()`、
  `subscribeWindowTopic()`、`canClose(callback)`、`creatingArguments()`（live view 写死；deferred
  placeholder 可用 `QcwWindow::updateDeferredViewArguments()` 重定向）；视图不得缓存
  `QcwWindow*`/`QcwTopicService*`。`QcwViewCreator` 实现 `doCreate()`；`singleInstancePerWindow()` 决定
  是否每窗口单例；`restoreLazily()` 决定会话恢复是否先用 `QcwView` 占位，
  `QcwWindow::isViewDeferred()`/`materializeView()`/`discardDeferredView()` 管理占位的生命周期。
  `QcwWindow::viewOfType()`/`revealView()`/`revealViewOfType()` 负责“不抢焦点、不创建
  view”的 reveal，并会物化遇到的 deferred view。详见 `../qcw/docs/` 与 `docs/view-reveal-design.md`。
- **服务**：provider 插件注册；消费者只 `SuServices::get<T>()`，不直接链接 provider。服务停止逆序，
  eager/lazy 语义见 `docs/services-design.md`。
- **编辑器**：`SuEditorService::openFile/openSnapshot/editorsUnder/saveDocument`；`SuEditor` 是通用接缝
  （`reloadDocument()`、`saved()`、`currentBlock()`、outline model、decorations、context menu）。
  VCS/Debug/搜索都只通过服务或 view 消费，不修改 editor 内部。
- **视图**：模型归 creator；视图只负责呈现/选择并发信号；打开 tab/对话框/写文件由 creator/controller 做。
- **VCS**：所有请求异步带 id；provider 只跑 Git；controller 解析仓库并拥有 dialog；view 只发信号。
  改动 VCS 前先读 `docs/vcs-design.md`。

## 7. Workspace 与项目文件

- 一进程一个 workspace，多窗口共享。锁在 `SuWorkbench::setConfigDirectory()` 中、`QcwSettings`
  provider 安装前获取，持有到进程结束；第二个进程提示占用者 PID/hostname。
- workspace 根目录：`QStandardPaths::AppConfigLocation()/<name>/`；含 `projects/`（项目 INI）和
  `.workspace/lock`。`list()` 只列带 `.workspace` 标记的目录，保留 `workspaces`/`perspectives`。
- 项目文件是无扩展名 INI，写入 `[General] location/opened/type/settingsFile`；`type` 是项目创建器插件 id；
  `settingsFile` 记录实际配置文件路径，rename 时保留。
- `.gusu/` 不随版本库；项目不可写时设置落到 `<workspace>/.workspace/project-settings/`。
- 全局 QSettings 保存 `gusu/workspace/last`、`gusu/workspace/recent` 与 `gusu/global/askAtStartup`（启动前可读）。
- 项目树监听由 `SuProjectModel`、打开文档监听由 `SuDocument` 各自维护。

## 8. 主要构建目标

| 目标 | 作用 |
|---|---|
| `gusu_cpp` | 应用入口，`build/debug/bin/gusu_cpp` |
| `gusucore` | 共享库：services、project/workspace、通用视图基类、build、problems、workbench、通用 LSP、契约 |
| `gusuplugincontracts` | header-only 插件契约 include 目录 |
| `gusuidewindow` | 共享 IDE profile 窗口库：`SuIdeWindow`（Build/Run/Debug 菜单、主工具栏、Back/Forward 与编辑位置历史）；C++/Rust 窗口插件链接它 |
| `gscppwindow` / `gscppperspective` / `gscppdebugperspective` | C++ 窗口/主透视/调试透视 |
| `gscppcmakeproject` / `gscppmakeproject` / `gscppmesonproject` | 项目类型 |
| `gscppprojectview` / `gscppeditor` / `gscppsupport` | ProjectView、C++ 编辑器、C/C++ 偏好页 |
| `gscppcommon` | C++ 项目创建/文件命名辅助静态库 |
| `gscppclangd` | `SuLanguageService`（clangd） |
| `gscpptoolchain` | `SuToolchainProvider`（C/C++）+ `cpp/build/toolchains` 偏好页（编译器列表） |
| `gsrustproject` | `SuProjectCreator`（Rust Cargo） |
| `gscargobuild` | `SuBuildSystem`（Cargo）+ `rust/build/systems/cargo` 偏好页 |
| `gsrusttoolchain` | `SuToolchainProvider`（Rust）+ `rust/build/toolchains`（rustup 列表）、`rust/build/debugger` 页 |
| `gscppcmakebuild` | `SuBuildSystem`（CMake）+ `cpp/build/systems/cmake` 偏好页 |
| `gscppmesonbuild` | `SuBuildSystem`（Meson）+ `cpp/build/systems/meson` 偏好页 |
| `gscppmakebuild` | `SuBuildSystem`（Make）+ `cpp/build/systems/make` 偏好页 |
| `gsbuildservice` / `gsbuildconsole` | Build 服务/控制台 |
| `gseditorservice` / `gsgenericeditor` | Editor 服务/默认编辑器 |
| `gsrunservice` / `gsexecutablesview` / `gsrunconsole` | Run 服务、可执行文件、Run host |
| `gsprocessesview` | 活动进程表（Build/Run/Debug/LSP）与 Stop/Kill |
| `gsproblemsview` / `gssearchservice` / `gssearchresultsview` | Problems、搜索服务/面板 |
| `gsoutline` / `gsdiffview` | Outline、通用 diff |
| `gsdebugservice` + `gsdebugview`/`gsvariablesview`/`gsregistersview`/`gsbreakpointsview`/`gsdebugconsole` | Debug 服务与五个视图；C++/Rust 各自链接同一服务 |
| `gsvcsservice` + `gsvcschangesview`/`gsvcsdiffview`/`gsvcshistoryview`/`gsvcsconsole` | VCS 服务与 Changes/diff/History/Git console |
| `treesitterruntime` / `treesittercpp` / `treesittercmake` / `treesittermeson` / `treesittermake` / `treesittertoml` / `treesitterjson` / `treesitteryaml` / `treesitterxml` / `treesitterhtml` / `treesittercss` / `treesitterbash` / `treesitterSql` / `treesitterrust` | vendored tree-sitter runtime、C++/CMake/Meson/Make/TOML/JSON/YAML/XML/HTML/CSS/Bash/SQL/Rust grammar |
| `gusuhtmlview` | 独立共享库（与 core 并列）：`SuHtmlView`/内部 `SuHtmlContainer`（litehtml + QPainter）；Markdown 与 HTML 预览使用它；不依赖 gusucore |
| `md4c` / `litehtml` / `gumbo` | vendored Markdown 解析器与 HTML/CSS 布局引擎（静态库） |
| `gsimageeditor` | 只读图片查看器编辑器插件（`gusu.SuImageEditor`、`SuImageEditor`、图片后缀注册、共用 `SuImageViewer`） |
| `gsmarkdowneditor` | Markdown 语言插件：`SuMarkdownEditor`、词法高亮、三种源码/预览模式、`SuMarkdownOutlineModel`、md4c → `SuHtmlView` 预览 |
| `gsxmleditor` | XML 语言插件：`SuXmlEditor`、tree-sitter 高亮/折叠、快照高亮；不做 LSP/校验/格式化 |
| `gshtmleditor` | HTML 语言插件：`SuHtmlEditor`、tree-sitter 高亮/折叠、快照高亮、三种源码/预览模式（默认仅预览）；不做 LSP/校验 |
| `gscsseditor` | CSS 语言插件：`SuCssEditor`、tree-sitter 高亮/折叠、快照高亮；不做 LSP/校验/格式化 |
| `gsshelleditor` | Shell 语言插件：`SuShellEditor`、tree-sitter 高亮/折叠、快照高亮、常见 dotfile 与 shebang 探针；不做 LSP/执行 |
| `gstypehierarchyview` | Type Hierarchy 视图插件：`SuTypeHierarchyView`、语言服务递归请求、F4 命令 |
| `gscmakeeditor` | CMake 语言插件：`SuCmakeEditor`、快照高亮、Outline、项目构建文件同步服务 |
| `gsmesoneditor` | Meson 语言插件：`SuMesonEditor`、快照高亮、折叠 |
| `gsmakeeditor` | Makefile 语言插件：`SuMakeEditor`、快照高亮、折叠、Ctrl+click/F12 |
| `gstomleditor` | TOML 语言插件：`SuTomlEditor`、快照高亮、折叠、Ctrl+click/F12 |
| `gsjsoneditor` | JSON 语言插件：`SuJsonEditor`、`SuJsonHighlighter`（大文件视口词法回退）、快照高亮、折叠；不做注释切换/校验/格式化 |
| `gsyamleditor` | YAML 语言插件：`SuYamlEditor`、`SuYamlHighlighter`（大文件视口词法回退）、快照高亮、折叠、`#` 注释；不做 schema 校验/格式化 |
| `gsqleditor` | SQL 语言插件：`SuSqlEditor`、tree-sitter 高亮/折叠、`SuSqlHighlighter`（大文件视口词法回退）、快照高亮、`--` 注释、SQL Outline |
| `gssqllanguage` | SQL 语言服务插件：内置 `SuSqlLanguageService`，扫描项目 `.sql` DDL 提供表/列补全、hover、DDL 跳转与 documentSymbol |
| `gsrusteditor` | Rust 语言插件：`SuRustEditor`、tree-sitter 高亮/折叠、`SuRustHighlighter`（大文件视口词法回退）、快照高亮、LSP documentSymbol Outline（语法树兜底） |
| `gsrustanalyzer` | Rust 语言服务插件：`SuRustAnalyzerService`（rust-analyzer）、root discovery、Problems connector、`lsp/rust/rust-analyzer` 设置页 |
| `gsrustwindow` / `gsrustperspective` / `gsrustdebugperspective` / `gsrustprojectview` | Rust IDE profile：`SuRustWindow`、Rust 主透视、Rust Debug 透视、Rust ProjectView |
| `gspythoneditor` / `gspythonanalyzer` | Python 语言插件：Python 编辑器/词法回退/Outline；Python 类型检查器 LSP、解释器环境解析与 `lsp/python/tools` 设置页 |
| `gspythonproject` / `gspythontoolchain` / `gspythonbuild` | Python profile：项目创建、解释器与工具链、无构建步骤的脚本 artifact/run 目标 |
| `gspythonrun` | Python Run Configurations 视图与编辑对话框：脚本/模块、参数、工作目录、环境、解释器覆盖；Run/Debug、Run/Debug Current File、Add/Edit/Remove |
| `gspythonwindow` / `gspythonperspective` / `gspythondebugperspective` / `gspythonprojectview` | Python IDE profile：无 Build UI 的窗口、主工具栏解释器选择器、主透视/Debug 透视（Run Configurations 代替 Executables，无 Build Console）、ProjectView |
| `gusu_python` | Python IDE 应用入口，`bin/gusu_python`；加载 `gusucommon` + `gusupython` 插件 bucket |
| `gusu_rust` | Rust IDE 应用入口，`bin/gusu_rust`；加载 `gusucommon` + `gusurust` 插件 bucket |

`GUSU_USE_SYSTEM_QCW=ON` 时 `gusucore` 安装并导出 `gusu::core`，供外部 consumer 使用。

## 9. 测试

ctest 共 **189 个测试**，覆盖 services、problems、build/artifact/CMake/Meson/Make、project/workspace、
views、editor/highlight/folding/diff、search/run/debug/VCS、语言编辑器（C/C++、Rust、Python、CMake、Meson、
Makefile、TOML、JSON、YAML、XML、HTML、CSS、Shell、Markdown、SQL）、Type Hierarchy、Rust/SQL/Python 语言服务、
app smoke/restore、Help 菜单与 About dialog、SharedFolder 欢迎页。测试要点：

- 测试必须 hermetic：临时 workspace/仓库、独立配置根、`QT_QPA_PLATFORM=offscreen`；涉及 Git 的
  测试设置 `GIT_CONFIG_GLOBAL`/`GIT_CONFIG_SYSTEM` 与本地 bare remote。Windows 也使用同一套
  ctest 注册；测试夹具不依赖 `#!` 脚本，需要宿主工具的测试在缺失时返回 77。
- VCS 可选性由 `gusu_vcs_absence_test` 守护；新增 VCS 消费者必须保留无服务降级。
- 翻译目录由 `gusu_translations_test` 守护：QCW 能发现 `gusu_zh_CN.qm`/`gusu_zh_TW.qm`，切换后
  `SuTextEditor`/`SuBuildSettingsPage` 等 context 能解析出中文，真实 `SuGlobalPreferencesPage` 收到
  `LanguageChange` 后会重设标签；共享标签表（例如 `SuPreferenceCategories` 的类别标题）必须在调用点
  用 `QT_TRANSLATE_NOOP` 给 lupdate 提取点。`gusu_rust_window_test` 还检查已打开主窗口的命令/菜单实时
  改语言，以及多次语言切换后主工具栏命令图标不丢失（命令元数据重注册要保留已有 icon）；
  `gusu_type_hierarchy_view_test` 检查状态栏提示也能随语言事件重译。新增语言先确认 `.qm` 已提交。
- `gusu_view_defaults_test` 守护视图外观不变量（26px 行高、16px 图标、16px 树缩进、overlay
  scrollbar、`QcwSplitter`）；新增 view 类型时若绕过 `SuTreeView`/`SuTableView`，要同步扩展它。
- 真实 clangd/gdb/lldb 测试在工具缺失时返回 77（ctest skip），不要写死依赖；真实 meson/ninja 与 make/c++ 集成测试同样返回 77；`gusu_debug_lldb_service_test`
  覆盖 `lldb-dap` 的 launch 顺序（它在 launch 之后才发 `initialized`）。
- **测试里启动的 `git` 必须带 `GIT_OPTIONAL_LOCKS=0`**（用 `tests/TestGitProcess.h` 的
  `gitTestEnvironment()`；ctest 环境也导出了该变量）。provider 的只读命令本来就带它；测试里的
  `git status --porcelain` 轮询不带的话会刷新 index 并拿 `index.lock`，把并发的 `git stash push`
  打断在半路：stash 已写入、worktree 没重置，随后 `git stash pop` 失败。
- 测试要等待服务自己的完成信号（`stashFinished`、`operationFinished` …），不要在服务执行变更的同时
  用第二个 git 进程去猜结果。`amend` 的断言要基于新的 subject 等真实变化：同样的 message/tree/
  committer 秒数做 `--amend` 会得到完全相同的 commit id。
- 手动基准 `gusu_highlight_bench` 与 `gusu_editor_open_bench` 不在 ctest 中；后者通过真实语言 editor 打开文件并输出 `open_ms`/`settled_ms`/是否 capped，加 `--scroll` 还输出从文件末尾向上滚动 120 个三行步和 20 个整页步的 GUI 线程 CPU/wall 时间。

## 10. 协作规则

- **QCW 目录访问免授权**：读取、检索、构建、运行测试无需逐次请求。
  **默认不要修改 QCW 源码**；确需修改先暂停并报告。动 QCW 前先读 `../qcw/AGENTS.md` 与头文件注释，
  不要把编辑器概念带进 QCW。
- 代码风格沿用 QCW：SPDX 头、`.clang-format`、`Q_OBJECT`、`QCW_EXPORT`/`GUSU_EXPORT`；
  标识符英文，交流用中文。
- pimpl：host 用 `impl`/`XxxPrivate`/`owner`；非 pimpl 私有成员 `m` + UpperCamelCase（无下划线）；
  纯数据 struct 用 lowerCamelCase。pimpl host 的公共头只保留 `impl` 指针，私有 helper 放进 `XxxPrivate`。
- 跨插件交互只走 service、SPI、topic 或 view type；禁止插件互链。修改 service 协议/构建边界/插件契约时，
  同步更新对应的设计文档与本文件。
- 修复尽量独立提交，带最小回归测试；优先可复现、可回滚的改动。
- 提交前跑 `cmake --build build/debug -j6` 与 `ctest --test-dir build/debug -j6`；提交信息用
  `feat(...)`/`fix(...)`/`docs(...)`/`refactor(...)` 等前缀，推送用
  `GIT_SSH_COMMAND='ssh -F ~/.ssh/config'`（需要时）。普通修改/新增文件用增量构建；
  只有移动/重命名源文件或目录、增删插件目标时才 reconfigure，clean 仅在增量构建出现陈旧
  ABI/链接异常时使用（见 §2）。
- 不在仓库内提交构建产物、临时 workspace、测试配置或 `.gusu/` 私有状态。
