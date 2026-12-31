# Preferences 页面设计

本文描述 gusu Preferences 的页面组织、类别注册、项目类型页面、工具链与调试器模型、设置键归属、项目级 Properties 和测试。页面树与键的逐项归属见
[`preferences-plan.md`](preferences-plan.md)。

## 1. 设计原则

- Preferences 按“先按作用域/对象分类，再进入具体页”组织：
  `Global → Appearance → C/C++ → Rust → Editor → Language Service → Notifications → Version Control → Key Bindings`。
- `Global` 收纳跨项目的启动、保存和运行前构建行为。项目相关设置按项目类型分组；`C/C++` 与 `Rust` 是顶层类别。
- 项目类型共用的结构是 `Build & Run`（`Tool Chains`、`Build Systems`、`Debugger`）；C/C++ 另有
  `File Naming`、`File Header`、`File Templates`、`Outline`。
- 页面由拥有该能力的插件注册；工具链/调试器的数据、扫描和存储，以及描述符驱动的 build-system
  页面和类别机制放在 core。插件之间不互链，只通过 core 契约、设置键和页面注册交互。
- 页面 group 只决定树中的位置；设置键按消费者归属，键前缀与 group 不要求一致。
- 编译器与调试器列表是机器级数据，保存在 workspace 设置；项目只保存所选条目的 id。
- 页面控件写入设置后立即生效，没有 Apply 按钮；`Restore Defaults` 恢复模块提供的默认值。

## 2. 页面树与类别注册

QCW 的 `QcwPreferencesWidget` 由页面 group 路径建树：

- 有页面的节点用 `page->name()` 作为标题；没有页面的中间节点优先用
  `QcwPreferencesManager::categoryLabel(group)`，没有注册标签时用 group 的最后一段。
- 同级节点按 `(categoryOrder(group), group)` 排序；没有注册顺序的节点使用默认值 1000。

`registerGusuPreferenceCategories()` 在 `SuWorkbench::preStart()` 中调用，为顶层和中间类别注册英文标签与顺序。顶层注册为：

| group | 标签 | order |
| --- | --- | --- |
| `global` | Global | 10 |
| `appearance` | Appearance | 20 |
| `cpp` | C/C++ | 30 |
| `rust` | Rust | 40 |
| `editor` | Editor | 50 |
| `lsp` | Language Service | 60 |
| `notification` | Notifications | 70 |
| `vcs` | Version Control | 80 |
| `keys` | Key Bindings | 90 |

中间类别的标签与同级顺序也由同一函数注册：

- `appearance/editor` → Editor(10)，`appearance/version-control` → Version Control(20)。
- `cpp/build` → Build & Run(10)；其下 `toolchains` → Tool Chains(10)、`systems` → Build Systems(20)、
  `debugger` → Debugger(30)；`systems` 下 `cmake`/`meson`/`make` → CMake/Meson/Make(10/20/30)。
- `cpp/file-naming` → File Naming(20)、`cpp/file-header` → File Header(30)、
  `cpp/file-templates` → File Templates(40)、`cpp/outline` → Outline(50)。
- `rust/build` → Build & Run(10)；其下 `toolchains` → Tool Chains(10)、`systems` → Build Systems(20)、
  `debugger` → Debugger(30)；`systems/cargo` → Cargo(10)。
- `editor/cpp` → C/C++(10)。
- `lsp/cpp` → C/C++(10)、`lsp/cpp/clangd` → clangd(10)。
- `vcs/git` → Git(10)。

`lsp/rust` 注册为 `Rust`；其叶子 `lsp/rust/rust-analyzer` 的标题来自页面名。

`registerGusuPreferenceOverviews()` 在 `SuWorkbench::postStart()` 中调用，时机在 QCW 内置页面和所有插件页面注册之后。
它扫描所有页面 group，为每个没有真实页面的祖先 group 注册 `SuPreferencesOverviewPage`：

- 右侧显示该 group 的描述和直接子页/子类别链接；描述来自 `preferenceOverviewDescription()`，没有专门描述时使用通用文案。
- 点击链接通过 `QcwPreferencesWidget::selectGroup()` 选中目标树行；链接可以进入另一个 overview，或进入一个真实设置页。
- 有真实页面的 group 不创建 overview；有 overview 的 group 保持原状。
- 因此类别节点不是空白页；插件页面在启动时自动获得所属类别的 overview，不需要自己注册。

页面树如下。`[类别]` 行没有自己的设置页，由 overview 承载；有页面的节点由对应插件注册。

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
      Cargo                    rust/build/systems/cargo       SuBuildSettingsPage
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

- `Global` 页由 `gusucore` 在 `SuWorkbench::preStart()` 注册；QCW 的 Appearance、Notifications、Key Bindings 页面由 QCW 注册；其余页面由插件注册。
- `editor` 既是公共设置页，也可以有子页；`appearance` 是 QCW 自己的页面，gusu 把颜色/主题相关页挂在其下。
- C/C++ 的 Build Systems 包含 CMake、Meson、Make；Rust 的 Build Systems 包含 Cargo。
- Rust 没有 File Naming、File Header、File Templates、Outline 设置页。

## 3. Global 页

页面：`SuGlobalPreferencesPage`（`core/workbench/`，由 `gusucore` 注册）。
group：`global`，标签 `Global`，workspace 级。

| 控件 | 键 | 默认 | 行为 |
| --- | --- | --- | --- |
| `Ask me to choose a workspace at startup` | `gusu/global/askAtStartup`（平台 QSettings） | `false` | `SuWorkspaceSettings::askAtStartup()` 在选 workspace 之前读取 |
| `Save unsaved files before building` | `gusu/build/saveBeforeBuild` | `true` | 构建前保存项目根下脏编辑器，保存失败拒绝启动 |
| `Build before running or debugging` | `gusu/build/buildBeforeRun` | `true` | `SuBuildGate` 在运行/调试前构建 |
| `Enable autosave` | `gusu/editor/autosave/enabled` | `false` | 只存设置，没有消费者 |
| `Autosave interval`（秒） | `gusu/editor/autosave/intervalSeconds` | `60`（范围 5–3600） | 只存设置，没有消费者 |
| `Tool output encoding` | `gusu/tools/encoding` | `System` | 构建/运行输出、运行 stdin 与编译器/调试器/解释器扫描使用该编码；完整编码列表来自 `SuTextEncoding::availableEncodings()` |

要点：

- `askAtStartup` 必须留在平台 `QSettings`：workspace 选定之前 `QcwSettings` 还不存在。
  页面直接调用 `SuWorkspaceSettings`，其余键走页面自己的 `settings()`。
- 键按“谁消费”归属：`saveBeforeBuild` / `buildBeforeRun` 在 `gusu/build/*`，
  autosave 在 `gusu/editor/*`，工具输出编码在 `gusu/tools/*`；页面 group 只决定 UI 位置。
- 控件变化立即写入设置；`Restore Defaults` 把各项恢复默认值，并把 `askAtStartup` 写回 `false`。
- autosave 的两个键只有存储，不启动任何自动保存；关闭启用开关时时间间隔控件禁用。

## 4. 项目类型与通用页面机制

- 一个项目类型对应一个顶层 group（`cpp`、`rust` 等）；每个项目类型的 Build & Run 子页为
  `build/toolchains`、`build/systems/<buildSystemId>`、`build/debugger`。C/C++ 另有
  `file-naming`、`file-header`、`file-templates`、`outline`。
- Tool Chains：C/C++ 使用 `SuCompilerPreferencesPage`（`gscpptoolchain`），由
  `SuToolchainDescriptor::compilerKinds` 声明要扫描的编译器族。Rust 的工具链是 rustup toolchain
  名加上 rustc，使用独立的 `SuRustToolchainPreferencesPage`（`gsrusttoolchain`）。
- Debugger：`SuDebuggerPreferencesPage`（`core/run/`）由 scope（`cpp` / `rust`）和
  `SuDebuggerKind` 列表参数化，两个项目类型共用同一实现。
- Build Systems：`SuBuildSettingsPage`（`core/build/`）由 `SuBuildSystemDescriptor` 渲染工具和选项；
  `SuBuildSettingField` 支持 `ToolchainChoice`，`SuBuildSystemDescriptor` 可提供
  `toolchainPreview` 回调。
- 页面由拥有能力的插件注册；core 提供数据模型、扫描、存储和可复用的描述符页面。

## 5. C/C++ Tool Chains

### 5.1 数据模型

`core/build/SuCompilerEntry.h`：

```cpp
struct GUSU_EXPORT SuCompilerEntry
{
    QString id;                  // "auto/gcc/usr/bin/g++" 或 "manual/<uuid>"
    QString name;                // "GCC (x86 64bit at /usr/bin/gcc)"
    QString type;                // "GCC" / "Clang" / "MinGW" / "MSVC"
    QString cCompiler;
    QString cxxCompiler;
    QStringList platformCodegenFlags;
    QStringList platformLinkerFlags;
    QString abi;                 // "x86-linux-generic-elf-64bit"
    QString targetTriple;        // -dumpmachine 结果
    QString toolchainName;       // Rust only: rustup toolchain 名（RUSTUP_TOOLCHAIN）
    QString toolchainFile;
    QString sysroot;
    QString version;
    QString source;              // "auto" / "manual"
};
```

整个列表写成一个 JSON 数组，存 `gusu/toolchain/cpp/entries`（Rust 为 `gusu/toolchain/rust/entries`）。
列表是机器级信息，只保存在 workspace 设置；项目只保存选中的条目 id。使用 JSON 的原因：

- 条目 id 含路径，不适合直接做 QSettings 层级键；
- 列表是整体编辑（增删/重排/重新检测），JSON 读写一次完成；
- 项目级不覆盖列表，不需要稀疏键。

`SuCompilerStore`（`core/build/`，无 UI）负责 `entries(providerId)`、`setEntries(providerId, entries)`、
`entry(providerId, id)`；找不到 id 时返回无效条目。

### 5.2 扫描

`SuCompilerScanner`（`core/build/`）使用 `SuToolDiscovery` 和 `QProcess`。C/C++ provider 声明如下编译器族：

| kind | C 编译器名 | C++ 编译器名 | 探测 |
| --- | --- | --- | --- |
| GCC | `gcc`, `cc` | `g++`, `c++` | `--version`、`-dumpmachine` |
| Clang | `clang` | `clang++` | `--version`、`-dumpmachine` |
| MinGW | `mingw32-gcc`, `x86_64-w64-mingw32-gcc` | `mingw32-g++`, `x86_64-w64-mingw32-g++` | `--version`、`-dumpmachine` |
| MSVC | `cl` | `cl` | `/Bv` |

- 扫描以 C++ 编译器为入口，在 PATH 和常见安装目录中查找声明的名字及数字版本后缀（如 `g++-13`、`clang++-18`）。
- 找到 C++ 编译器后，C 编译器按同目录配套规则得到：`g++` → `gcc`、`clang++` → `clang`、`c++` → `cc`，
  保留版本后缀；不匹配时使用同目录下声明的 C 编译器名。
- 每个探测 `QProcess` 超时为 2 秒；记录 `version` 和 `targetTriple`。
- 自动条目 id 为 `auto/<kind>/<绝对路径>`，类型为 kind 的 `displayName`，source 为 `auto`。
  `scan()` 按绝对 C++ 编译器路径去重。
- ABI 由 `targetTriple` 推导：`SuCompilerScanner::abiForTarget()`，格式为
  `<arch>-<os>-<vendor>-<object>-<bits>bit`（如 `x86-linux-generic-elf-64bit`）；
  架构未知时位数可省略。ABI 只用于显示和条目命名，不参与匹配/过滤。
- 默认名称为 `"<Type> (<arch bits> at <c/cxx compiler>)"`；没有 ABI 时为 `"<Type> (<compiler>)"`。

编译器族由插件的 `SuToolchainDescriptor::compilerKinds` 声明，core 不写死编译器名字：

```cpp
struct GUSU_EXPORT SuCompilerKind
{
    QString id;                    // "gcc" / "clang" / "mingw" / "msvc"
    QString displayName;           // "GCC"
    QStringList cCompilerNames;
    QStringList cxxCompilerNames;
    QString versionArgument { QStringLiteral("--version") };
    QString targetArgument { QStringLiteral("-dumpmachine") };
};

// SuToolchainDescriptor 增加：
QList<SuCompilerKind> compilerKinds;
```

`SuCompilerScanner::scan(const QList<SuCompilerKind>&)` 返回条目列表，不读写全局设置；
页面决定保存什么。

### 5.3 UI 与合并规则

列表用 `QTreeWidget`，列包括 Name / Type / Language，行按 `Automatically Managed` 与 `Manual` 分组，
并调用 `SuItemViewDefaults::apply()` 保持统一行高、图标/缩进。

- `Add` 是按声明的 kind 展开的菜单；选择条目时弹出文件选择框，用 C++ 编译器探测，探测失败时提示并不添加。
  新条目 id 为 `manual/<uuid>`。
- `Remove` 删除选中条目；`Remove All` 清空整个列表（确认对话框提示构建系统回退到自身的编译器发现）。
- `Re-detect` 重新扫描并合并：
  - 按 id 匹配已有 `auto` 条目，更新 path/version/triple，保留用户可改的 name、codegen/linker flags、
    toolchainFile、sysroot；
  - 未匹配且 C++ 编译器路径仍存在的 `auto` 条目保留；
  - 新的探测结果追加；
  - `manual` 条目原样保留。
- 详情面板可编辑 name、C/C++ 路径、platform codegen/linker flags、target triple、CMake toolchain file、sysroot；
  `ABI` 只读，由 target triple 计算；`Version` 只读。
- `Provide the C++ compiler manually` 未勾选时，C++ 路径由 C 编译器路径派生。
- 自动检测的条目在详情区只读，并有说明提示；需要可编辑条目时用 `Add` 创建 manual 条目。
- 每次编辑、增删或重新检测后立即写回 JSON；页面没有 Apply 按钮。
- `loadSettings()`：列表为空时自动扫描并写入；非空时显示存储列表，manual 条目不丢失。
- `Restore Defaults` 清空列表并重新扫描，再写回结果。

Tool Chains 列表是机器级、workspace 级；项目级不提供列表页。构建系统通过默认 tool chain 选择具体条目。

## 6. Build Systems 与默认 tool chain

### 6.1 字段

`SuBuildSettingKind` 包含 `ToolchainChoice`；`SuBuildSettingField` 增加 `toolchainProviderId`
（`"cpp"` / `"rust"`）。CMake、Meson、Make 和 Cargo 的描述符都声明 `defaultToolchain`：

```cpp
SuBuildSettingField defaultToolchain;
defaultToolchain.key = "defaultToolchain";
defaultToolchain.label = tr("Default tool chain:");
defaultToolchain.kind = SuBuildSettingKind::ToolchainChoice;
defaultToolchain.toolchainProviderId = "cpp"; // Cargo 为 "rust"
```

键为 `gusu/build/<systemId>/defaultToolchain`（项目 INI 中为 `build/<systemId>/defaultToolchain`）；
`SuBuildSystemDescriptor::defaultToolchainId` 指明条目所属的 provider。

### 6.2 页面行为

- 下拉框第一项为空值 `System default (let the build system decide)`；其余项来自
  `SuCompilerStore::entries(toolchainProviderId)` 的 `name`，值为条目 id。
- 每次 `loadSettings()` 都从 store 重新填充选项，因此 Tool Chains 页检测出的条目可以直接选择。
- 存储的 id 如果对应条目不存在，下拉框仍显示该 id；构建时按未选择处理，不回退到另一个条目。
- 选中有效条目后，在下方只读显示将要注入的参数或环境。预览由
  `SuBuildSystemDescriptor::toolchainPreview` 回调生成，回调为空时页面显示 C/C++ 编译器路径两行。
- 项目级页面同样显示该下拉框和预览。

### 6.3 构建服务注入

`SuBuildServiceImpl::resolveRequest()` 在解析 build-system options 后读取
`request.configuration.options["defaultToolchain"]`，用 `SuBuildSystemDescriptor::defaultToolchainId`
查询 `SuCompilerStore`。条目有效时：

```cpp
if (!entry.toolchainName.isEmpty())
{
    // Rust：Cargo 读取 rustc 与 RUSTUP_TOOLCHAIN
    request.tools.insert(QStringLiteral("rustc"), entry.cxxCompiler);
    request.toolchainOptions.insert(QStringLiteral("toolchain"), entry.toolchainName);
}
else
{
    if (!entry.cCompiler.isEmpty())
    {
        request.tools.insert(QStringLiteral("cc"), entry.cCompiler);
    }
    if (!entry.cxxCompiler.isEmpty())
    {
        request.tools.insert(QStringLiteral("c++"), entry.cxxCompiler);
    }
}
request.toolchainOptions.insert(QStringLiteral("toolchainFile"), entry.toolchainFile);
request.toolchainOptions.insert(QStringLiteral("sysroot"), entry.sysroot);
request.toolchainOptions.insert(QStringLiteral("target"), entry.targetTriple);
```

未选条目或条目无效时，不注入编译器；C/C++ 的 `SuToolchainProvider` 在
`resolveTools(..., false)` 下只转发显式设置的 `tools/cc`、`tools/c++` 路径，options 由
`toolchain/<providerId>/*` 解析。没有显式值时，CMake、Meson、Make 使用各自的编译器发现规则。
C/C++ 的 `SuToolchainProvider` 没有独立的表单页；Rust 的 provider 也没有独立表单页，rustc 路径由
Tool Chains 条目和 Cargo 的 `defaultToolchain` 选择，显式 `tools/rustc` 作为回退转发。

另外两组 toolchain 概念互不替代：

- `request.configuration.toolchainId` / `build/toolchain`：语言级 provider（`cpp` / `rust`），决定使用哪套
  `SuToolchainProvider`；
- `build/<systemId>/defaultToolchain`：具体的编译器/工具链条目（GCC、Clang、rustup toolchain 等）。

### 6.4 各构建系统的参数与环境

- **CMake**：`configureCommands()` 通过 `cmakeToolchainArguments()` 从 `request.tools["cc"]`、
  `request.tools["c++"]`、`request.toolchainOptions["toolchainFile"]`、`["sysroot"]`、`["target"]`
  生成 `-DCMAKE_TOOLCHAIN_FILE:FILEPATH=…`、`-DCMAKE_C_COMPILER:FILEPATH=…`、
  `-DCMAKE_CXX_COMPILER:FILEPATH=…`、`-DCMAKE_SYSROOT=…`、`-DCMAKE_C_COMPILER_TARGET=…`、
  `-DCMAKE_CXX_COMPILER_TARGET=…`。用户 `configureArguments` 最后追加，可以覆盖派生参数。
  同一个 helper 供适配器和页面预览共用。
- **Meson**：`CC`/`CXX` 环境变量来自 `request.tools`，只有显式配置环境未设置时才填入；
  sysroot 和 target 以 `--sysroot=`、`--target=` 形式追加到 `CFLAGS` 与 `CXXFLAGS`。
- **Make**：`CC`/`CXX` 环境变量使用编译器路径，sysroot/target 作为该路径后的参数；
  显式环境值优先于工具链选择。
- **Cargo**：`RUSTUP_TOOLCHAIN` 来自条目的 `toolchainName`，`RUSTC` 来自条目的 `cxxCompiler`；
  显式环境变量优先。预览显示 `RUSTUP_TOOLCHAIN=…` 与 `rustc: …`。
- 构建前缓存失效：CMake 在 generator、C/C++ 编译器或 toolchain file 与缓存不同时删除
  `CMakeCache.txt` 和 `CMakeFiles` 并重新配置；Meson 在编译器或 backend 变化时清理
  `meson-private`、`meson-info`、`meson-logs` 等生成内容，不删除构建目录本身。
- 并行 jobs 和额外构建参数是每个 build-system 页的字段
  （`gusu/build/<systemId>/parallelJobs`、`buildArguments`）；`resolveRequest()` 把它们填入
  `configuration.parallelJobs` / `configuration.buildArguments`，适配器接口不变。
- build-system 自己的工具（cmake/ninja/meson/make/bear/cargo）使用 `gusu/tools/<id>` 与项目 INI 的 `tools/<id>`。

## 7. Debugger

### 7.1 数据模型与存储

`core/run/SuDebuggerEntry.h`：

```cpp
struct GUSU_EXPORT SuDebuggerEntry
{
    QString id;                    // "auto/gdb/usr/bin/gdb" / "manual/<uuid>"
    QString name;                  // "System GDB at /usr/bin/gdb"
    QString path;                  // 调试器本体
    QString type;                  // "GDB" / "LLDB"
    QString abi;
    QString version;
    QString workingDirectory;
    QString adapterProgram;        // gdb 或 lldb-dap
    QStringList adapterArguments;  // gdb: -i=dap -q；lldb-dap: 空
    bool dapSupported { true };
    QString source;                // "auto" / "manual"
};
```

列表存 `gusu/debug/<scope>/debuggers`（JSON 数组），默认条目 id 存
`gusu/debug/<scope>/default`；scope 为 toolchain provider id（`cpp` / `rust`）。列表是机器级数据，
项目不覆盖列表。

`SuDebuggerStore`（`core/run/`，无 UI）提供 `entries(scope)`、`setEntries(scope, entries)`、
`entry(scope, id)`、`defaultEntry(scope)`、`defaultId(scope)`、`setDefaultId(scope, id)`。

### 7.2 扫描

`SuDebuggerScanner::standardKinds()` 声明 GDB 与 LLDB：

| kind | 可执行文件 | DAP 适配器 | 说明 |
| --- | --- | --- | --- |
| GDB | `gdb`, 版本后缀 | `gdb -i=dap -q` | GDB 14 以下标记 `dapSupported=false` |
| LLDB | `lldb`, 版本后缀 | `lldb-dap` 或 `lldb-vscode` | 没有适配器时标记 `dapSupported=false` |

- 调试器在 PATH 和常见目录中查找；查找 DAP 适配器时，非 Windows/macOS 还会检查
  `/usr/lib/llvm-*/bin`，macOS 还会检查 Homebrew 和 `/usr/local/opt/llvm/bin`。
  LLDB 的带版本适配器优先匹配调试器自身版本（例如 `lldb-18` 配 `lldb-dap-18`，而不是 `lldb-dap-19`）。
- 版本探测使用 `--version`；ABI 取本机 ABI（`hostAbi()`）。
- 自动条目 id 为 `auto/<kind>/<绝对路径>`，name 为 `System <Type> at <path>`；`scan()` 按路径去重。

`SuDebuggerKind` 由页面参数传入，不写死工具名：

```cpp
struct GUSU_EXPORT SuDebuggerKind
{
    QString id;                        // "gdb" / "lldb"
    QString displayName;               // "GDB"
    QStringList executableNames;       // { "gdb" }
    QStringList adapterProgramNames;   // { "gdb" } 或 { "lldb-dap", "lldb-vscode" }
    QStringList adapterArguments;      // { "-i=dap", "-q" } 或 {}
    QString versionArgument { QStringLiteral("--version") };
    int minimumDapVersion { 0 };       // GDB: 14
};
```

### 7.3 UI

- 顶部有 `Query debuginfod for system symbols (may slow startup)` 复选框，键为
  `gusu/debug/useDebuginfod`，默认 `false`。
- `Default debugger` 下拉框第一项为空值 `No debugger (use gdb -i=dap)`；其余项为列表条目，
  写入 `gusu/debug/<scope>/default`。
- 列表列包括 Name / Path / Type，按 `Automatically Managed` 与 `Manual` 分组；
  `Add` 是按 kind 展开的菜单，`Remove` 只删除选中项，`Remove All` 清空列表，`Re-detect` 重新扫描。
- 详情面板显示 Name、Path、Type、ABIs、Version、DAP adapter、Working directory。
  自动检测条目只读；manual 条目通过 `Add` 创建且可编辑；`DAP adapter` 显示适配器及参数，
  或 `Not available (no lldb-dap)`。
- `Re-detect` 按 id 合并：保留 manual 条目，更新自动条目的 path/version/adapter，保留 name 与
  workingDirectory；未匹配但 path 仍存在的自动条目保留；新探测条目追加。
- 列表为空时页面加载自动扫描。没有默认 id 且列表非空时，加载和重新检测后默认下拉会选中首个条目并写回。
- `Restore Defaults` 清除 `gusu/debug/useDebuginfod`，重置列表与默认，重新扫描并写入结果；默认下拉选中首个条目。

### 7.4 与 Debug 接线

`SuDebugLaunchRequest` 有两个相关字段：

```cpp
QString adapterScope;  // "cpp" / "rust" / 空
QString debuggerId;    // 项目 debug/debugger 的选择；空表示继承 workspace 默认
```

- `SuExecutablesView` 发起调试时，从所在项目的 `SuProjectCreator::toolchainProviderId()` 填充
  `adapterScope`，从项目设置 `debug/debugger` 填充 `debuggerId`。
- `SuDebugServiceImpl::startSession()` 的解析顺序：
  1. `QcwSettings` 中存在 `gusu/debug/adapter` → 使用该值和 `gusu/debug/adapterArguments`
     （显式覆盖，launch dialog 和测试使用）；用 `contains()` 判断，不用判空；
  2. 否则，请求的 `debuggerId` 非空且在 `SuDebuggerStore` 中找到有效条目 → 使用该条目；
  3. 否则使用 `gusu/debug/<scope>/default` 对应的条目；
  4. 如果请求没有显式 `debuggerId`，且 scope 非空、store 中没有可用条目，做一次首次扫描发现：
     扫描标准 kind，保存列表，选择首个支持 DAP 的条目；`rust` scope 优先 LLDB；结果写入默认键；
  5. 仍没有条目时回退到 `gdb -i=dap`。
- 显式 `gusu/debug/adapter` 优先于项目选择、workspace 默认和首次扫描。
- 条目 `dapSupported=false` 时，启动会话返回明确错误（`The selected debugger does not support DAP: …`），
  不静默回退。
- `gusu/debug/useDebuginfod` 为 `false` 时，启动 adapter 前清空 `DEBUGINFOD_URLS`；启用时保留环境中的值。

Debugger 页面列表是机器级；项目页只选择使用哪个条目，见 §14。

## 8. Rust Tool Chains 与 Cargo

- `rust/build/toolchains` 使用 `SuRustToolchainPreferencesPage`。它扫描 `rustup toolchain list`，
  对每个 toolchain 取得 rustc 路径、host 与 release；也支持通过 `Add rustc...` 添加手动 rustc 路径。
- 页面控件：Name、rustup toolchain、rustc、Host triple、Version、ABI；`Remove`、`Remove All`、
  `Re-detect`、`Restore Defaults`。自动检测条目只读，手动 rustc 条目可编辑。
- 列表使用 `SuCompilerEntry` 存储，存 `gusu/toolchain/rust/entries`；`toolchainName` 记录 rustup
  toolchain 名，手动条目可以没有 rustup 名。`Re-detect` 保留 manual 条目，按 id 或 toolchainName
  匹配自动条目并保留 name；未匹配但 rustc 路径存在的自动条目保留。
- Rust 列表为空时，页面加载自动扫描并写入；`Restore Defaults` 清空列表后重新扫描。
- `rust/build/systems/cargo` 的 `defaultToolchain` 选择 Rust 条目（见 §6）。选中条目后构建服务填入
  `request.tools["rustc"]` 和 `request.toolchainOptions["toolchain"]`；Cargo 把后者写入
  `RUSTUP_TOOLCHAIN`，把前者写入 `RUSTC`。页面预览显示 `RUSTUP_TOOLCHAIN=…` / `rustc: …`。

## 9. File Naming、File Header、File Templates、Outline

### 9.1 File Naming

页面编辑下列项，默认值写在 `SuCppFileNaming` 中：

| 控件 | 键 | 默认 |
| --- | --- | --- |
| Header suffix | `gusu/cpp/fileNaming/headerSuffix` | `.h` |
| Source suffix | `gusu/cpp/fileNaming/sourceSuffix` | `.cpp` |
| File name style | `gusu/cpp/fileNaming/style` | `keep` |

命名风格选项：

- `keep`：保留用户输入的 stem；
- `lowercase`：全部小写；
- `snake_case`：按单词边界拆分后转下划线小写；
- `camelCase`：首单词小写，其余单词首字母大写；
- `PascalCase`：每个单词首字母大写。

行为：

- `SuCppNewFile::fileNames(kind, name)` 使用风格转换 stem，再拼配置的后缀；对话框预览和真实创建共用同一函数。
- 用户显式输入且后缀受支持的文件名（如 `Foo.hpp`）保持原样，不被配置覆盖。
- C++ Class 的模板文本仍使用用户输入的类名；Header/Source 的模板 `${name}` 使用生成文件名的 stem。
- 页面底部显示实时示例（如 `MyClass → my_class.h / my_class.cpp`）。
- 新建文件的后缀合法性检查使用内置后缀表；设置决定默认/生成的后缀。

### 9.2 File Header

- 页面编辑 `gusu/cpp/fileHeader/enabled`（默认 `false`）和 `gusu/cpp/fileHeader/template`。
- 模板为空时使用内置默认 `// Copyright (C) ${year} ${user}\n`。
- 占位符为 `${year}`、`${user}`、`${project}`、`${name}`、`${filename}`，由 `SuFileHeader` 展开。
- 文件头在 File > New 创建 C/C++ 文件时插入；页面显示占位符列表和执行范围说明。
- 控件变化立即写入；`Restore Defaults` 移除 enabled/template 的覆盖并重新读取默认值。

### 9.3 File Templates

- 页面编辑四个 C/C++ 模板：class header、class source、header file、source file，
  键为 `gusu/cpp/templates/{classHeader,classSource,headerFile,sourceFile}`。
- 空模板回退到内置模板；每个模板有独立的 `Restore Default` 按钮。
- 占位符由 `SuCppTemplates` 提供，与 File > New 的模板展开一致。

### 9.4 Outline

- 页面编辑 C/C++ Outline 的过滤项，键为 `gusu/cpp/outline/<kind>`
  （namespaces、classes、enums、functions、variables、privateMembers、protectedMembers、macros）。
- 每个过滤项一个复选框；取消勾选后对应符号类型从 C/C++ Outline 中隐藏。
- 页面与 Outline 视图的过滤对话框共享同一组键；页面修改后发布 Outline 过滤变化 topic。

Rust 没有上述四个设置页；C/C++ 子树承载这些页面。

## 10. Editor 分组

- `editor` 是公共编辑器设置页：字体、仅等宽字体、Vim 模式、tab 宽度、空格缩进、自动换行、行号、
  overview ruler、自动补全与最小字符数、Problems 的内联/边栏/错误行/信息开关。
  控件写入 `SuEditorSettings`，设置保存在 `gusu/editor/*`，并发布设置变化 topic 让打开的编辑器应用。
- `editor/cpp` 是 C/C++ 专属页，包含 `Format the document after saving (clang-format)`，
  键为 `gusu/editor/cpp/formatOnSave`，由 C/C++ 编辑器消费；格式化风格来自项目的 `.clang-format`。
- 其他编辑器类型没有专属设置页。
- `appearance/editor` 是 Appearance 下的编辑器外观页，编辑语义色和语法主题；
  键为 `gusu/colors/*` 与 `gusu/editor/theme/*`。

## 11. Language Service 分组

- 顶层 `lsp` 的标签为 Language Service；它没有通用设置页。
- `lsp/cpp` 的标签为 C/C++；其下 `lsp/cpp/clangd` 是 clangd 设置页，键保持在
  `gusu/lsp/clangd/*`。
- `lsp/rust` 注册为 `Rust`；其下 `lsp/rust/rust-analyzer` 是 rust-analyzer
  设置页，键为 `gusu/lsp/rust-analyzer/*`（executable、extraArguments、checkOnSave、checkCommand）。
- 页面按语言分组；键域按语言服务归属，不要求与页面树路径一致。
- 通用 LSP 服务在 `core/lsp` 中，不包含具体语言策略；每个语言服务插件注册自己的设置页。

## 12. Notifications、Version Control 与 Key Bindings

- Notifications：QCW 内置 `QcwNotificationPreferencesPage`，group 为 `notification`。
- Version Control：顶层 `vcs` 的标签为 Version Control；`vcs/git` 页面名为 Git，编辑
  `gusu/vcs/gitExecutable` 与 workspace 默认的 `pullMode`。
  项目级 `pullMode` 覆盖写在 `GusuProject.ini` 的 `vcs/pullMode`，由 Vcs > Pull Mode 选择；
  它不是 Preferences 的项目页。
- `appearance/version-control` 页面位于 Appearance 下，编辑 VCS 颜色，键为 `gusu/colors/*`。
- Key Bindings 是 QCW 内置 `QcwKeysPreferencesPage`，group 为 `keys`，位于顶层排序最后。

## 13. 设置键

| 域 | 键 | 说明 |
| --- | --- | --- |
| Global | `gusu/global/askAtStartup` | 平台 QSettings，workspace 选定前读取 |
| Global | `gusu/build/saveBeforeBuild`、`gusu/build/buildBeforeRun` | 构建前保存、运行/调试前构建 |
| Global | `gusu/editor/autosave/enabled`、`gusu/editor/autosave/intervalSeconds` | 只存设置，没有消费者 |
| Global | `gusu/tools/encoding` | 构建/运行输出与工具链扫描的解码编码（默认 `System`） |
| C/C++ | `gusu/toolchain/cpp/entries` | 编译器列表 JSON（`SuCompilerEntry`） |
| C/C++ | `gusu/build/cmake/*` | 含 `parallelJobs`、`buildArguments`、`defaultToolchain`、generator、`configureAfterSave`、`exportCompileCommands` 等 |
| C/C++ | `gusu/build/meson/*` | 含 `parallelJobs`、`buildArguments`、`defaultToolchain`、backend/defaultLibrary/werror/wrapMode/nativeFile/crossFile/configureArguments |
| C/C++ | `gusu/build/make/*` | 含 `parallelJobs`、`buildArguments`、`defaultToolchain`、makefile、`exportCompileCommands`、`bearArguments` |
| C/C++ | `gusu/debug/cpp/debuggers`、`gusu/debug/cpp/default` | 调试器列表 JSON 与默认条目 |
| C/C++ | `gusu/cpp/fileNaming/{headerSuffix,sourceSuffix,style}` | File > New 命名 |
| C/C++ | `gusu/cpp/fileHeader/{enabled,template}` | License/文件头 |
| C/C++ | `gusu/cpp/templates/*` | File > New 模板 |
| C/C++ | `gusu/cpp/outline/*` | Outline 过滤 |
| Rust | `gusu/toolchain/rust/entries` | rustup toolchain 列表 JSON（`SuCompilerEntry`） |
| Rust | `gusu/build/cargo/*` | 含 `parallelJobs`、`buildArguments`、`defaultToolchain`、profile/features/target/locked/offline |
| Rust | `gusu/debug/rust/debuggers`、`gusu/debug/rust/default` | Rust 调试器列表与默认条目 |
| Debug | `gusu/debug/useDebuginfod` | debuginfod 开关，默认 `false` |
| Debug | `gusu/debug/adapter`、`gusu/debug/adapterArguments` | 显式 DAP adapter 覆盖，优先于 Debugger 页面 |
| 工具 | `gusu/tools/<id>` | build-system 自己的工具（cmake/ninja/meson/make/bear/cargo）与 provider 的显式工具回退 |
| Editor | `gusu/editor/*` | 公共编辑器设置（含 `gusu/editor/vim`） |
| Editor | `gusu/editor/cpp/formatOnSave` | C/C++ 专属 format-on-save |
| 外观 | `gusu/colors/*`、`gusu/editor/theme/*` | 语义色与语法主题 |
| LSP | `gusu/lsp/clangd/*` | clangd 设置 |
| LSP | `gusu/lsp/rust-analyzer/*` | rust-analyzer 设置 |
| VCS | `gusu/vcs/*` | Git 可执行文件与 workspace 默认 pullMode |
| VCS 项目覆盖 | `vcs/pullMode` | `GusuProject.ini`，Vcs > Pull Mode |
| 项目级 | 无 `gusu/` 前缀 | `GusuProject.ini` 的稀疏覆盖 |

约定：

- 页面 group 只决定 UI 位置；键按消费者归属，不要求同前缀。
- 默认值写在消费模块内，页面 `restoreDefaults()` 使用同一份默认。
- 项目级键在 `GusuProject.ini` 中不带 `gusu/` 前缀，缺失时继承 workspace 值。
- 机器级列表（编译器、调试器）只做 workspace 级；项目只选择默认条目。

## 14. 项目级 Preferences（Properties）

`SuProjectPreferences`（`core/project/`）是项目 Properties 页面注册表：

- 插件按 group 注册页面工厂；工厂在项目 Properties 打开时按项目类型创建页面，并按
  `buildSystemId` 或 `toolchainProviderId` 过滤。
- 一个项目同时只打开一个 Properties 对话框；重复请求会提升已有窗口。
- 项目页读写 `GusuProject.ini` 的稀疏覆盖；页面关闭后实例销毁，设置提供者使用项目 INI。

项目级页面：

- build-system 页：`cpp/build/systems/cmake`、`cpp/build/systems/meson`、`cpp/build/systems/make`、
  `rust/build/systems/cargo`。与 workspace 页使用同一 `SuBuildSettingsPage` 渲染，额外包含
  `Override the workspace defaults for this section` 开关；关闭时移除项目覆盖并继承 workspace，
  打开时写入 `build/<systemId>/*` 与 `tools/<id>`。
- Steps 页：`cpp/build/systems/{cmake,meson,make}/steps`、`rust/build/systems/cargo/steps`，
  位于对应 build-system 页的下一层，页面名为 Steps。它包含配置选择器和 Configure/Build/Install/Clean
  四个 tab，每个 tab 是带顺序的步骤列表：首项为 build-system 的 System 步骤（不可删除），
  用户可以添加 Custom Process Step 并调整顺序。四个列表统一存为
  `build/configuration/<id>/steps` 的 JSON；配置选择器切换时写入 `build/activeConfiguration`。
  所有编辑立即写入项目 INI，`Restore Defaults` 恢复默认 System 步骤。
- File Encodings 页：`editor/encoding`（`SuProjectEncodingPreferencesPage`），位于
  Project Properties。页面编辑项目编码覆盖 `gusu/editor/encoding/project` 和有序路径规则
  `gusu/editor/encoding/rules`（JSON 数组，元素为 `pattern`/`encoding`）。规则使用 Find in
  Files 的 glob 语义、相对项目根匹配、按表格顺序首个匹配生效；编码列是下拉框，支持
  Add/Remove/Move Up/Move Down，空或非法规则不写入。`Restore Defaults` 清空项目编码覆盖和
  规则。解码顺序是 BOM → 手动 Reopen → 路径规则 → 项目编码 → 工作区默认；修改规则只影响
  之后打开或重新加载的文档。规则快照由 `SuTextEncoding::snapshot()` 提供给 Find in Files
  的工作线程，编辑器/同步/搜索的读取共用同一解析。
- Debugger 页：`cpp/build/debugger`、`rust/build/debugger`。页面包含
  `Override the workspace default debugger for this project` 开关和调试器下拉框；
  关闭覆盖时显示继承的 workspace 默认，打开覆盖时把所选 `SuDebuggerEntry` id 写入
  `debug/debugger`；`Restore Defaults` 移除该键。项目页不编辑调试器列表；列表为空时会扫描标准
  kind 并写入机器级 store。
- Tool Chains 列表、File Naming、File Header、File Templates、Outline 没有项目级页面；
  build-system 页选择默认 tool chain，Debugger 页选择调试器条目。
- `SuProjectPreferences::createPages()` 只返回工厂按项目类型实际创建的页面；项目对话框不依赖
  build/editor/VCS 的具体页面类。

## 15. 代码结构与插件归属

Preferences 相关的 core 类型：

| 类/函数 | 位置 | 职责 |
| --- | --- | --- |
| `SuGlobalPreferencesPage` | `core/workbench/` | Global 页 |
| `registerGusuPreferenceCategories()`、`preferenceOverviewDescription()`、`registerGusuPreferenceOverviews()` | `core/workbench/SuPreferenceCategories.cpp` | 类别标签/顺序、overview 描述与注册 |
| `SuPreferencesOverviewPage` | `core/workbench/` | 无页面类别的描述与子链接 |
| `SuCompilerEntry`、`SuCompilerStore`、`SuCompilerScanner` | `core/build/` | 编译器/工具链条目、JSON 存储、扫描与 ABI 推导 |
| `SuBuildSettingsPage` | `core/build/` | 描述符驱动的 build-system/toolchain 表单、工具链选择与预览 |
| `SuBuildStepsPage` | `core/build/` | 项目 Steps 页 |
| `SuDebuggerEntry`、`SuDebuggerStore`、`SuDebuggerScanner`、`SuDebuggerPreferencesPage`、`SuDebuggerProjectPreferencesPage` | `core/run/` | 调试器条目、存储、扫描、页面与项目选择页 |
| `SuProjectPreferences` | `core/project/` | 项目 Properties 页面工厂注册与对话框 |
| `SuCompilerPreferencesPage` | `plugins/ide/cpp/toolchain/` | C/C++ Tool Chains 列表/详情页 |
| `SuRustToolchainPreferencesPage` | `plugins/ide/rust/toolchain/` | Rust Tool Chains 列表/详情页 |

插件归属：

| 插件 | 注册的页面/入口 |
| --- | --- |
| `gusucore` | Global 页；`registerGusuPreferenceCategories()` 与 overview 注册 |
| `gseditorservice` | `editor`、`appearance/editor` |
| `gscppeditor` | `editor/cpp` |
| `gsvcsservice` | `vcs/git`、`appearance/version-control` |
| `gscpptoolchain` | `cpp/build/toolchains` |
| `gscppcmakebuild` | `cpp/build/systems/cmake` 与项目页工厂、Steps 页 |
| `gscppmesonbuild` | `cpp/build/systems/meson` 与项目页工厂、Steps 页 |
| `gscppmakebuild` | `cpp/build/systems/make` 与项目页工厂、Steps 页 |
| `gscppsupport` | `cpp/build/debugger`、项目 Debugger 页、`cpp/file-naming`、`cpp/file-header`、`cpp/file-templates`、`cpp/outline` |
| `gscppclangd` | `lsp/cpp/clangd` |
| `gsrusttoolchain` | `rust/build/toolchains`、`rust/build/debugger`、项目 Debugger 页 |
| `gsrustanalyzer` | `lsp/rust/rust-analyzer` |
| `gscargobuild` | `rust/build/systems/cargo` 与项目页工厂、Steps 页 |
| `gsbuildservice` | 不注册 Preferences 页面 |
| QCW | `appearance`、`notification`、`keys` |

## 16. 测试

Preferences 相关测试覆盖页面树、模型/存储/扫描、页面行为和构建/调试接线：

- `gusu_preferences_tree_test`：加载插件后的页面树、顶层与子级顺序、类别标签、无页面类别的 overview
  描述/子链接与链接跳转；有真实页面的类别没有 overview。
- `gusu_compiler_preferences_test`：ABI 推导、假 `gcc`/`g++` 的扫描与探测、JSON 存储往返、
  自动条目只读与 manual 条目可编辑、Re-detect 保留 manual、Restore Defaults 重新扫描。
- `gusu_debugger_preferences_test`：假 `gdb`/`lldb`/`lldb-dap` 的扫描、GDB 版本门槛、LLDB 与
  版本化适配器的配对、缺少适配器时的 DAP 能力判断、列表/默认存储、Debugger 页与项目 Debugger 页、
  debuginfod 开关与 Restore Defaults。
- `gusu_rust_toolchain_preferences_test`：`rustup toolchain list` 扫描、rustc 详情、手动 rustc 条目、
  Re-detect 与 Restore Defaults。
- `gusu_build_preferences_test`：CMake 页字段、并行 jobs/额外构建参数、workspace/project section 覆盖、
  项目 Properties 工厂与对话框，以及 `defaultToolchain` 选项随 store 更新和不存在 id 的显示。
- `gusu_build_steps_page_test`：Steps 页的配置选择器、四个 tab、默认 System 步骤、增删/移动、
  `build/configuration/<id>/steps` 持久化、按配置隔离与 Restore Defaults。
- `gusu_build_manager_test`：build-system options 解析；选中 toolchain 条目后向 `request.tools` /
  `request.toolchainOptions` 注入编译器、sysroot 与 toolchain file。
- `gusu_cmake_build_system_test`：`-DCMAKE_C_COMPILER:FILEPATH` 等参数、generator/compiler/toolchain
  file 变化时的缓存失效与 reconfigure。
- `gusu_meson_build_system_test` / `gusu_make_build_system_test`：各自页面的描述符字段、命令、
  toolchain 环境与诊断；`gusu_meson_build_integration_test` / `gusu_make_build_integration_test`
  在真实工具可用时覆盖 configure/build/clean。
- `gusu_cpp_new_file_test`：File Naming 风格/后缀、显式后缀优先，以及 File > New 的创建行为。
- `gusu_editor_settings_test`：公共 Editor 页、`editor/cpp` format-on-save、File Header 页、
  项目 File Encodings 页的编码覆盖与路径规则表、编辑器外观页与 clangd 页的设置读写。
- `gusu_cpp_editor_plugin_test`、`gusu_cpp_project_plugins_test`、`gusu_rust_project_plugins_test`、
  `gusu_service_plugins_test`、`gusu_vcs_plugin_test`：页面和项目页的注册断言；`gusu_service_plugins_test`
  还断言通用 `build` 页不存在。
- 调试默认选择的接入由 `gusu_debug_plugin_test` 与 Rust debug 测试覆盖（显式 adapter 优先、项目
  `debug/debugger` 覆盖、workspace 默认与首次发现）。

测试环境沿用现有约定：`QT_QPA_PLATFORM=offscreen`、独立 `XDG_CONFIG_HOME`、不依赖网络；
工具缺失时 skip，不写死依赖系统 GCC/GDB。
