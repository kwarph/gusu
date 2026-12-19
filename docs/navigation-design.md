# Navigate menu and the window navigation history

Go to Definition 的 LSP 实现见
[`language-features-design.md`](language-features-design.md)；本文只描述菜单、命令和历史状态。

## 1. 菜单与命令

Navigate 菜单位于 Run 与 Vcs 之间，由 `SuWindow::setupNavigateMenu()` 创建并注册为
`gusu/Navigate`（`SuNavigateActionIds`）。菜单内容由贡献填充，命令分两类：

| 菜单项 | 命令 id | 默认键 | handler |
|---|---|---|---|
| Go to Definition | `gusu/Edit/definition`（既有） | F12 | 当前编辑器（LSP） |
| Go to Line... | `gusu/Navigate/goToLine` | Ctrl+L | 当前编辑器 |
| Switch Header/Source | `gusu/Navigate/switchHeaderSource` | Ctrl+Tab | 当前编辑器（C++ 编辑器实现 `openCounterpart()`） |
| Back / Forward | `gusu/Navigate/back`、`.../forward` | Alt+← / Alt+→ | 窗口（`SuNavigationHistory`，位置级） |
| Previous / Next Edit Location | `gusu/Navigate/previousEdit`、`.../nextEdit` | Ctrl+Alt+← / Ctrl+Alt+→ | 窗口（`SuNavigationHistory`，编辑位置） |
| Recently Visited / Recent Edits | 两个子菜单 | — | 窗口，菜单打开时填充 |

- Go to Definition 在 Edit 菜单里已经存在，这里用**第二个贡献**（`gusu/Navigate/definition`）把同一个
  命令放进 Navigate；命令本身只有一份，键位也只有一份。
- Switch Header/Source 是唯一由 `SuCppWindow` 追加的 Navigate 项（Rust 窗口不追加；`SuWindow` 只提供
  window-level 的通用命令），插在 Go to Line 与 Back 之间；它的对端查找仍是 C++ 编辑器的
  `SuCppFilePair` 启发式；命令是否可用由 `SuTextEditor::canOpenCounterpart()` 决定，C++ 编辑器在
  `CppEditor::canOpenCounterpart()` 里检查。命令以 Ctrl+Tab 为默认键位，文本编辑器自身也处理
  Ctrl+Tab 并调用同一个 `openCounterpart()`。
- 两个列表子菜单在 `Navigate` 的 `aboutToShow` 里被重新追加到末尾，这样无论贡献以什么顺序填充菜单，
  列表都固定在底部；每个列表最多显示 20 条。两个列表都是**位置列表**，标签是
  `SuProjectManager::displayPathFor()` 的结果加 `:行号`（同一文件可以出现多次，行号用于区分）；
  tooltip 是完整绝对路径。工具栏的 Back/Forward 下拉列表按 Eclipse 的方式各列一个方向：
  Back 菜单是当前游标之前的位置（最近优先），Forward 菜单是之后的位置（最近优先），相邻的同一文件
  条目合并成 `<路径> (N locations)` 一项，点击跳到该组最近的位置；每个菜单最多 10 项。Previous/Next
  Edit Location 在工具栏上是普通按钮，没有下拉：Eclipse 这两个 action 本身就没有历史列表。
  Navigate 菜单里的 "Recently Visited" 是全部位置（最近优先，最多 20 条），"Recent Edits" 是
  全部编辑位置（最近优先），两者是独立于工具栏下拉的便捷入口。
- 四个历史命令都带 codicon（`SuIconNames`）：Back/Forward 用 `arrow-left`/`arrow-right`（导航位置之间移动），
  Previous/Next Edit Location 用 `chevron-left`/`chevron-right`（编辑位置之间步进），这样工具栏上两组
  命令一眼可分。命令注册表为一条命令只声明一个默认键位，因此 Previous/Next Edit Location 只注册
  Ctrl+Alt+← / Ctrl+Alt+→。

## 2. 导航历史（Back / Forward）

导航历史按 Eclipse 的 workbench `NavigationHistory` 语义：

- **历史是位置，不是文件。** 一条记录是 `(path, line, column)`，所以同一个文件的多个导航位置
  会各占一条；Eclipse 的 `TextSelectionNavigationLocation` 保存 selection offset/length，gusu
  用 1-based 行/列表达同一个概念。
- **记录时机。** 打开/切换到编辑器（`currentViewChanged`）和一次导航的开始/到达
  （`NavigationStartTopic`/`NavigationTopic`）都会记录。普通光标移动不记录；同文件内的
  Go to Definition/Go to Line/Problems/Search 跳转会记录。
- **容量 50。** 与 Eclipse workbench 历史的 `CAPACITY = 50` 一致；超出时丢最旧的一条。
- **新导航截断 forward。** 游标不在末尾时记录新位置，会先丢掉游标之后的 forward 条目，再追加，
  与 Eclipse 的 `removeForwardEntries()` 一致。反过来，记录“当前已经指向的位置”是空操作，
  这样窗口观察自己刚回放的那次跳转不会把 Forward 清掉。
- **离开时更新当前位置。** 切换编辑器前，窗口把旧编辑器当前光标写回活动条目（Eclipse
  `markEditor()` 的 `updateEntry()`），因此 Forward 回到的是用户真正离开时的光标，而不是
  上一次导航的目标。
- **精确恢复。** `goBack()`/`goForward()` 只移动游标并返回位置；窗口始终用
  `SuEditorService::openFileAt()` 恢复行/列，文件还开着也一样（Eclipse `selectAndReveal`）。
  回放期间 `replayingNavigation` 抑制所有记录，历史不会被回放本身改写。gusu 的条目是
  caret（path + line/column），范围导航（搜索/Problems 命中）按**选区起点**记录并恢复为起点
  光标；Eclipse 的 `TextSelectionNavigationLocation` 还会保存 selection length，gusu 不保存
  length/选区。
- **两个来源。** 编辑器在移动前发 `NavigationStartTopic`（takeoff），移动后发 `NavigationTopic`
  （arrival）；窗口把两者都作为位置记录，所以同一文件内跳转后 Back 会先回到 takeoff，再回到更早
  的位置。跨文件跳转由 `currentViewChanged` 补充新编辑器的初始位置。
- **不持久化。** 每窗口一份，进程退出即消失；会话恢复打开的 tab 不会自动变成历史条目。
  这一点与 Eclipse 不同（Eclipse 会保存 workbench 导航历史），是 gusu 的有意取舍。

`Recently Visited` 按“最近优先”列出全部位置（最多 20 条）。工具栏的 Back/Forward 箭头菜单由
`SuNavigationHistory::backwardEntries()`/`forwardEntries()` 提供，按恢复顺序（最近优先）列出各自
方向的位置，并用 `fillHistoryMenu()` 把相邻同文件条目折叠成 `(N locations)`。

## 3. 编辑位置历史（Previous / Next Edit Location）

编辑位置历史按 Eclipse 4.17 的 `HistoryTracker<EditPosition>` 语义：

- **容量 15。** 对应 `TextEditorPlugin.EDIT_LOCATION_HISTORY_SIZE = 15`；超出时丢最旧的一条。
- **追加式。** 新编辑永远追加到最新端，**不**截断 anchor 之后的条目；这与 Back/Forward 的
  undo/redo 游标不同。Eclipse 4.17 release note 明确说 "New edit locations are always inserted
  at the end, so original historical ordering is always maintained"。
- **邻近合并。** 同一文件、位置中心相距小于 `EditProximity = 30` 个字符的旧条目会先被删除，
  再把新位置追加到最新端（Eclipse `HistoryTracker::addOrReplace()` + `EditPosition::areCoLocated()`，
  `PROXIMITY_THRESHOLD = 30`）。实现用编辑器报告的 0-based `offset` 计算距离；没有 offset 时
  退化为“同一行且列差 < 30”。这保证输入一个单词不会产生一长串条目，同时保留真正不同的区域。
- **anchor 重置。** 新编辑把 anchor 放到最新条目；第一次 Previous 回到最近一次编辑，再按才往
  更旧走。`goToNextEdit()` 往更新走；到达两端后停留在当前条目。两个命令只要编辑列表非空就都可用
  （Eclipse 的 action enablement 只看 `getLastEditPosition() != null`）。
- **光标移动后的锚定。** 普通光标移动（`SelectionTopic`）调用 `resetEditTraversal()`：anchor 留在
  原地，但下一次 Previous/Next 从 anchor 重新开始，而不是继续上一次遍历方向——对应 Eclipse 4.17
  的 "temporarily anchored to this older historical location for easy exploration"。
- **范围。** Eclipse 的编辑位置历史是 workbench 全局的；gusu 的 `SuNavigationHistory` 归窗口所有，
  所以编辑位置历史是**每窗口一份**，这是与 Eclipse 的有意差异。
- **不持久化。** 进程退出即消失。

窗口用一个 300 ms 的单次定时器去抖：当前编辑器发出 `SuEditor::textChanged()` 后开始计时，
超时记录**触发编辑的那个编辑器**（不是超时时的当前视图，因为期间可能已经切了 tab）的
`(path, line, column, offset)`。当前视图变化时如果定时器还在跑，会先 flush 这条编辑。

## 4. 导航主题（编辑器 → 窗口的接缝）

- `SuSelectionKeys::NavigationStartTopic` = `win/gusu/editor/navigationStarted`：编辑器在移动
  光标**之前**发布，payload 是 `path` / `line` / `column`（1-based），描述即将离开的位置。
  发布点是 `SuTextEditor::revealPosition()`、`revealRange()` 和 `goToLine()`。
- `SuSelectionKeys::NavigationTopic` = `win/gusu/editor/navigated`：移动**之后**发布同一组
  payload，描述到达的位置。
- 普通光标移动（打字、点击、选区）**不发布**这两个主题：它们走 `SelectionTopic`，只用于结束
  编辑历史的遍历方向，不进导航历史。
- 两个主题都要求编辑器是窗口的当前视图（与 `SelectionTopic` 同样的守卫），并且路径非空。
- 历史回放（Back/Forward/Previous/Next Edit）期间窗口抑制这两个主题和 `currentViewChanged`
  的记录，避免“回放产生新历史”。
- 历史快照（History 的只读版本，路径是 `.gusu-history-*` 的伪路径）不会被记录：窗口在
  `entryForEditor()` 里用 `QFileInfo::exists()` 排除，因为这种路径无法再打开。

## 5. 测试

| 测试 | 覆盖 |
|---|---|
| `gusu_navigation_history_test` | 位置级导航链（同文件多条、记录当前位置不丢 forward、新导航截断 forward、离开时更新位置、50 条上限）；编辑位置的追加式语义（15 条、30 字符邻近合并、anchor 重置、Previous/Next 两端停留、光标移动后锚定、不截断历史） |
| `gusu_navigation_window_test` | 真实 `SuWindow` + 编辑器服务：Back/Forward 恢复同一/不同文件的精确光标、同文件导航产生独立位置、回放不新增条目、Forward 在 Back 后仍可用 |
| `gusu_selection_topic_test` | 编辑器发布 `NavigationStartTopic` 的 takeoff 和 `NavigationTopic` 的 arrival；普通光标移动不发布导航主题 |

菜单条目的贡献顺序和列表标签没有 GUI 级 ctest；`gusu_navigation_window_test` 覆盖窗口层的
命令可用性和位置恢复（不加载整套插件，直接建编辑器）。改动 `setupNavigateMenu()` 或
`registerNavigateCommands()` 时按 Vcs 菜单同样的方式人工确认菜单外观。
