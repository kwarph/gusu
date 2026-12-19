# Editor semantic colors

语法高亮色由 `SuEditorThemeManager` 的主题 JSON 管理，见 `editor-theme-design.md`。非语法
语义色由 `SuColorScheme` 统一提供，覆盖编辑器诊断、VCS 状态、搜索与 occurrence 装饰。

## 1. 角色

| 角色 | 默认 | 使用方 |
|---|---|---|
| `ProblemError` / `ProblemWarning` / `ProblemInfo` / `ProblemNote` | `#e5484d` / `#b8860b` / `#3794ff` / `#8a8a8a` | 编辑器诊断、gutter、Problems 面板、未匹配的括号 |
| `VcsNew` / `VcsModified` / `VcsRenamed` / `VcsDeleted` / `VcsConflicted` | `#2ea043` / `#3d8bfd` / `#a371f7` / `#f85149` / `#d96a1f` | 项目树、编辑器 tab、Changes |
| `SearchMatch` / `SearchCurrent` | `#3d8bfd` / `#f0a020` | `SearchMatch` 用于编辑器搜索装饰与 overview ruler；`SearchCurrent` 没有读取方 |
| `Occurrence` | `#b0bec5` | occurrence 装饰、overview ruler |

`SuColorScheme::color(role)` 返回用户覆盖或默认；覆盖写
`gusu/colors/<id>`（例如 `gusu/colors/problem-error`），值是 `QColor::HexArgb` 字符串。
覆盖是**单色**，同时用于浅色和深色主题。

## 2. 页面

- `appearance/editor`（`gseditorservice`）：Problems、Search、Occurrence 颜色；
- `appearance/version-control`（`gsvcsservice`）：五种 VCS 状态色。

每个页面把色块放在带标题的 `QGroupBox` 中，并在组内用 `QLabel` 说明这些颜色控制哪些界面
元素、点击色块即可修改；色块使用 pointing-hand cursor 和 "Click to choose a color" tooltip，
避免把右侧的 hex 色块误认为只读文本。

两个页面都只修改 `SuColorScheme`，Restore Defaults 删除对应覆盖。改色后立即刷新所有
widget；编辑器页另外发布 `app/gusu/editor/settingsChanged`，让打开的编辑器重新应用装饰。

## 3. 缓存与刷新

`SuColorScheme` 在首次读取时把覆盖载入进程内缓存，绘制路径不反复读 QSettings；
`setColor`/`clearColor` 同时更新缓存。设置页是唯一写入口；外部手工改 QSettings 需要重启
才能进入缓存。

## 4. 限制

- 覆盖是单色，不按浅色/深色主题分别设置；
- 颜色变更通过刷新所有 widget 生效，没有按窗口或视图的定向刷新；
- 应用内没有逐角色的颜色/字形编辑器；语法角色的颜色与字形通过主题 JSON 文件设置，
  `Appearance > Editor` 只选择整套主题并编辑语义色（见 `editor-theme-design.md`）。
