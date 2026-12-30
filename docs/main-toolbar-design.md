# Main tool bar

内容固定，**不随 perspective 切换而改变**；插件不向主工具栏贡献条目。

## 1. 位置与生命周期

`SuIdeWindow::setupMainToolBar()` 在 `postSetupUi()` 里创建一条 `QToolBar`
（objectName `mainToolBar`），通过 `QcwWindow::addTopToolBar()` 放进 top toolbar area，因此它排在
perspective tool bar 之前。窗口级、每次窗口创建一次；perspective 切换不重建、不隐藏。

工具栏 icon size 固定 16px（与 view toolbar、codicon 规则一致），按钮只显示图标，tooltip 取 action 文本。

## 2. 条目

| 组 | 条目 | 来源 |
|---|---|---|
| File | New（菜单按钮） | 窗口的 `File/New` 菜单（与 File 菜单、项目树右键共用同一 QMenu） |
| File | Open File | `SuWindowActionIds::OpenFileCommand` |
| File | Open Recent Files（菜单按钮） | 窗口的 `File/OpenRecent` 菜单 |
| File | Save / Save As / Save All | `QcwWindowActionIds::ActionSave/SaveAs/SaveAll` |
| Build | Build | `SuBuildActionIds::Build` |
| Build | Build configuration combo | `mainToolBarBuildConfiguration`：当前项目的活动 configuration（Debug/Release/…）；切换写 `build/activeConfiguration` 并刷新 artifact |
| Build | Build Settings | `SuBuildActionIds::Settings`（gear）：打开当前项目的 build-system 页面（`SuProjectSettingsDialog`，group 前缀 `cpp/build/systems/`）；Build 菜单里也排在最前 |
| Edit | Find References | `SuEditorActionIds::FindReferences` |
| Edit | Find in Files | `SuWindowActionIds::FindInFiles` |
| Edit | Format | `SuEditorActionIds::Format` |
| Edit | Vim Mode（checkable） | `SuEditorActionIds::ToggleVimMode` |
| Edit | Word Wrap（checkable） | `SuEditorActionIds::ToggleWordWrap`（Edit 菜单也有一项；写入 `gusu/editor/wordWrap`） |
| Edit | Show Whitespace（checkable） | `SuEditorActionIds::ToggleWhitespace`（Edit 菜单也有一项；写入 `gusu/editor/showWhitespace`） |
| Navigate | Back / Forward（带访问列表下拉） | `SuNavigateActionIds::Back/Forward` |
| Navigate | Previous / Next Edit Location（普通按钮，无下拉） | `SuNavigateActionIds::PreviousEdit/NextEdit` |

- **Build** 组只在 profile 以 Build UI 开启构造时加入。`gusu_cpp`/`gusu_rust` 使用默认开启；
  `gusu_python` 以关闭状态构造，所以没有 Build、配置下拉框和 Build Settings 三个条目。
- 主工具栏在 File/Build 组之后、Edit 组之前调用
  `SuIdeWindow::addProfileToolBarItems(QToolBar*)`。`gusu_python` 用这个入口放置
  `Python:` 标签和 `pythonInterpreterSelector` 解释器下拉框（它不再出现在状态栏）。
- 单 action 的条目用的是**窗口的 command action 本体**（`commandAction(id)`），所以菜单、工具栏、
  键位绑定驱动的是同一个对象；action 的启用状态由当前 handler 决定（例如没有编辑器时 Save 禁用）。
- New、Open Recent 是菜单按钮（`QToolButton::InstantPopup`）：QCW 的 contribution 只能携带命令，
  不能携带菜单，所以这两个按钮手工创建，菜单对象本身仍是窗口的那一个。
- 导航的 Back/Forward 两个按钮是 `SuSplitToolButton`：普通动作按钮执行 action，右侧带箭头的菜单按钮
  弹出对应方向的历史列表。两者各自使用 `backwardEntries()`/`forwardEntries()`（最近优先，最多 10 项，
  相邻同文件条目折叠为 `<路径> (N locations)`）。Previous/Next Edit Location 是普通命令按钮，
  没有下拉：Eclipse 的 `GotoLastEditPositionAction`/`GotoNextEditPositionAction` 本身就没有历史
  列表。Navigate 菜单里的 "Recently Visited"/"Recent Edits" 子菜单保留，作为完整列表的便捷入口。
- Vim Mode、Word Wrap 与 Show Whitespace 按钮分别和 Edit 菜单共享同一个 checkable action，
  checked 状态来自 `gusu/editor/vim`、`gusu/editor/wordWrap` 与 `gusu/editor/showWhitespace`。

## 3. 图标

全部走 `SuIcons::icon()` + `SuIconNames` 的契约：条目使用 `NewFile`、`GoToFile`、`History`、
`References`、`Wand`、`Vim`、`Whitespace` 等名字（Edit 菜单里的 Word Wrap 用同一契约的
`WordWrap`）；导航四项用 `ArrowLeft`/`ArrowRight` 与
`ChevronLeft`/`ChevronRight`，文件历史是完整箭头、编辑位置是 chevron；`gear`（Build Settings）
来自 `Gear`。不依赖桌面图标主题。

Vim Mode 使用 vendored Teenyicons `vim.svg`（MIT，线框风格，与 codicon 的描边一致；不是 Vim
官方 logo，也不是 codicon 的一部分；文件头保留上游 MIT 文本）。

按钮尺寸由主题统一：`themes/ui/*/main.css` 里 `QToolBar QToolButton` 是 19px 的方形命中区。
带下拉菜单的按钮（导航 Back/Forward 两项）用可复用的 `SuSplitToolButton`（`core/common`）：它不是一个
`MenuButtonPopup`，而是「一个普通动作按钮 + 一个 16px 的箭头按钮」并排组成。原因是 QSS 下
`QStyleSheetStyle` 给 `MenuButtonPopup` 按钮算宽度时 `PM_MenuButtonIndicator` 返回 0，箭头和图标
被挤进同一个 19px；把宽度调大又会让 QSS 把图标居中到整个宽度，左边留空。拆成两个标准按钮后，
主题、样式、DPI 都按普通 toolbar 按钮处理；split button 都使用这个类，不需要再写 CSS
或逐按钮调宽度。

## 4. 插件贡献

主工具栏是 `SuIdeWindow` 里的一组固定条目，不由 QCW contribution 填充，插件也不能向它添加条目。
需要菜单的按钮在 `SuIdeWindow` 中手工创建，因为 QCW contribution 只携带命令，不能携带菜单；
条目仍然持有窗口的 command action 本体，不为工具栏另造 QAction。

## 5. 测试

`gusu_vcs_plugin_test` 创建真实 C++ 窗口后断言：`mainToolBar` 存在且位于 top area；Save、Save All、
Build、Find References、Vim Mode 的 action 在工具栏上；Navigate Back 在某个 QToolButton 的
defaultAction 上；Build Settings 是真实命令（有项目时启用）且在工具栏上；工具栏上有
`mainToolBarBuildConfiguration` combobox。该测试也覆盖 Vim Mode、Word Wrap 和 Show Whitespace：
它们是工具栏和 Edit 菜单共用的 checkable action，checked 状态分别与 `gusu/editor/vim`、
`gusu/editor/wordWrap`、`gusu/editor/showWhitespace` 设置同步，点击可切换设置。
