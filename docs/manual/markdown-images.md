# Markdown and images

## Markdown editor

Markdown files (`.md`, `.markdown`) open in the Markdown editor. The editor has a source pane and
a live read-only rendered preview built with md4c and litehtml. The top-right toolbar switches
between:

- **Editor Only** — source with Markdown highlighting;
- **Editor and Preview** — split view;
- **Preview Only** — rendered preview only, the default.

The mode is stored in the editor session and restored with the tab. Preview rendering is
debounced while typing; the source and preview have independent Find bars. Find from the Edit
menu targets the pane that has focus. When the preview has focus, Ctrl+C copies the preview
selection, Ctrl+A selects the rendered preview and Ctrl+F opens its Find bar; the preview
context menu offers Copy, Select All and Find.... The preview also has its own zoom, independent
of the source editor: Ctrl++/Ctrl+=, Ctrl+-, Ctrl+0, Ctrl+wheel and the context-menu Zoom
actions. The status-bar percentage still refers to the source editor.

The rendered preview is code-host-style: headings, tables, fenced code blocks, task lists,
blockquotes, inline code and links are styled from the current editor theme. Heading ids are
generated for in-page anchors. Links to local files open in the IDE; local images open in the
lightbox or image viewer. Remote images are not fetched. The preview does not use a browser
engine and does not execute JavaScript.

Code blocks have a visible **Copy** link; clicking it copies the rendered code block. Long code
blocks scroll internally, with Shift+wheel and horizontal wheel/trackpad gestures scrolling the
block sideways. The preview is not an editor; typing belongs in the source pane.

## Markdown Outline

The **Outline** view lists Markdown headings. Selecting one scrolls the preview to the heading.
The Outline follows the rendered heading structure and ignores headings inside fenced code
blocks.

## Images

Image files (PNG, JPEG, GIF, BMP, WebP, ICO, TIFF and SVG) open in the read-only image editor.
The image is scaled down to fit the available area; the editor never modifies the file, and
Save/Replace are no-ops. Session restore keeps existing image tabs; missing files do not open.

Inside Markdown, clicking a local image opens a modeless lightbox with the same shared image
widget. Escape or the context menu closes the lightbox, and the context menu can open the local
file in the system image viewer. Clicking an image wrapped in a link follows the link; Ctrl+click
opens the image instead.

The image widget has no editing, zoom/pan, EXIF or Outline UI in this release. Its context menu
offers **Open in External Viewer**.

## Supported Markdown extent

The renderer covers the Markdown features exercised by the editor tests: headings, emphasis,
lists, blockquotes, fenced and indented code, inline code, links, images, tables, task lists,
horizontal rules and HTML entities. The preview is intentionally offline and read-only. Custom
extensions, diagram rendering and embedded HTML/JavaScript are not part of this preview.
