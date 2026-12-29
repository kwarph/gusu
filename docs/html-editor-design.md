# HTML editor

`gshtmleditor` (`SuHtmlEditor`) is the language plugin for HTML:

- suffixes `html` and `htm`; `.xhtml` is not claimed;
- vendored `tree-sitter-html` v0.23.2 (MIT), target `treesitterhtml`;
- curated predicate-free highlights for comments, tag names, attributes, entities and doctypes;
  folds for elements, script/style elements and comments;
- `<!--`/`-->` block comments; HTML has no line-comment syntax;
- script and style bodies are raw text and are not highlighted as JavaScript or CSS;
- snapshot highlighting for diff/History through `SuSyntaxHighlightProvider`;
- no HTML language service, validation, embedded-language injection or Outline. Above the
  128 KiB tree-sitter cap the file opens as plain text; folding uses the shared indentation
  fallback.

## 1. Layout and view modes

`SuHtmlEditor` subclasses `SuTextEditor`. Its constructor replaces the base layout's viewer slot
with a horizontal `QSplitter` whose two panes are the shared source viewer and a read-only
`SuHtmlView` preview. Each pane has its own `SuFindBar` above it (the source pane reuses the base
editor's find strip); the Vim command line stays below the splitter.

The view's `topRightToolBar()` exposes three mutually exclusive actions:

| Action | Object name | Behaviour |
|---|---|---|
| Editor Only | `htmlModeEditor` | source only; the preview pane is hidden so the splitter collapses it |
| Editor and Preview | `htmlModeSplit` | both panes side by side |
| Preview Only | `htmlModePreview` | rendered preview only; the source pane (including its find strip) is hidden so the splitter collapses it (**default**) |

The chosen mode is stored in the editor's session `extraState` (`htmlMode`) and restored with the
tab. Find, Replace, Find Next and Find Previous route through the base editor's virtual find
hooks. In preview-only mode, or when the focus is inside the preview pane, they target the
preview and show its own find strip; otherwise they target the source editor. The preview is
read-only, so Replace degrades to Find there.
The preview also exposes a Find... context-menu action and claims Ctrl+C, Ctrl+A and Ctrl+F
while focused; these use the same preview actions as the menu.
The preview has its own zoom, independent of the source editor: Ctrl++/Ctrl+=, Ctrl+-, Ctrl+0
and Ctrl+wheel, plus the context-menu Zoom actions. The editor status-bar percentage continues to
show only the source editor's zoom.

## 2. Live preview

Edits schedule a 150 ms debounce. `SuHtmlEditor::renderPreview()` passes the current source to
`SuHtmlView` (the standalone `gusuhtmlview` shared library: litehtml layout + QPainter). The
preview keeps its vertical scroll position across re-renders.

The preview is static and offline:

- the file being edited is the base URL, so relative links and images resolve against the HTML
  file's directory;
- embedded `<style>` CSS is applied; external stylesheet links are not fetched;
- local images are loaded by `SuHtmlContainer`; remote schemes are not fetched;
- no JavaScript runs and form controls are not editable;
- the editor theme supplies the default background, foreground and selection colors, while
  styles embedded in the HTML take precedence as litehtml resolves them;
- clicking a local file link opens it through `SuEditorService`; `http`, `https` and `mailto`
  links go to the desktop; fragment links scroll to the matching anchor in the current preview.

## 3. Plugin and tests

`SuHtmlEditorCreator` claims the HTML file type and associates it with
`gusu.SuHtmlEditor`. The plugin is profile-neutral and deploys to both `gusu_cpp` and
`gusu_rust`. `SuHtmlPreviewFind` provides the preview find strip's match/cursor state over
`SuHtmlView`'s find index.

Tests: `gusu_html_editor_plugin_test`.
