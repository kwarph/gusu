# New-file templates and the C++ File > New entries

## 1. 范围

`File > New` 在通用 `Project... / File... / Folder...` 之后新增三条 C++ 条目：

| 菜单项 | 命令 id | 生成的文​件 |
|---|---|---|
| `C++ Class...` | `gusu/File/newCppClass` | `Name.h` + `Name.cpp` |
| `C/C++ Header File...` | `gusu/File/newCppHeader` | `Name.h` |
| `C/C++ Source File...` | `gusu/File/newCppSource` | `Name.cpp` |

命令、贡献和**窗口级 handler** 都由 `SuCppWindow` 注册（与 Build/Run 菜单同一模式），所以
不需要 ProjectView 处于当前视图就能用。handler 弹出一个收集名字/目录的对话框
（`SuCppNewFileDialog`）；C++ Class 还额外提供一个可选的 namespace 输入，其余两种不询问。
实际写文件在 `SuCppNewFile`。

## 2. 模板存储

- 内置文本在 `plugins/contracts/SuCppTemplates.h`（header-only，window 与 cppsupport 共用）。
- 模板在 Preferences 的 File Templates 页（`cpp/file-templates`）编辑。
- 用户覆盖存在设置里，键为：

| 键 | 模板 |
|---|---|
| `gusu/cpp/templates/classHeader` | C++ Class 的头文件 |
| `gusu/cpp/templates/classSource` | C++ Class 的源文件 |
| `gusu/cpp/templates/headerFile` | 单独的 C/C++ 头文件 |
| `gusu/cpp/templates/sourceFile` | 单独的 C/C++ 源文件 |

- **空值等于"没有覆盖"**，回退到内置文本：清空模板即恢复默认，不会得到"故意为空"的模板。
- 设置读取走 `QcwSettings::get()`，因此 workspace 级基线 / 项目级稀疏覆盖的语义与其它设置一致。

## 3. 占位符

模板是纯文本 + `${placeholder}`，展开器是 `core/common/SuTextTemplate`：只做替换，不做条件或
空白清理；**不认识的占位符原样保留**，避免静默写出空类名。

| 占位符 | 值 |
|---|---|
| `${name}` | 类名（Class）或文件名去扩展名（两个单文件模板） |
| `${namespace}` | New C++ Class 对话框中填写的 namespace，空则不写 |
| `${namespaceOpen}` / `${namespaceClose}` | `namespace x {` 与 `} // namespace x`（各带换行），无 namespace 时为空 |
| `${guard}` | 由文件名推导的 include guard，如 `FOO_BAR_H` |
| `${year}` / `${user}` / `${project}` | 当前年份 / 登录名 / 文件所属项目名 |

内置 Class 模板用 `${namespaceOpen}` / `${namespaceClose}` 各占一行；未填写 namespace 时该行留空。
这是"不做条件段"的代价，换来模板仍然是一段可读、可手改的文本。

## 4. 创建规则

- **命名**：Class 要求合法 C++ 标识符且不是关键字；文件名模板接受裸名字（自动补配置的后缀）或
  已带已知后缀（`.h/.hpp/.hh/.hxx/.h++`、`.c/.cc/.cpp/.cxx/.c++`），后缀保留。
- **命名风格/后缀**：Preferences 的 `cpp/file-naming` 页（`SuCppFileNaming`）决定裸 stem 的风格
  （`keep`/`lowercase`/`snake_case`/`camelCase`/`PascalCase`）与默认 header/source 后缀
  （默认 `.h`/`.cpp`）。Class 名本身不转换，只有生成的文件名用转换后的 stem；对话框预览与真实创建
  共用 `SuCppNewFile::fileNames()`。
- **namespace**：只有 Class 对话框询问；空值表示不包 namespace。值原样写入 `${namespace}`，
  `${namespaceOpen}` / `${namespaceClose}` 为空时两行留空；Header/Source 创建时该值恒为空。
- **目标目录**：对话框默认取 ProjectView 当前选中行对应的目录（选中文件夹=该文件夹，选中文件=其所在
  目录，项目节点=项目根，见 `SuProjectView::targetDirectory()`），其次当前编辑器所在目录，再次当前项目根
  目录，最后 home；必须已存在。ProjectView 的右键菜单里挂的就是窗口的 `File/New` 子菜单，所以"在某个
  子目录上右键 → New" 会直接落到该子目录。
- **不覆盖**：同名文件已存在直接报错并指名文件；写文件用 `QIODevice::NewOnly`，把"不覆盖"做成原子
  规则而不是先查后写。
- **失败回滚**：Class 写完头文件后源文件写失败，会删掉已创建的头文件，不留半个类。
- **文件头**：若 `gusu/cpp/fileHeader/enabled` 开启，`SuFileHeader::prepend()` 在展开后的模板前插入
  License/版权头，占位符为 `${year}/${user}/${project}/${name}/${filename}`（见
  `docs/editor-file-header-design.md`）。
- **创建后的行为**：通过 `SuEditorService::openFile()` 打开创建的文件（Class 先开 `.h` 再开 `.cpp`，
  源文件成为当前 tab）。
- **构建文件同步**：创建成功后，`SuCppWindow` 把新建的文件交给
  `SuProjectBuildFileSync::pathsCreated()`。CMake 项目在 `manageBuildFiles` 开启时把文件加入
  最近 `CMakeLists.txt` 里唯一 target 的源列表（头文件同样加入；无法唯一确定时只提示不改），
  Meson 项目由 `meson.build` 的后端处理，分别见 `docs/project-cmake-sync-design.md` 与
  `docs/meson-editor-design.md` §4。关闭该开关的项目里，新文件不会改构建文件。

## 5. 测试

`tests/gusu_cpp_new_file_test.cpp` 覆盖：标识符/关键字校验、guard 推导、文件名推导、Class 两文件内容、
对话框传入的 namespace 注入、不覆盖、目录不存在、模板覆盖与恢复默认、文件头开关与占位符。模板菜单本身的集成（真实窗口 + 插件加载）
未纳入 ctest，改动 `SuCppWindow::setupNewItemCommands()` 时按 Build/Run 菜单同样的方式人工确认。
