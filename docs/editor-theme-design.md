# Editor syntax themes

语法主题是数据文件，跟随 UI 主题与否可配置；编辑器字体 family/size 仍由 font settings
管理，主题只带每个角色的 bold/italic 等字形。

## 1. 模型

语法主题覆盖：

- 编辑器基础色：background/foreground/selection/current line/line number/gutter/ruler；
- 14 个语法角色：color + bold/italic/underline/strike-through；
- 元数据：variant（light/dark）。

不覆盖 Problems/VCS/Search 语义色；那些继续由 `SuColorScheme` 管理。字体 family/size 也
不进主题。

## 2. 文件组织

```text
core/resources/editor-themes/
  Gusu Light.theme
  Gusu Dark.theme

themes/editor/                 ← 随应用前缀部署的可选主题，安装到 share/gusu/themes/editor/
  Solarized Light.theme
  Solarized Dark.theme

<AppConfigLocation>/themes/editor/
  MyTheme.theme                ← 用户主题
```

- 内置主题进 Qt resource，prefix `/gusu`，运行时路径 `:/gusu/editor-themes`；
- 随程序部署的主题扫描 `<prefix>/share/gusu/themes/editor`（`prefix` 是可执行文件目录的父目录）；
  `gusu_deploy_qcw_data`
  显式复制 `themes/editor`，因此 `GUSU_USE_SYSTEM_QCW=ON` 时也可见；
- 用户主题扫描 `<AppConfigLocation>/themes/editor`，**最后扫描**，同名主题覆盖内置与随程序
  部署的主题；
- 一个主题一个文件，主题名 = 文件名去掉 `.theme` 后缀；目录不被扫描。

## 3. JSON

```json
{
  "schema": 1,
  "variant": "dark",
  "editor": {
    "background": "#1e1e1e",
    "foreground": "#d4d4d4",
    "selectionBackground": "#264f78",
    "selectionForeground": "#ffffff",
    "currentLine": "#30383f",
    "lineNumber": "#858585",
    "gutterBackground": "#252526",
    "rulerBackground": "#252526"
  },
  "syntax": {
    "keyword": { "color": "#569cd6" },
    "function": { "color": "#dcdcaa", "bold": true },
    "comment": { "color": "#9a9a9a", "italic": true },
    "namespace": { "color": "#4ec9b0", "underline": true }
  }
}
```

`bold/italic/underline/strike-through` 缺省为 false（`strikeThrough` 也接受）；颜色字符串
无效时保留默认。Gusu Dark 的 `gutterBackground` 取 `#252526`，与 `#1e1e1e` 的 editor
background 分开，和 Light 的 `#f5f5f5`/`#ffffff` 同一思路。随程序部署的 Solarized Light/Dark
按原始 Solarized palette 取色：背景/正文用 base3/base03 与 base00/base0，选择区用
base2:base01（Light）/ base02:base1（Dark），namespace 用 blue `#268bd2`、macro 用 orange
`#cb4b16`，其余 role 也是 green/yellow/orange/cyan/blue 的 canonical 映射。每个角色只影响该 token 的字形；**选中文本的颜色是全局的**，由
`editor.selectionBackground` / `editor.selectionForeground` 映射到 viewer 的
`QPalette::Highlight` / `QPalette::HighlightedText`，而不是每个角色一份。`currentLine` 是当前编辑器行整行的
背景色，按该颜色直接绘制，不叠加 selection 色；内置 Light/Dark 默认值在浅色主题偏蓝、
深色主题偏灰蓝。

## 4. 选择策略

```text
gusu/editor/theme/followUi   bool，默认 true
gusu/editor/theme/light      string，默认 "Gusu Light"
gusu/editor/theme/dark       string，默认 "Gusu Dark"
gusu/editor/theme/current    string，默认 "Gusu Dark"
```

- `followUi=true`：按 **UI palette**（`QApplication::palette()`）的 `QPalette::Base` 明暗选择
  Light/Dark 主题；
- `followUi=false`：固定使用 `current`，允许 UI Light + 语法主题 Dark；
- 主题切换发布 `app/gusu/editor/themeChanged`，所有 `SuTextEditor`（含 `SuCppEditor`）重新应用；
- 主题基础色会写入 viewer palette，因此固定 Dark 主题在 Light UI 下仍然可读。选择必须从 UI
  palette 解析，不能从 `viewer->palette()` 推导：后者会被已应用的主题覆盖，重新勾选 Follow UI 时
  会继续选择深色。通用编辑器在 `applyEditorTheme()` 里统一用 UI palette；`SuCppEditor` 同样用
  `QApplication::palette()`；
- `SuPlainTextViewer` 同时把主题记在 `SuPlainTextEdit` 上，折叠预览 HTML 用这份主题而不是被覆盖的
  palette。

## 5. 页面

**Appearance > Editor** 包含：

```text
[x] Follow the UI theme
Light theme:            [Gusu Light ▼]
Dark theme:             [Gusu Dark  ▼]
Theme (when not following): [Gusu Dark ▼]
```

下面是语义色（Problems/Search/Occurrence）的 color buttons。Restore Defaults 同时恢复
follow-ui 策略、默认主题和语义色。

## 6. 实现位置

- `core/editor/SuEditorThemeManager`：扫描、解析、选择策略；
- `core/editor/SuEditorTheme`：运行时颜色/字形和基础色；
- `SuPlainTextViewer::setEditorTheme()`：把主题 map 到 QPalette，并交给 `SuPlainTextEdit` 保存一份
  供折叠预览使用；
- `SuTextEditor` 订阅 themeChanged，`applyEditorTheme()` 用 UI palette 重新计算；`SuCppEditor` 同样
  订阅并更新 highlighter 与 viewer；
- `SuEditorAppearancePreferencesPage`：主题选择 + 语义色。

## 7. 限制

- 应用内只提供整套语法主题的选择；语法主题中单个角色的
  color/bold/italic/underline/strike-through 通过主题 JSON 编辑。
- 不支持 Kate 风格的 per-role `selected-text-color`：Qt 的 `QPlainTextEdit` 只用一份
  `QPalette::HighlightedText` 画整个选区，语法格式不会覆盖它；支持它需要自绘选区文本。全局
  `selectionBackground` / `selectionForeground` 控制选中色。
- 用户主题以文件形式放在 `<AppConfigLocation>/themes/editor`；应用内没有 Duplicate/Import/
  Export 用户主题的命令。
