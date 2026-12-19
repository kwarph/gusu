# Image viewer and image editor

`SuImageViewer` is the generic image widget in `gusucore`; the Markdown lightbox wraps it in a
dialog and the image editor plugin uses it for image tabs.

## 1. Why this exists

The generic `SuImageViewer` widget serves both the Markdown preview lightbox and a read-only image
editor, so project images (`.png`, `.jpg`, `.jpeg`, `.gif`, `.bmp`, `.webp`, `.ico`, `.tif`,
`.tiff`, `.svg`) open in an editor tab like any other project file. The Markdown plugin does not
own the only way to view an image; the image editor does not depend on the Markdown plugin, and
both link `gusucore`.

## 2. SuImageViewer widget

`core/editor/SuImageViewer.h/.cpp` (target `gusucore`) is a plain `QWidget` that loads one local
file through `QImageReader` (auto-transform aware), paints it centered and scaled **down** to the
available area, and does not upscale small images. A failed load paints the reader error in the
empty area. `imageLoaded(bool)` reports success/failure; `imagePath()`, `image()`, `imageSize()`
and `errorString()` expose the loaded state. The widget owns no file type or editor dependency.

The context menu offers `Open in External Viewer` and emits `contextMenuAboutToShow(QMenu*)` before
executing, so wrappers can append actions. The widget's palette supplies the background; the
Markdown dialog sets a dark palette and the editor uses the normal UI palette.

Deliberate limits: no zoom/pan controls, no animation playback, no editing, no remote files, and no
accessibility tree beyond the painted image.

## 3. Markdown lightbox

`plugins/languages/markdown/SuMarkdownImageViewer` is a thin modeless `QDialog` wrapper around
`SuImageViewer`. It keeps the `markdownImageViewer` object name, sizes itself to the image capped
at 85% of the primary screen, uses a dark palette, closes on Escape or the context menu's Close
action, and deletes itself on close. The image viewer's own context menu also offers the system
viewer.

## 4. Image editor plugin

`plugins/languages/image` builds `gsimageeditor` (`SuImageEditorCreator` plus `SuImageEditor`).
It is profile-neutral (`gusu_mark_shared_plugin`) and deploys to both product plugin directories.

- **File types.** The creator registers the `image` file type (the suffixes above) and associates
  it with the stable view type `gusu.SuImageEditor` (`SuEditorViewTypes::ImageEditor`). The generic
  editor remains the fallback for unclaimed files.
- **View.** `SuImageEditor` subclasses `SuEditor` and owns one `SuImageViewer`. It is read-only,
  never modified, `saveDocument()` is a no-op, `reloadDocument()` re-reads the file, and
  `fileMoved()` updates the tab path/title. `text()` is empty and position APIs are inert.
- **Tab.** The tab title is the basename with the same duplicate-basename disambiguation as text
  editors. Session restore is lazy for existing files. The creator calls
  `SuEditorService::trackEditor()` like the generic editor.
- **Activation.** On becoming the current view the editor publishes `CurrentEditorTopic` with its
  path (ProjectView Link with Editor) and an empty `SelectionTopic` (the previous editor's Outline
  is not attached to an image). `SuTextEditorPrivate::clearActivation()` treats any `SuEditor` as
  an activation subject, so a text editor does not clear the image editor's activation.
- **Not included.** No image editing, zoom/pan, EXIF UI, VCS file-decoration badges, or Outline.
  The editor adds no toolbar actions other than tab close/standard window commands.

## 5. Tests

- `gusu_image_editor_plugin_test` — image suffix claim (case-insensitive), `gusu.SuImageEditor`
  mapping and stable id, opening a real PNG in an editor tab, title/path/read-only state, and the
  shared `SuImageViewer` loading the image.
- `gusu_markdown_editor_plugin_test` — the lightbox opens on an image click and its generic
  `SuImageViewer` child decodes the image.
- `gusu_outline_view_test` — cursor following emits `currentChanged` so QTreeView repaints the
  current row.
