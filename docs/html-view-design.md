# HTML View (litehtml), Markdown and HTML previews

`htmlview/` is the standalone `gusuhtmlview` shared library behind the Markdown and HTML editor
previews. The Markdown preview renders Markdown to HTML with md4c and displays it in
`SuHtmlView`; the HTML editor passes the document source to the same view with the file as its
base URL.

## 1. Why this exists

The Markdown preview needs deterministic CommonMark HTML with common extensions and a usable CSS cascade: Qt's
rich-text model has no usable CSS cascade on that path, and Qt's Markdown reader is not
extended-Markdown-complete. The preview therefore splits the problem into two independent stages:

```
Markdown source --md4c--> HTML fragment --litehtml--> positioned boxes --SuHtmlView--> QPainter
```

- **md4c** parses extended CommonMark and produces deterministic HTML. It is a small C
  library (MIT).
- **litehtml** parses HTML, applies CSS, lays out the page and handles hit testing/text selection.
  It paints through a `litehtml::document_container`; it does not depend on any GUI toolkit.
- **SuHtmlView** is gusu's Qt/QPainter binding for litehtml: the container backend plus a
  `QAbstractScrollArea` widget. It is reusable for any static HTML page, not only the Markdown
  preview.

## 2. License and provenance

| Component | License | Use in gusu |
|---|---|---|
| litehtml | BSD-3-Clause | vendored under `thirdparty/litehtml` |
| gumbo (bundled by litehtml) | Apache-2.0 | built as part of litehtml |
| md4c | MIT | vendored under `thirdparty/md4c` |

**qlitehtml is deliberately not used.** Its sources are `LicenseRef-Qt-Commercial OR
GPL-3.0-only WITH Qt-GPL-exception-1.0`, which is incompatible with gusu's BSD-3-Clause licence.
The implementation follows litehtml's public API and its BSD-licensed documentation/reference
containers; it is not a copy or a derived work of qlitehtml.

Vendored revisions are recorded in `thirdparty/litehtml/UPSTREAM` and
`thirdparty/md4c/UPSTREAM`:

- litehtml `8e38959686ce431f3ee05c502d7b122c516be41b` (2026-12-19; includes built-in text
  selection/focus/anchor support and the wrapped inline-background alignment fix)
- md4c `f9e5eb232b95b737373ae706648cb75bd259ed1a` (2026-10-19; 0.6.x API)

Only litehtml's library sources are vendored (`src/`, `include/`, `CMakeLists.txt`, `cmake/`,
`doc/`, `LICENSE`, `README.md`). Its tests and Cairo/GTK reference containers are neither built
nor shipped. litehtml's install rules are skipped like QCW's, so they cannot leak into gusu's
install set.

## 3. Targets and files

| Target/file | Role |
|---|---|
| `thirdparty/md4c` (`md4c`, static) | md4c + md4c-html + entity |
| `thirdparty/litehtml` (`litehtml`, `gumbo`, static) | HTML/CSS engine built with upstream CMake |
| `htmlview` (`gusuhtmlview`, **shared**) | `SuHtmlView` + internal `SuHtmlContainer`; does not depend on `gusucore` |
| `plugins/languages/markdown/SuMarkdownRenderer.*` | single-pass md4c renderer, heading metadata, heading-id and code-copy post-passes |
| `plugins/languages/markdown/SuMarkdownPreviewStyle.*` | palette-driven Markdown preview CSS |
| `plugins/languages/markdown/SuMarkdownPreviewFind.*` | Markdown preview find-strip adapter over `SuHtmlView` search |
| `plugins/languages/html/SuHtmlEditor.*` | HTML editor: source, three preview modes, live `SuHtmlView` preview |
| `plugins/languages/html/SuHtmlPreviewFind.*` | HTML preview find-strip adapter over `SuHtmlView` search |

`htmlview/` sits next to `core/` at the repository root. The public header `SuHtmlView.h` uses
`GUSUHTMLVIEW_EXPORT` from `SuHtmlViewGlobal.h`; the litehtml backend header
(`SuHtmlContainer.h`) is private under `htmlview/private/`. The library is built as
`lib/libgusuhtmlview.so` and installed with the gusu libraries; it is not part of the
`gusuTargets` export set.

## 4. SuHtmlView API

```cpp
void setHtml(const QString& html);         // full document or fragment; empty clears
QString html() const;
void setBaseUrl(const QUrl& url);          // relative links/images resolve against this
void setDocumentStyleSheet(const QString& css); // user CSS after litehtml's master stylesheet
void setDefaultFont(const QFont& font);
bool scrollToAnchor(const QString& anchor); // matches id or name; returns false if missing
QString title() const;                      // <title>, from litehtml's set_caption callback
int zoomPercent() const;
void setZoomPercent(int percent);           // 50-300, independent of the host editor
void zoomIn();
void zoomOut();
void resetZoom();
void selectAll();
void clearSelection();
QString selectedText() const;
QString plainText() const;                  // rendered text in reading order

int findMatches(const QRegularExpression& expression, bool wholeWords = false,
                int maxMatches = 20000);    // highlights matches, returns the count
int findMatchCount() const;
int currentFindMatch() const;
bool setCurrentFindMatch(int index);        // makes a match current and scrolls to it
void clearFindMatches();

signals:
void linkClicked(const QUrl& url);          // resolved against the base URL
void imageClicked(const QUrl& url);         // a click on an image, or Ctrl+click on a linked image
void titleChanged(const QString& title);
void findRequested();                       // the preview Find shortcut or context-menu action
```

The widget owns scrolling (vertical; horizontal is off), paint/repaint, mouse/keyboard event
forwarding, Ctrl+C/Ctrl+A/Ctrl+F, a Copy/Select All/Find.../Zoom context menu, cursor changes, anchor
scrolling and the find highlight overlay. The three shortcuts are claimed through
`ShortcutOverride` while the view has focus, so the window's Edit actions act on the rendered
document instead of the source editor behind it. The context menu and keyboard shortcuts use
the same three QActions. `Find...` only emits `findRequested()`; the preview host owns the find
strip. Wheel scrolling follows `QScrollBar`'s rule: a 120-unit `angleDelta`
detent scrolls `QApplication::wheelScrollLines() * singleStep` pixels, fractional detents
accumulate, and `pixelDelta` is used only when `angleDelta` is zero. (On X11/Wayland smooth-scroll
devices `pixelDelta` can be much smaller than `angleDelta`, so preferring it would under-scroll.)

Zoom is per view: `setZoomPercent()` keeps a 50-300% scale independent of any host editor zoom.
The layout uses `viewportWidth / zoom` as the litehtml width and painting scales `QPainter` by the
zoom, so CSS pixels, images, spacing and borders scale together. Scrollbars remain in device
pixels; mouse hit testing, selection repaint, anchor/find scrolling and inner wheel scrolling
convert between device and CSS pixels. The view's context menu and its local Ctrl++/Ctrl+-/
Ctrl+0 shortcuts call the same `zoomIn()`, `zoomOut()` and `resetZoom()` operations.

Selection redraws expand litehtml's reported placement by a line-box margin vertically. A
selected text fragment paints its background across the CSS line box, which is taller than the
text-fragment placement; without the margin, clearing or moving a selection left thin strips of
the old selection above and below each line until a full viewport repaint (such as scrolling).

Wheel events are first offered to litehtml's inner scroll containers (`overflow: auto/scroll`):
Shift+wheel maps to horizontal scrolling, horizontal `angleDelta` is used for trackpads, vertical
wheels scroll the inner container until its end and then chain to the page, and an inner scroll
that consumes the delta does not move the page scrollbar. litehtml's overlay scrollbars are
painted by the container via `draw_scrollbar()`; their hover strip, thumb drag and keyboard
targeting are handled by litehtml's own hit testing.

### Structure

`SuHtmlContainer` implements `litehtml::document_container`:

- fonts: CSS family list to `QFont` (generic `monospace`/`serif`/`sans-serif` mapped to Qt font
  database/system fonts), size/weight/style/decoration, and `font_metrics`;
- text: litehtml splits CJK text into individual characters and keeps Latin words intact, so a
  run can mix the primary family with a fallback font. Painting uses the primary font's baseline
  (`pos.y + QFontMetrics(font).ascent()`), which is the baseline litehtml laid the line out with.
  QPainter's rectangle-aligned `drawText()` instead takes the baseline from the shaped run; a
  fallback glyph such as CJK punctuation then moves the whole run down and its descenders are
  clipped by litehtml's placement rectangle. Drawing at the baseline also lets fallback glyphs
  paint outside the line box, as they do in a browser;
- painting: text, solid/gradient backgrounds, bordered and rounded layers, images, list markers,
  checkbox/combobox markers, litehtml's overlay scrollbars (`draw_scrollbar`), clipping chains;
- resources: `load_image()` resolves against the base URL and decodes **local files only**;
  `http(s)`/`data` images are not fetched (offline default; untrusted Markdown must not cause
  network requests);
- host callbacks: viewport (scroll origin + size), caption, cursor, link activation, image
  activation; `<link>`/`@import` and remote CSS are ignored.

Image activation uses litehtml's bubbling `on_element_click()` hook: a click on an `<img>` emits
`imageClicked`; a linked image follows its link on a normal click, and the view intercepts
Ctrl+click with a small image hit test so the link does not swallow it. The view only reports the
resolved URL; the consumer decides whether to show a lightbox or open an external viewer.

Rounded clipping uses a single radius per box; borders with mixed styles/widths are painted
without corner mitering. Solid/uniform rounded borders are accurate enough for the preview CSS.
Opacity/mask/blend/transform/box-shadow callbacks keep litehtml's no-op defaults.

`SuHtmlView` creates `litehtml::document` objects, calls `render()` / `render_if_needed()`,
updates scrollbar ranges, paints with `-scrollX/-scrollY`, maps event coordinates between viewport
and document space, maps litehtml's redraw boxes back to the viewport, and paints the search
highlight overlay.

### In-page search

Search runs on a host-side index of litehtml text leaves in document order (block boundaries and
`<br>` contribute newlines). `findMatches()` evaluates the `QRegularExpression` against that text,
optionally filters whole-word matches, computes a list of document-space rectangles for every
match and repaints translucent highlight plates (the current match is darker). The Markdown find
strip keeps the match count and next/previous navigation. Search state is cleared whenever the
document is rebuilt. Highlight rectangles are derived from each leaf's placement and font
metrics; a single leaf wrapped across lines (rare: a very long unbreakable token) may highlight
only its first line's geometry. Search highlights are not litehtml's text selection, so found text
is not selected for Ctrl+C.

## 5. Markdown preview integration

`SuMarkdownEditor::renderPreview()` (150 ms debounce) does:

1. `SuMarkdownRenderer::render(text())` -> `{ html, codeBlocks, headings }` (one md4c parse;
   heading metadata and HTML come from the same result);
2. set `SuHtmlView` base URL to the Markdown file URL and stylesheet to
   `SuMarkdownPreviewStyle::styleSheet(preview->palette())`;
3. `setHtml(html)`, restore the previous vertical scroll position (clamped), refresh an open
   preview find strip.

`SuMarkdownRenderer` uses md4c's extended CommonMark features (tables, task lists, strikethrough, permissive
autolinks, admonitions, footnotes; raw HTML passes through). One md4c parse produces both HTML
and the Markdown heading metadata; md4c-html's local heading-observer extension tags Markdown
headings with a temporary index attribute so the post-pass can associate the reported source
offsets with the rendered heading. Result::headings carries level, rendered text, generated id,
heading-text start/end and physical-line start (UTF-16 character offsets in the input); raw HTML
`<hN>` headings are not Markdown heading blocks and are not reported there. Local md4c changes
are recorded in `thirdparty/md4c/UPSTREAM`; md4c symbols are compiled hidden because Qt6Gui links
the system libmd4c, whose parser must not satisfy calls from our extended copy. The HTML
post-passes are deterministic:

- **Heading ids.** Every `<h1..h6>` without an `id` gets one derived from its rendered text:
  lowercase/trim, letters+digits, `-` and `_` kept, whitespace -> `-`; duplicates get `-1`, `-2`.
  Explicit ids are preserved. In-page fragments and the editor's `handlePreviewLink()` use
  `SuHtmlView::scrollToAnchor()`. Markdown headings are also returned in `Result::headings` with
  their ids, which the Outline and the preview sync consume directly.
- **Code blocks.** Every `<pre><code>` is wrapped in `.gusu-code-block` with a `.gusu-copy-code`
  anchor (`gusu-copy:N`); the decoded block text (minus one trailing newline) is returned in
  `codeBlocks`. The editor handles the custom scheme in `handlePreviewLink()` and copies the
  mapping entry. The control is a visible "Copy" link at the top-right of the block.

`SuMarkdownPreviewStyle` produces a small code-host-style stylesheet from a palette built from the
effective editor theme (background/foreground and selection colors; pinned themes are included):
32 px page padding, 16 px body text with 1.6 line height, 2em/1.5em/1.25em/1em/0.875em/0.85em headings,
h1/h2 bottom rules, muted blockquote with a left rail, content-sized tables with automatic column
layout and horizontally scrolling wrappers, 6/13 px cell padding, shaded header row, code background with
16 px block padding, rounded code backgrounds, a
link colour, `img { max-width: 100%; max-height: 100vh; height: auto; }`, code blocks with
`white-space: pre; max-height: 60vh; overflow-x: auto; overflow-y: auto;` and themed
`scrollbar-color`, and the code-copy link.
Light/dark accents are selected from the palette's base lightness. The CSS targets litehtml's
subset (no custom properties, no grid).

Links: `SuHtmlView::linkClicked` delivers a URL resolved against the Markdown file URL.
`handlePreviewLink()` handles `gusu-copy:N`, same-document fragments (`scrollToAnchor`), local
file links (`SuEditorService::openFile()`), and `http`/`https`/`mailto`
(`QDesktopServices::openUrl()`). The preview content is never replaced by a navigation.

Images: relative paths resolve against the Markdown file URL and are loaded by
`SuHtmlContainer` from local files; the CSS bounds them to the preview width and viewport height.
Missing/unreadable images stay empty; remote images are deliberately not fetched. Image decoding
is synchronous on the GUI thread. Clicking a local image opens the modeless
`SuMarkdownImageViewer` lightbox (fit to the screen, Escape closes, context menu hands the file to
the system viewer); a linked image follows the link on a normal click and opens the lightbox with
Ctrl+click.

Outline navigation: `SuMarkdownEditor` overrides `revealPosition()` / `revealRange()`, which the
shared Outline view calls when a row becomes current, and then scrolls the preview. The
recursive Outline rows and the preview anchors come from the same `Result::headings` list;
the editor finds the last heading at or before the source position and calls `scrollToAnchor()`
with that heading's id. Other source reveals (Go to Line, diagnostics) follow in the preview as
well. The editor caches the parse result by current text, so the preview and the Outline share one
md4c parse; if the preview has not rendered that revision yet, the source position is applied
after the next render.

Find: `SuMarkdownPreviewFind` builds the `QRegularExpression` (literal/regex, case, whole-word)
and drives `SuHtmlView::findMatches()` / `setCurrentFindMatch()`; the strip shows counts and
`n of m` after next/previous. Closing the strip clears the highlights. Source and preview strips
remain independent and both can be open at once.

The Outline consumes the renderer's heading metadata; its caret-follow and range behaviour
derive from the same heading list.

## 6. Deliberate limits

- No JavaScript, no form editing, no printing, no animated images, no network resources, no
  accessibility tree.
- litehtml's CSS is a subset: no CSS custom properties and no browser-grade selector coverage.
- Image decoding is synchronous on the GUI thread.
- Find highlights are an overlay, not litehtml selection (see §4); a wrapped long token may have
  approximate highlight geometry. Inner horizontal scrolling re-lays out text; highlight
  rectangles are recomputed but may be approximate for wrapped long tokens.
- Inner code-block scrollbars are litehtml's overlay bars, drawn by `SuHtmlContainer`; they are
  not Qt scrollbars. Code-block horizontal scroll positions reset on each preview re-render.
- Code block copy is a visible injected link; "Copy" is part of the selectable/searchable text.
- `Result::headings` contains Markdown heading blocks only. Raw HTML `<hN>` headings get a
  preview id and work as in-page anchors, but they are not Outline rows. Headings inside
  blockquotes/list items are reported by md4c and do appear in the Outline. The Outline text is
  the rendered heading text, not the raw Markdown markup.
- A link to another file with a `#fragment` opens the target file but does not jump to the target
  heading.
- No source/preview scroll synchronisation.
- CSS borders with mixed sides/radii approximate corner joins; litehtml-supplied opacity/mask/
  blend/transform hooks are ignored.

## 7. Tests and manual inspection

- `gusu_markdown_renderer_test` — md4c -> HTML: Markdown table, task list, strikethrough, autolink,
  fenced code language class, raw HTML pass-through, heading ids (including duplicate suffixes and
  ids from rendered inline markup), heading metadata positions/text/levels in UTF-16 coordinates
  (including formatted, blockquote/list and setext headings), raw HTML heading exclusion, BOM
  handling, code-block wrappers and decoded `codeBlocks` (entities too), empty input.
- `gusu_html_view_test` — offscreen QApplication test: title and non-blank painted output, CJK
  wrapping, mixed Latin/CJK fallback baseline, local/remote images, selection/copy/clear, plain
  text, find count/whole-word/highlight scrolling, id anchors + `scrollToAnchor`, synthetic
  anchor click, md4c -> HTML -> litehtml end to end.
- `gusu_markdown_editor_plugin_test` — three view modes, rendered heading/table/code structure,
  palette stylesheet, painted preview pixels, code-copy link, image-click lightbox, resolved
  in-page and file links (preview content preserved), Outline navigation scrolling the preview,
  source highlighting, snapshot provider, Outline rows, live update, independent editor/preview
  Find; the preview is located as `SuHtmlView`.
- `gusu_html_view_test` can save a snapshot with `GUSU_HTML_VIEW_SNAPSHOT=<path>`;
  `gusu_markdown_editor_plugin_test` accepts `GUSU_MARKDOWN_PREVIEW_SNAPSHOT=<path>` (and writes a
  scrolled code-block snapshot next to it).

Run individually:

```bash
QT_QPA_PLATFORM=offscreen XDG_CONFIG_HOME=/tmp/gusu-htmlview \
  ./build/debug/bin/gusu_html_view_test
QT_QPA_PLATFORM=offscreen XDG_CONFIG_HOME=/tmp/gusu-markdown \
  ./build/debug/bin/gusu_markdown_editor_plugin_test
```

Build options for litehtml are pinned in `thirdparty/CMakeLists.txt` (tests/lint/containers/
webpage/gtkmm4 off). Upstream CMake silently ignores unknown options; check it when updating the
vendored commit.

## 8. Upstream update notes

litehtml's `document_container` is a virtual interface; incompatible releases change the vtable.
Always rebuild litehtml and `gusuhtmlview` together and re-run the tests. Pin a commit in
`UPSTREAM`; do not float to master implicitly. gusu's md4c copy has local extensions
(`MD_BLOCK_H_DETAIL` source offsets, `md_html_ex` heading observer), so `SuMarkdownRenderer` uses
`md_html_ex` rather than `md_html`. Keep those changes when updating the pin, and keep the md4c
static target hidden: Qt6Gui links the system libmd4c, so unhidden md4c symbols can bind to the
system parser and corrupt the extended heading detail ABI.

litehtml also has a local patch: `render_inline_context.cpp` clamps `line_max_width` with a plain
value comparison in `calc_intrinsic_size()` instead of the nested
`std::max(0_px, line_max_width)`. MSVC 19.52 Release kept the reference to the temporary across
the inline loop, and the final intrinsic-width update dereferenced an uninitialized pointer
(0xC0000005 in `gusuhtmlview.dll`) whenever inline content was laid out on Windows. The result is
unchanged; keep the patch when syncing `thirdparty/litehtml` (recorded in
`thirdparty/litehtml/UPSTREAM`).
