# Editor overview ruler (right-side occurrences gutter)

控件 `SuOverviewRuler` 在 `core/editor`；数据来自 Problems、Search Results 与编辑器
occurrences 三个 owner；设置键 `gusu/editor/overviewRuler`。本文件记录位置、标记模型、合并、
交互与性能取舍。

## 1. 目的

在编辑器右侧提供一条窄条（Eclipse 的 overview ruler），把"整份文件里的问题位置"一屏可见地画出来，
点击即可跳转。它回答三个问题：哪里有问题、哪里有搜索命中、当前 symbol 在哪里出现。

## 2. 位置与尺寸

```text
+------------------------------+--------+
| 文本视口                      |        |
| （overlay scrollbar 浮在       | ruler  |
|   视口右缘之上）               | 12px   |
+------------------------------+--------+
```

- `SuOverviewRuler` 是 `SuPlainTextViewer` 内部与 edit 并排的兄弟控件（`QHBoxLayout`），不是
  右侧 viewport margin；左侧行号/诊断列/折叠列仍由 `setViewportMargins(left, 0, 0, 0)` 负责。
  - 好处：不动 `SuPlainTextEdit` 的 margin/resize 代码，ruler 可独立绘制与测试；
  - overlay scrollbar 仍挂在 edit 上，按 viewport 几何定位，自然落在文本与 ruler 之间，观感与
    Eclipse 一致。
- 宽度固定 12px，不做可拖拽；设置项 `gusu/editor/overviewRuler`（默认开）控制显示。
- 隐藏时不占位；开启时即使暂时没有 mark 也保留 12px，避免搜索到达时文本宽度跳动。
- 高度与 viewer 一致，不参与滚动；它按行号比例定位标记，不随滚动改变。
- 滚轮在 ruler 上转发给 edit 的 viewport；点击不抢焦点。

## 3. 数据来源（三类）

| 来源 | owner | ruler 取什么 |
|---|---|---|
| 诊断 | `problems`（`SuEditorProblems` 发布） | 每行最严重等级（error > warning > info > note），stale 时 `faded` |
| 搜索 / Find References | `search/results`（`SuTextEditor` 发布） | 每个 range 的起始 block；上限 2000 |
| occurrences | `occurrences`（lexical 或 clangd documentHighlight） | 出现行的 block |

- Problems 的 ruler 标记与 `problemsInline` / `problemGutter` **独立**，只受自己的设置控制；
  info/note 仍跟随 `informationProblems`。
- 搜索标记只覆盖当前 Search Results 指向的文件（与面板发布的 `win/gusu/search/matches` 一致）。
- VCS 变更条由 `SuLineChangeBar` 单独绘制，不属于 ruler 的 owner；颜色使用 VCS 状态色角色。

## 4. 标记模型与合并

```cpp
enum class SuOverviewKind { Occurrence, Search, Note, Info, Warning, Error };
struct SuOverviewMark
{
    int block;
    SuOverviewKind kind;
    QColor color;
    QString toolTip;
    bool faded;
    int position;
};
```

- 每个来源以 owner 为单位发布 `QList<SuOverviewMark>`（`SuTextViewer::setOverviewMarks()`）；
  `SuPlainTextViewer` 按 block 合并，同一 block 取 kind 优先级最高的颜色
  （Error > Warning > Info > Note > Search > Occurrence），不叠画。
- tooltip 由 viewer 在合并时统一加粗体行头 `<b>Line N</b>`（1-based；只有 viewer 知道 block 对应
  的行，ruler 没有行概念），再按 kind 顺序聚合去重：一行同时有 error 和搜索命中时，悬停显示两条信息。
  即使 owner 没有发 tooltip，该 mark 也总带行头，悬停任何标记都能看到位置。
- owner 负责自己的信息内容：
  - Problems：诊断消息（富文本；内容由 Problems 提供，行头由 viewer 补）；
  - Search：`1 search hit: QFrame` / `N search hits: QFrame`。keyword 取该 block 首个命中在文档
    中的文本（`mid(start, end-start)`），`simplified()` 压缩空白后截断到 40 字符（超出以省略号
    结尾）；取不到文本时退回只报数量。正则搜索因此可以逐行显示各自匹配到的文本。
  - Occurrence：`1 occurrence of color` / `N occurrences of color`，symbol 来自
    `occurrenceWord()`（semantic 模式可能为空），为空时退回只报数量。
- Search/Occurrence 的动态文本先做 HTML 转义，再用 `<span>...</span>` 包成明确的富文本；这样
  viewer 的 `mightBeRichText()` 判定为真、不会二次转义或把代码里的 `<`、`&` 解释成标记。
- 位置：`y = block / max(1, blockCount - 1) * (height - markHeight)`，按**行号**比例而不是按像素布局；
  折叠掉的行仍然出现在它们原本的比例位置（折叠区的标记会挤在一起，这是 Eclipse 的行为，可接受）。
- 高度：每个标记 4px；宽度 8px（12px 轨道左右各留 2px），鼠标命中容差 6px。
- 点击：取该 y 最近的标记（容差 6px），`emit overviewMarkClicked(block, position)`；每个 mark
  携带其来源 range 的字符偏移（problems 取诊断起点，search 取首个命中起点，occurrence 取该行
  首个出现位置），`SuTextEditor` 直接 `revealPosition(position, center=true)`（会先展开折叠）。
  因此点击 occurrence mark 落在 symbol 上，光标仍在同一个 symbol 内，occurrences 不会因定位而消失；
  只有 owner 没提供 position 时才退回行首。点击空白处不做任何事。
- 悬停：标记下画一条半透明 lane，并显示聚合 tooltip。

## 5. 颜色

ruler 自身不出现 `QColor(...)` 字面量；颜色由 owner 决定。rail 的背景用 `QPalette::Window`
（主题的 `gutterBackground`），与左侧行号 gutter 一致；`AlternateBase` 携带当前行整行高亮
（`currentLine`）的颜色，不作为 rail 背景：

- 诊断沿用 `SuEditorTheme::diagnosticColor()`（`SuProblemVisuals` 的红/琥珀/蓝/灰，明暗一致）；
- search 用 `SuColorScheme::SearchMatch`；
- occurrence 用 `SuColorScheme::Occurrence`；
- `faded` 标记降低 alpha（90），与左侧 gutter 的 hollow token 对应；主题切换时编辑器重发 search /
  occurrence 标记，Problems 由自己的 projection 重发。
- ruler 不使用独立的标记颜色角色；owner 从 `SuEditorTheme` 或 `SuColorScheme` 取色。

## 6. 性能与上限

- `SuPlainTextViewer` 按 block 合并标记，每个 block 一条。搜索与 occurrence 来源受编辑器装饰上限
  约束（搜索命中 2000、occurrence 1000）；Problems 来源为每个有诊断的 block 一条。
- 重算时机：Problems store/映射更新、search payload 到达、occurrences 更新、调色板变化、
  blockCount 变化（只重绘，不改 mark）。
- 绘制只在 `paintEvent` 里遍历合并后的标记列表，不做文档扫描；100k 行文档、2000 标记的绘制预算
  是一遍 O(n) 循环 + 4px 矩形。

## 7. 交互与可访问性

- 与左侧 gutter 不冲突：左侧仍显示逐行图标/标注，ruler 只给全局概览。
- 键盘：不给 ruler 单独快捷键；跳转通过已有的 Next/Previous Problem 与搜索导航完成。
- ruler 不可聚焦（`Qt::NoFocus`），点击不会把焦点从文本移走。

## 8. 实现位置

| 文件 | 作用 |
|---|---|
| `core/editor/SuOverviewRuler.h/.cpp` | 12px 控件：block→y、绘制、hover、tooltip、点击、滚轮转发 |
| `core/editor/SuTextViewer.h` | `SuOverviewKind`/`SuOverviewMark`、owner-keyed API、`overviewMarkClicked` |
| `core/editor/SuPlainTextViewer.h/.cpp` | 与 edit 并排的 ruler、owner 合并、可见性 |
| `core/editor/SuEditorProblems.cpp` | 发布 `problems` owner 的标记 |
| `core/editor/SuTextEditor.cpp` | 发布 `search/results` / `occurrences`，点击跳转，主题重发 |
| `core/editor/SuEditorSettings.*` | `gusu/editor/overviewRuler`（默认 true） |
| `plugins/editorservice/SuEditorPreferencesPage` | "Show the overview ruler" 复选框 |
| `tests/gusu_overview_ruler_test.cpp` | 合并、比例、点击、空点击、可见性、Problems 独立性、tooltip 行头/搜索关键字/occurrence symbol |

## 9. 行为约束

- 一个含 3 个 error、2 个 warning、20 个搜索命中的文件：ruler 上 error 在正确比例位置，搜索命中近似连续
  但不糊成一条；点击任一标记跳到对应行。
- 折叠 500 行后标记仍出现在行号比例位置，不随滚动跳动。
- 关掉 `gusu/editor/overviewRuler` 后 viewer 变宽、ruler 隐藏。
- 主题切换后 rail 背景跟随 palette；mark 颜色由 owner 的 `SuEditorTheme` / `SuColorScheme`
  角色决定，可由 `gusu/colors/*` 覆盖。
- 关掉左侧 gutter/inline 后，Problems 标记仍出现在 ruler 上（`gusu_overview_ruler_test` 守护）。

## 10. 非目标

- VCS 变更条不通过 ruler 绘制，仍由 `SuLineChangeBar` 单独呈现。
- 宽度固定 12px，不可拖拽或配置；不提供 minimap。
- ruler 不引入独立主题角色；颜色由 owner 从 `SuEditorTheme` / `SuColorScheme` 选择。
