# Markdown Editor

Markdown editing: source highlighting, live rendered preview (md4c + litehtml),
three view modes and a heading Outline.

## 1. Plugin and file type

`gsmarkdowneditor` (`SuMarkdownEditorCreator`) claims `.md` and `.markdown` as the `markdown` file
type and associates them with `gusu.SuMarkdownEditor`. The plugin is profile-neutral (deployed to
both `gusu_cpp` and `gusu_rust`) and also implements `SuSyntaxHighlightProvider` for diff and
History snapshots. There is no Markdown language service.

## 2. Editor layout and modes

`SuMarkdownEditor` subclasses `SuTextEditor`. Its constructor replaces the base layout's viewer
slot with a horizontal `QSplitter` whose two panes are the shared source viewer and a read-only
`SuHtmlView` preview. Each pane has its own `SuFindBar` above it (the source pane reuses the
base editor's find strip); the Vim command line stays below the splitter.

The view's `topRightToolBar()` exposes three mutually exclusive actions:

| Action | Object name | Behaviour |
|---|---|---|
| Editor Only | `markdownModeEditor` | source only; the preview pane is hidden so the splitter collapses it |
| Editor and Preview | `markdownModeSplit` | both panes side by side |
| Preview Only | `markdownModePreview` | rendered preview only; the source pane (including its find strip) is hidden so the splitter collapses it (**default**) |

The chosen mode is stored in the editor's session `extraState` (`markdownMode`) and restored with
the tab.

Find, Replace, Find Next and Find Previous route through the base editor's virtual find hooks.
In preview-only mode, or when the focus is inside the preview pane, they target the preview and
show its own find strip; otherwise they target the source editor. The preview is read-only, so
Replace degrades to Find there. The two strips are independent (both may be open at once in the
split mode) and each has its own match list, next/previous navigation and status line.
The preview also exposes a Find... context-menu action and claims Ctrl+C, Ctrl+A and Ctrl+F
while focused; these use the same preview actions as the menu.
The preview has its own zoom, independent of the source editor: Ctrl++/Ctrl+=, Ctrl+-, Ctrl+0
and Ctrl+wheel, plus the context-menu Zoom actions. The editor status-bar percentage continues to
show only the source editor's zoom.

## 3. Source highlighting

`SuMarkdownHighlighter` is a lexical `SuHighlighter` with one multi-line state (fenced code
blocks). It colours:

- ATX headings: `#` markers as Keyword, heading text as bold Type;
- fenced code: fence lines as Comment and body lines as String;
- blockquotes: `>` as Keyword and the rest as Comment;
- list markers and horizontal rules as Keyword;
- inline code, links/images, angle links and table pipes;
- emphasis/strikethrough markers. Paired `**`/`__` delimiters mark their content bold (plain text
  keeps the Normal colour as a bold base; nested syntax roles keep their own colour and weight).

`SuMarkdownHighlighter::highlightSnapshot()` returns theme-independent roles for diff/History;
the editor applies the UI theme and recolours on `SuEditorThemeManager::ChangedTopic` and palette
changes.

## 4. Live preview

Edits schedule a 150 ms debounce. `SuMarkdownEditor::renderPreview()` renders the source with
`SuMarkdownRenderer` (md4c) and passes the resulting HTML to `SuHtmlView` (the standalone
`gusuhtmlview` shared library: litehtml layout + QPainter). The preview keeps its vertical scroll
position across re-renders; there is no scroll synchronization between the source and preview.
The editor caches the parse result by current text, so the preview and the Outline share one
md4c parse (whichever refreshes first parses; the other reuses the result).

### 4.1 HTML pipeline

`SuMarkdownRenderer` uses md4c's extended CommonMark features (tables, task lists, strikethrough, permissive
autolinks, admonitions, footnotes) with raw HTML passed through. One md4c parse produces both the
HTML and `Result::headings` through the local md4c heading-observer extension (see
`thirdparty/md4c/UPSTREAM`); each Markdown heading carries its level, rendered text, generated id
and UTF-16 source offsets (heading text start/end and physical line start). Raw HTML `<hN>`
headings are not Markdown heading blocks and are absent from `Result::headings`, but receive a
preview id. The HTML post-passes are deterministic:

- **heading ids**: every `<h1..h6>` without an explicit id gets one from its rendered text
  (lowercase/trim; letters, digits, `-` and `_` kept; whitespace -> `-`; duplicates `-1`, `-2`);
  in-page links and `SuHtmlView::scrollToAnchor()` use these ids; Markdown headings' ids are also
  in `Result::headings` for the Outline and preview sync;
- **code blocks**: every `<pre><code>` is wrapped in `.gusu-code-block` with a `.gusu-copy-code`
  anchor (`gusu-copy:N`); the decoded block text (minus one trailing newline) is returned in
  `Result::codeBlocks`.

The md4c static target is compiled hidden because Qt6Gui links the system libmd4c; without that,
calls from the plugin's md4c-html could bind to the system md4c parser and produce incompatible
`MD_BLOCK_H_DETAIL` offsets.

The preview base URL is the Markdown file URL itself. Relative image paths resolve against its
directory, and fragment-only links resolve to the same document with a fragment.

### 4.2 Stylesheet

`SuMarkdownPreviewStyle::styleSheet(preview->palette())` generates a small code-host-style stylesheet
from the palette (body background, light/dark text, muted text, border, link and
palette-tinted code colours):

- body: 16 px text, 1.6 line height, 32 px page padding;
- headings: 2em/1.5em/1.25em/1em/0.875em/0.85em, 600 weight, 1.25 line height, h1/h2 bottom rules;
- paragraphs: 16 px bottom spacing; lists, blockquotes (muted text + left rail), horizontal rules;
- inline code: monospace, code background, padding, 4 px radius; fenced blocks: one code
  background, 16 px padding, 6 px radius, no line wrapping; long lines scroll horizontally and
  tall blocks are capped at `max-height: 60vh` with vertical scrolling, using themed litehtml
  overlay scrollbars (`scrollbar-color`);
- links: link colour, underline on hover, `overflow-wrap: anywhere` so a long URL wraps; tables:
  automatic content-based layout (`table-layout: auto`, `width: auto`, no fixed column) with
  `overflow-wrap: break-word` cells, wrapped in `.gusu-table-wrap` (`overflow-x: auto`) so a table
  that cannot shrink below a long unbreakable token scrolls horizontally instead of clipping;
  solid borders, 6 px/13 px cell padding, shaded header row;
- images: `max-width: 100%; max-height: 100vh; height: auto;`;
- the injected code-copy link at the top-right of each code block.

The stylesheet only uses properties litehtml supports (no CSS custom properties or grid). The
preview palette is built from the effective `SuEditorTheme` background/foreground and selection
colors, so a pinned editor theme (with Follow the UI theme off) drives the preview's light/dark
base and code tint; the code-host-style accent colors are chosen from that background's
lightness. Palette changes and the `SuEditorThemeManager::ChangedTopic` publish re-render the
preview and regenerate the stylesheet. Headings, `strong` and table headers use weight 700 so a
font without a 600 face still renders them bold, and the generated `::selection` rule uses the
palette's Highlight/HighlightedText pair instead of litehtml's fixed light-blue fallback.

### 4.3 Images

Relative and absolute local images (`![alt](images/demo.png)`) load through `SuHtmlContainer`
against the base URL. Remote schemes are never fetched (offline default). CSS bounds images to the
preview width and viewport height; missing/unreadable images stay empty. File path changes (Save
As/move) update the base URL on the next preview render.

Clicking a local image emits `SuHtmlView::imageClicked` and opens the modeless
`SuMarkdownImageViewer` lightbox. The lightbox is a thin dialog wrapper around the generic
`SuImageViewer` widget from `gusucore`: the image is scaled down to fit the screen, Escape or the
context menu closes it, and its context menu can hand the local file to the system image viewer.
A normal click on an image inside a link follows the link; Ctrl+click opens the image instead (the
view intercepts it before litehtml's anchor callback). The same widget also powers the read-only
image editor tabs described in `docs/image-viewer-design.md`.

### 4.4 Code blocks and copy

Code blocks are styled by CSS. A visible "Copy" link is injected at the top-right of each block
and points at `gusu-copy:N`; `handlePreviewLink()` copies `Result::codeBlocks[N]` to the clipboard.
`pre` is `white-space: pre` with `overflow-x: auto; overflow-y: auto` and `max-height: 60vh`, so
code lines do not wrap and tall blocks scroll instead of making the page very tall. litehtml lays
out the code block as an inner scroll container; `SuHtmlContainer` paints its overlay scrollbars
through `draw_scrollbar()`, and `SuHtmlView::wheelEvent()` offers the wheel to
`document::on_scroll()` before scrolling the page. Shift+wheel and horizontal wheel/trackpad
deltas scroll sideways; vertical wheel deltas scroll the block until it reaches its end and then
chain to the page. The scrollbars are litehtml overlay bars, not Qt scrollbars.

### 4.5 Links

`SuHtmlView::linkClicked` delivers a URL resolved against the Markdown file URL. The editor's
`handlePreviewLink()` handles:

- `gusu-copy:N` -> copy the rendered code block;
- fragment links to the current document -> `SuHtmlView::scrollToAnchor(fragment)`;
- relative and local file links -> `SuEditorService::openFile()` (the current preview content
  stays in place);
- `http`, `https` and `mailto` -> `QDesktopServices::openUrl()`.

A link to another file with a fragment opens the target file without jumping to the target
heading.

### 4.6 Outline navigation and preview

`SuMarkdownEditor` overrides `revealPosition()` and `revealRange()`. The shared Outline view
calls these when an Outline row becomes current (click or keyboard arrows), so selecting
an Outline heading locates the source text and also scrolls the preview to the same heading. The
Outline rows and preview anchors both come from `Result::headings`; the editor finds the last
heading at or before the source position and calls `SuHtmlView::scrollToAnchor()` with its id.
Other source reveals (Go to Line, diagnostics) follow in the preview too. The parse result is
cached by current text so the Outline refresh and preview render share one md4c parse. If the
preview has not rendered the current revision yet, the source position is applied after the next
render.

### 4.7 Find

`SuMarkdownPreviewFind` keeps the preview's own find strip and drives `SuHtmlView`'s search API:
`findMatches(QRegularExpression, wholeWords, maxMatches)` builds a host-side text index of the
rendered text, highlights every match and records the match count; next/previous move the current
match (the strip shows `n of m`) and scroll it into view. Literal/regex, case and whole-word
options mirror the source find. The current match is an overlay highlight, not litehtml's text
selection, so it is not selected for Ctrl+C. Closing the strip clears the highlights.

## 5. Heading Outline

`SuMarkdownOutlineModel` builds rows from `SuMarkdownRenderer::Result::headings`, the same md4c
parse as the preview. md4c therefore decides which headings exist: fenced-code contents are
ignored, headings inside blockquotes/list items are included, and raw HTML `<hN>` headings are
not Markdown heading blocks and are excluded. Rows nest
by heading level; each row's range covers its section up to the next heading of the same or a
higher level, so the Outline caret-follows inside a section. Row text is the rendered heading text
(without Markdown markers), and row positions/ends come from the md4c source offsets.
`SuMarkdownOutlineProxyModel` rebuilds from the editor text and cached parse result when the
Outline attaches and, debounced at 250 ms, while the model is active. The Outline is the shared
`gsoutline` view; no separate Markdown Outline view is created. Making a row current goes
through `SuEditor::revealRange/revealPosition` and therefore also moves the preview (§4.6).

## 6. Tests and limits

| Test | What it pins |
|---|---|
| `gusu_markdown_renderer_test` | md4c -> HTML: Markdown table and its horizontal-scroller wrapper, task list, strikethrough, autolink, fenced code language class, raw HTML pass-through, heading ids (duplicates and markup-derived text), one-pass heading metadata (positions, rendered text, levels; formatted, blockquote/list and setext headings; raw HTML exclusion; BOM), code-block copy wrappers and decoded block text |
| `gusu_markdown_editor_plugin_test` | file-type claim, view creation, the three modes, rendered heading/table/code preview, content-based table columns with the scroller, palette stylesheet, painted preview content, code copy via the injected link, image-click lightbox, resolved in-page and file links with the preview preserved, Outline navigation scrolling the preview, live preview update, independent editor/preview Find, source highlighting, snapshot provider, heading Outline nesting/fence skipping and caret following |
| `gusu_html_view_test` | the library itself: CJK wrapping, local/remote images, selection/copy, plain text, search counts/whole-word/highlight scrolling, anchors, synthetic link click, image click and Ctrl+click on a linked image, Shift+wheel inner horizontal scrolling, vertical inner scrolling with page chain, wrapped inline-code background alignment, md4c end-to-end |

Limits: no Markdown folding or tree-sitter grammar, no remote image fetching, no general
source/preview scroll synchronization (only reveal/Outline navigation maps a heading to the
preview), file links with a fragment open the target file without jumping to the target heading,
preview find highlights are an overlay rather than text selection, and the code copy link is a
visible injected link. Code block horizontal/vertical scroll positions reset on preview
re-render. Raw HTML `<hN>` headings are not Outline rows (they get preview
ids); headings inside blockquotes/list items are Outline rows. See `docs/html-view-design.md` for
the shared view's limits.
