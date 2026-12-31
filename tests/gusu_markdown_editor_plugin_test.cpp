// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Markdown editor plugin: file-type claim, source highlighting, heading Outline, live
// rendered preview (md4c -> SuHtmlView), link routing, find and the three view modes.

#include "TestPluginPaths.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorThemeManager.h"
#include "SuEditorTheme.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuFindBar.h"
#include "SuHtmlView.h"
#include "SuImageViewer.h"
#include "SuOutlineProxyModel.h"
#include "SuPlainTextViewer.h"
#include "SuServices.h"
#include "SuSyntaxHighlightProvider.h"
#include "SuTextEditor.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QColor>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QPalette>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>
#include <QThread>
#include <QToolButton>
#include <QTemporaryDir>
#include <QUrl>

#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>
#include <QcwWindow.h>

#include <functional>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 3000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    return condition();
}

QColor colorAtText(QTextDocument* document, const QString& text)
{
    if (!document)
    {
        return {};
    }
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next())
    {
        const int index = block.text().indexOf(text);
        if (index < 0)
        {
            continue;
        }
        const QList<QTextLayout::FormatRange> formats =
            block.layout() ? block.layout()->formats() : QList<QTextLayout::FormatRange> {};
        for (const QTextLayout::FormatRange& range : formats)
        {
            if (index >= range.start && index < range.start + range.length)
            {
                return range.format.foreground().color();
            }
        }
        return {};
    }
    return {};
}

int fontWeightAtText(QTextDocument* document, const QString& text)
{
    if (!document)
    {
        return QFont::Normal;
    }
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next())
    {
        const int index = block.text().indexOf(text);
        if (index < 0)
        {
            continue;
        }
        const QList<QTextLayout::FormatRange> formats =
            block.layout() ? block.layout()->formats() : QList<QTextLayout::FormatRange> {};
        for (const QTextLayout::FormatRange& range : formats)
        {
            if (index >= range.start && index < range.start + range.length)
            {
                return range.format.fontWeight();
            }
        }
        return QFont::Normal;
    }
    return QFont::Normal;
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

class TestWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-markdown-editor-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsgenericeditor")),
          QStringLiteral("the generic editor plugin loads"));
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gseditorservice")),
          QStringLiteral("the editor service plugin loads"));
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsmarkdowneditor")),
          QStringLiteral("the Markdown editor plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the services start"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is registered"));
    if (!service)
    {
        return 1;
    }

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/README.md")) == QStringLiteral("markdown"),
          QStringLiteral("*.md is claimed as Markdown"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/NOTES.MARKDOWN")) == QStringLiteral("markdown"),
          QStringLiteral("the Markdown suffix is case-insensitive"));
    check(registry->editorForPath(QStringLiteral("/tmp/README.md")) ==
              QString::fromLatin1(SuEditorViewTypes::MarkdownEditor),
          QStringLiteral(".md maps to gusu.SuMarkdownEditor"));

    QTemporaryDir directory;
    const QString path = directory.path() + QStringLiteral("/README.md");
    const QByteArray content { "# Title\n"
                               "## Section One\n"
                               "Some text with `inline code` and [a link](https://example.com), "
                               "[jump](#section-two), [other](other.md).\n"
                               "Some **strong** text.\n"
                               "\n"
                               "| Field | Description | Default | Notes |\n"
                               "| --- | --- | --- | --- |\n"
                               "| `buildDir` | Directory that receives the compiled binaries and intermediate object files | `build/debug` | Created on demand |\n"
                               "| `jobs` | Number of parallel compile jobs | `6` | Ignored for single-file builds |\n"
                               "| `mode` | Build configuration | `Debug` | Release builds strip symbols |\n"
                               "| `url` | https://example.com/a/very/long/path/that/must/wrap/inside/a/narrow/cell/with/many/segments | `-` | link |\n"
                               "\n"
                               "| `field` | Value |\n"
                               "| --- | --- |\n"
                               "| `cell code` | demo |\n"
                               "\n"
                               "![logo](logo.png)\n"
                               "![tall](tall.png)\n"
                               "### Sub\n"
                               "```cpp\n"
                               "# not a heading\n"
                               "int value = 1;\n"
                               "```\n"
                               "## Section Two\n"
                               "| Path | Purpose |\n"
                               "| --- | --- |\n"
                               "| scratch/ | demos |\n"
                               "\n"
                               "> a quoted line\n"
                               "\n"
                               "Setext Heading\n"
                               "==============\n" };
    check(writeFile(path, content), QStringLiteral("the Markdown fixture is written"));
    QImage logo { 2000, 1000, QImage::Format_RGB32 };
    logo.fill(Qt::red);
    check(logo.save(directory.path() + QStringLiteral("/logo.png")),
          QStringLiteral("the Markdown image fixture is written"));
    QImage tallImage { 100, 2000, QImage::Format_RGB32 };
    tallImage.fill(Qt::blue);
    check(tallImage.save(directory.path() + QStringLiteral("/tall.png")),
          QStringLiteral("the tall Markdown image fixture is written"));
    check(logo.save(directory.path() + QStringLiteral("/table-left.png")) &&
              logo.save(directory.path() + QStringLiteral("/table-right.png")),
          QStringLiteral("the table image fixtures are written"));
    const QString otherPath = directory.path() + QStringLiteral("/other.md");
    check(writeFile(otherPath, QByteArray { "# Other\n" }), QStringLiteral("the linked Markdown fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("markdown-editor-plugin-test"));
    window.setupUi();
    window.resize(1000, 700);
    window.show();
    QCoreApplication::processEvents();

    SuEditor* editor = service->openFile(&window, path);
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .md file creates an editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(QString::fromLatin1(editor->metaObject()->className()) == QStringLiteral("SuMarkdownEditor"),
          QStringLiteral("the Markdown plugin produced SuMarkdownEditor"));
    check(editor->filePath() == path, QStringLiteral("the editor shows the Markdown file"));

    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    auto* preview = textEditor->findChild<SuHtmlView*>(QStringLiteral("markdownPreview"));
    check(viewer != nullptr && preview != nullptr, QStringLiteral("the source viewer and the preview exist"));
    if (!viewer || !preview)
    {
        return 1;
    }

    auto* editorOnly = textEditor->findChild<QAction*>(QStringLiteral("markdownModeEditor"));
    auto* splitMode = textEditor->findChild<QAction*>(QStringLiteral("markdownModeSplit"));
    auto* previewOnly = textEditor->findChild<QAction*>(QStringLiteral("markdownModePreview"));
    check(editorOnly && splitMode && previewOnly && editorOnly->isCheckable() && splitMode->isCheckable() &&
              previewOnly->isCheckable(),
          QStringLiteral("the editor offers the three Markdown view modes"));
    check(previewOnly && previewOnly->isChecked() && !viewer->isVisible() && preview->isVisible(),
          QStringLiteral("the default mode shows only the rendered preview"));

    auto* sourcePane = textEditor->findChild<QWidget*>(QStringLiteral("markdownSourcePane"));
    auto* previewPane = textEditor->findChild<QWidget*>(QStringLiteral("markdownPreviewPane"));
    check(sourcePane && previewPane && !sourcePane->isVisible() && previewPane->isVisible(),
          QStringLiteral("the default mode collapses the source pane out of the splitter"));

    if (editorOnly)
    {
        editorOnly->trigger();
        QCoreApplication::processEvents();
        check(viewer->isVisible() && !preview->isVisible() && editorOnly->isChecked(),
              QStringLiteral("editor-only mode hides the preview"));
        check(sourcePane && previewPane && sourcePane->isVisible() && !previewPane->isVisible(),
              QStringLiteral("editor-only mode collapses the preview pane out of the splitter"));
    }
    if (previewOnly)
    {
        previewOnly->trigger();
        QCoreApplication::processEvents();
        check(!viewer->isVisible() && preview->isVisible() && previewOnly->isChecked(),
              QStringLiteral("preview-only mode hides the source"));
        check(sourcePane && previewPane && !sourcePane->isVisible() && previewPane->isVisible(),
              QStringLiteral("preview-only mode collapses the editor pane out of the splitter"));
    }
    if (splitMode)
    {
        splitMode->trigger();
        QCoreApplication::processEvents();
        check(viewer->isVisible() && preview->isVisible(), QStringLiteral("split mode restores both panes"));
        check(sourcePane && previewPane && sourcePane->isVisible() && previewPane->isVisible(),
              QStringLiteral("split mode restores both splitter panes"));
    }

    check(waitFor(
              [preview]()
    {
        return preview->plainText().contains(QStringLiteral("Section One"));
    }),
          QStringLiteral("the preview renders the Markdown heading"));
    const QString previewText = preview->plainText();
    check(previewText.contains(QStringLiteral("scratch/")) && preview->html().contains(QStringLiteral("<table")),
          QStringLiteral("the preview renders Markdown tables"));
    check(preview->html().contains(QStringLiteral("id=\"section-two\"")) &&
              preview->html().contains(QStringLiteral("gusu-code-block")),
          QStringLiteral("the renderer adds heading ids and code-block copy links"));
    check(preview->html().contains(QStringLiteral("<div class=\"gusu-table-wrap\"><table")),
          QStringLiteral("preview tables are wrapped in a horizontal scroller"));

    const QString style = preview->documentStyleSheet();
    check(style.contains(QStringLiteral("padding: 32px")) && style.contains(QStringLiteral("font-size: 16px")) &&
              style.contains(QStringLiteral("max-width: 100%")) && style.contains(QStringLiteral("overflow-x: auto")) &&
              style.contains(QStringLiteral("overflow-y: auto")) &&
              style.contains(QStringLiteral("max-height: 60vh")) && style.contains(QStringLiteral("white-space: pre")),
          QStringLiteral("the preview uses the code-host-style stylesheet and scrollable code blocks"));
    check(style.contains(preview->palette().color(QPalette::Base).name()),
          QStringLiteral("the preview stylesheet follows the palette background"));
    check(style.contains(QStringLiteral("::selection")) &&
              style.contains(preview->palette().color(QPalette::Highlight).name()) &&
              style.contains(preview->palette().color(QPalette::HighlightedText).name()),
          QStringLiteral("the preview selection uses the palette highlight colours"));
    check(style.contains(QStringLiteral("strong { font-weight: 700; }")) &&
              style.contains(QStringLiteral("font-weight: 700;")),
          QStringLiteral("the preview headings and strong text use a bold weight"));
    check(!style.contains(QStringLiteral("table-layout: fixed;")) &&
              !style.contains(QStringLiteral("th:first-child")) &&
              style.contains(QStringLiteral("table {\n    width: auto;")) &&
              style.contains(QStringLiteral(".gusu-table-wrap {\n    max-width: 100%;")) &&
              style.contains(QStringLiteral("overflow-x: auto;")) &&
              style.contains(QStringLiteral("overflow-wrap: break-word;")) &&
              style.contains(QStringLiteral("overflow-wrap: anywhere;")),
          QStringLiteral("preview tables size columns from their content and scroll instead of clipping"));

    SuEditorThemeManager& themeManager = SuEditorThemeManager::instance();
    const bool originalFollowUi = themeManager.followUi();
    const QString originalTheme = themeManager.currentThemeName();
    themeManager.setFollowUi(false);
    themeManager.setCurrentThemeName(QStringLiteral("Gusu Dark"));
    SuEditorThemeManager::publishChanged();
    QCoreApplication::processEvents();
    check(preview->palette().color(QPalette::Base).name() == QStringLiteral("#1e1e1e") &&
              preview->documentStyleSheet().contains(QStringLiteral("background-color: #1e1e1e")),
          QStringLiteral("a pinned editor theme re-renders the preview with that theme's background"));
    themeManager.setFollowUi(originalFollowUi);
    themeManager.setCurrentThemeName(originalTheme);
    SuEditorThemeManager::publishChanged();
    QCoreApplication::processEvents();
    check(preview->palette().color(QPalette::Base).name() != QStringLiteral("#1e1e1e") ||
              QApplication::palette().color(QPalette::Base).name() == QStringLiteral("#1e1e1e"),
          QStringLiteral("restoring the UI-following theme restores the preview palette"));

    // The rendered document paints real pixels (text, table borders, code background).
    QCoreApplication::processEvents();
    const QImage shot = preview->viewport()->grab().toImage();
    int visiblePixels = 0;
    const QRgb background = preview->palette().color(QPalette::Base).rgb();
    for (int y = 0; y < shot.height(); ++y)
    {
        for (int x = 0; x < shot.width(); ++x)
        {
            if (shot.pixel(x, y) != background)
            {
                ++visiblePixels;
            }
        }
    }
    check(visiblePixels > 0, QStringLiteral("the rendered preview paints content"));
    if (const QString snapshotPath = qEnvironmentVariable("GUSU_MARKDOWN_PREVIEW_SNAPSHOT"); !snapshotPath.isEmpty())
    {
        check(shot.save(snapshotPath), QStringLiteral("preview snapshot is written to %1").arg(snapshotPath));
        if (preview->scrollToAnchor(QStringLiteral("sub")))
        {
            QCoreApplication::processEvents();
            const QString codePath = snapshotPath + QStringLiteral(".code.png");
            check(preview->viewport()->grab().save(codePath),
                  QStringLiteral("code-block snapshot is written to %1").arg(codePath));
            preview->verticalScrollBar()->setValue(0);
            QCoreApplication::processEvents();
        }
    }

    // The injected copy link carries the decoded code of the first fenced block.
    QGuiApplication::clipboard()->setText(QString {});
    emit preview->linkClicked(QUrl(QStringLiteral("gusu-copy:0")));
    QCoreApplication::processEvents();
    check(QGuiApplication::clipboard()->text() == QStringLiteral("# not a heading\nint value = 1;"),
          QStringLiteral("the preview code copy link copies the complete fenced code block"));

    emit preview->imageClicked(QUrl::fromLocalFile(directory.path() + QStringLiteral("/logo.png")));
    QCoreApplication::processEvents();
    QDialog* imageViewer = nullptr;
    for (QWidget* topLevel : QApplication::topLevelWidgets())
    {
        if (topLevel->objectName() == QStringLiteral("markdownImageViewer"))
        {
            imageViewer = qobject_cast<QDialog*>(topLevel);
            break;
        }
    }
    check(imageViewer != nullptr && imageViewer->isVisible(),
          QStringLiteral("clicking an image opens the preview image viewer"));
    if (imageViewer)
    {
        auto* imageViewerWidget = imageViewer->findChild<SuImageViewer*>();
        check(imageViewerWidget != nullptr && imageViewerWidget->hasImage(),
              QStringLiteral("the generic image viewer shows the decoded image"));
        imageViewer->close();
        QCoreApplication::processEvents();
    }

    preview->verticalScrollBar()->setValue(0);
    const QUrl currentFileUrl = QUrl::fromLocalFile(path);
    QUrl fragmentUrl = currentFileUrl;
    fragmentUrl.setFragment(QStringLiteral("section-two"));
    emit preview->linkClicked(fragmentUrl);
    QCoreApplication::processEvents();
    check(preview->verticalScrollBar()->value() > 0,
          QStringLiteral("an in-page anchor click navigates to the matching heading"));
    check(preview->plainText() == previewText,
          QStringLiteral("an in-page anchor click keeps the rendered preview content"));

    emit preview->linkClicked(QUrl::fromLocalFile(otherPath));
    QCoreApplication::processEvents();
    SuEditor* linkedEditor = service->editorForFile(otherPath);
    check(linkedEditor != nullptr && linkedEditor->filePath() == otherPath,
          QStringLiteral("a file link opens the target in its own editor"));
    check(preview->plainText() == previewText, QStringLiteral("a file link does not replace the current preview"));
    service->openFile(&window, path);
    QCoreApplication::processEvents();
    check(window.currentView() == textEditor,
          QStringLiteral("the source Markdown editor is current again before the find checks"));

    textEditor->document()->adjustSize();
    const SuEditorTheme theme = SuEditorTheme::fromPalette(QApplication::palette());
    check(colorAtText(textEditor->document(), QStringLiteral("Title")) == theme.color(SuHighlightRole::Type),
          QStringLiteral("a heading is colored as a type"));
    check(colorAtText(textEditor->document(), QStringLiteral("Section One")) == theme.color(SuHighlightRole::Type),
          QStringLiteral("a nested heading is colored as a type"));
    check(colorAtText(textEditor->document(), QStringLiteral("inline code")) == theme.color(SuHighlightRole::String),
          QStringLiteral("an inline code span is colored as a string"));
    check(colorAtText(textEditor->document(), QStringLiteral("int value = 1;")) == theme.color(SuHighlightRole::String),
          QStringLiteral("a fenced code line is colored as code"));
    check(fontWeightAtText(textEditor->document(), QStringLiteral("Title")) == QFont::Bold,
          QStringLiteral("a heading is bold in the editor"));
    check(fontWeightAtText(textEditor->document(), QStringLiteral("strong")) == QFont::Bold,
          QStringLiteral("strong text is bold in the editor"));

    auto* provider = syntaxHighlightProviderForPath(path);
    check(provider != nullptr, QStringLiteral("a snapshot provider is available for Markdown"));
    if (provider)
    {
        const SuTextHighlightSpans spans = provider->highlight(path, QString::fromUtf8(content));
        bool hasHeading = false;
        bool hasCode = false;
        for (const SuTextHighlightSpan& span : spans)
        {
            hasHeading = hasHeading || span.role == SuHighlightRole::Type;
            hasCode = hasCode || span.role == SuHighlightRole::String;
        }
        check(hasHeading && hasCode, QStringLiteral("Markdown snapshot highlighting returns heading and code roles"));
    }

    auto* outline = textEditor->outlineModel();
    check(outline != nullptr, QStringLiteral("the Markdown editor provides an Outline model"));
    if (outline)
    {
        outline->setActive(true);
        outline->refresh();
        QAbstractItemModel* source = outline->sourceModel();
        check(source != nullptr, QStringLiteral("the Outline proxy has a heading source model"));
        if (source)
        {
            check(source->rowCount() == 2, QStringLiteral("setext headings join the top-level Outline rows"));
            const QModelIndex titleRow = source->index(0, 0);
            check(source->data(titleRow).toString() == QStringLiteral("Title"),
                  QStringLiteral("the first Outline row is the H1 title"));
            check(source->rowCount(titleRow) == 2 &&
                      source->data(source->index(0, 0, titleRow)).toString() == QStringLiteral("Section One") &&
                      source->data(source->index(1, 0, titleRow)).toString() == QStringLiteral("Section Two"),
                  QStringLiteral("H2 headings nest under the H1"));
            const QModelIndex sectionOne = source->index(0, 0, titleRow);
            check(source->rowCount(sectionOne) == 1 &&
                      source->data(source->index(0, 0, sectionOne)).toString() == QStringLiteral("Sub"),
                  QStringLiteral("the H3 nests under its H2"));
            const QModelIndex setext = source->index(1, 0);
            check(source->data(setext).toString() == QStringLiteral("Setext Heading"),
                  QStringLiteral("the Setext heading is part of the Outline"));
            const int fencedLine = textEditor->text().indexOf(QStringLiteral("# not a heading"));
            check(fencedLine > 0 && outline->indexForPosition(fencedLine).isValid() &&
                      outline->indexForPosition(fencedLine).data().toString() != QStringLiteral("# not a heading"),
                  QStringLiteral("a heading-looking line inside a code fence is ignored"));
        }
    }

    preview->verticalScrollBar()->setValue(0);
    const int sectionTwoPosition = textEditor->text().indexOf(QStringLiteral("Section Two"));
    textEditor->revealRange(sectionTwoPosition, sectionTwoPosition + QStringLiteral("Section Two").size());
    QCoreApplication::processEvents();
    check(preview->verticalScrollBar()->value() > 0,
          QStringLiteral("Outline navigation also scrolls the preview to the heading"));

    QTextCursor cursor { textEditor->document() };
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(QStringLiteral("\nA new paragraph for the live preview.\n"));
    check(waitFor(
              [preview]()
    {
        return preview->plainText().contains(QStringLiteral("A new paragraph for the live preview."));
    }),
          QStringLiteral("editing the source updates the preview"));

    textEditor->revealPosition(textEditor->text().indexOf(QStringLiteral("Section Two")));
    QCoreApplication::processEvents();
    if (outline)
    {
        const QModelIndex selected = outline->indexForPosition(textEditor->currentOffset());
        check(selected.isValid() && selected.data().toString() == QStringLiteral("Section Two"),
              QStringLiteral("the Outline follows the caret in a heading section"));
    }

    auto* editorFindBar = textEditor->findChild<SuFindBar*>(QStringLiteral("markdownEditorFindBar"));
    auto* previewFindBar = textEditor->findChild<SuFindBar*>(QStringLiteral("markdownPreviewFindBar"));
    check(editorFindBar && previewFindBar && editorFindBar->isHidden() && previewFindBar->isHidden(),
          QStringLiteral("each pane has its own hidden find strip"));
    QAction* findAction = nullptr;
    for (QAction* action : textEditor->findChildren<QAction*>())
    {
        QString label = action->text();
        label.remove(QLatin1Char { '&' });
        if (label == QStringLiteral("Find..."))
        {
            findAction = action;
            break;
        }
    }
    check(findAction != nullptr, QStringLiteral("the editor exposes the Find action"));
    if (findAction && editorFindBar && previewFindBar)
    {
        preview->setFocus(Qt::OtherFocusReason);
        QCoreApplication::processEvents();
        findAction->trigger();
        QCoreApplication::processEvents();
        check(previewFindBar->isVisible() && editorFindBar->isHidden(),
              QStringLiteral("Find with the preview focused opens the preview find strip"));

        previewFindBar->setFindText(QStringLiteral("Section One"));
        check(waitFor(
                  [previewFindBar]()
        {
            return previewFindBar->statusText().contains(QStringLiteral("matches"));
        }),
              QStringLiteral("the preview find strip reports matches"));
        check(preview->findMatchCount() > 0, QStringLiteral("the preview find highlights matches"));
        auto* previewNext = previewFindBar->findChild<QToolButton*>(QStringLiteral("nextButton"));
        check(previewNext != nullptr, QStringLiteral("the preview find strip has a next button"));
        if (previewNext)
        {
            previewNext->click();
            QCoreApplication::processEvents();
            check(preview->currentFindMatch() == 0,
                  QStringLiteral("preview Find selects the first match in the rendered document"));
        }
        auto* previewClose = previewFindBar->findChild<QToolButton*>(QStringLiteral("closeButton"));

        viewer->inputWidget()->setFocus(Qt::OtherFocusReason);
        QCoreApplication::processEvents();
        findAction->trigger();
        QCoreApplication::processEvents();
        check(editorFindBar->isVisible() && previewFindBar->isVisible(),
              QStringLiteral("the editor and preview find strips are independent and can both be open"));
        editorFindBar->setFindText(QStringLiteral("Setext Heading"));
        check(waitFor(
                  [editorFindBar]()
        {
            return editorFindBar->statusText().contains(QStringLiteral("matches"));
        }),
              QStringLiteral("the editor find strip reports matches"));
        auto* editorNext = editorFindBar->findChild<QToolButton*>(QStringLiteral("nextButton"));
        if (editorNext)
        {
            editorNext->click();
            QCoreApplication::processEvents();
            check(textEditor->selectedText() == QStringLiteral("Setext Heading"),
                  QStringLiteral("editor Find still selects the match in the source editor"));
        }
        if (previewClose)
        {
            previewClose->click();
            QCoreApplication::processEvents();
            check(previewFindBar->isHidden() && editorFindBar->isVisible(),
                  QStringLiteral("closing the preview find strip leaves the editor find strip open"));
        }
    }
    if (preview && previewFindBar)
    {
        auto* previewFindAction = preview->findChild<QAction*>(QStringLiteral("htmlViewFindAction"));
        check(previewFindAction != nullptr, QStringLiteral("the Markdown preview exposes its Find action"));
        if (previewFindAction)
        {
            previewFindBar->hide();
            previewFindAction->trigger();
            QCoreApplication::processEvents();
            check(previewFindBar->isVisible(),
                  QStringLiteral("the preview Find action opens the Markdown preview find strip"));
        }
    }
    if (preview)
    {
        preview->setFocus(Qt::OtherFocusReason);
        QCoreApplication::processEvents();
        const int editorZoom = textEditor->zoomPercent();
        QKeyEvent zoomEvent { QEvent::KeyPress, Qt::Key_Plus, Qt::ControlModifier };
        QApplication::sendEvent(preview, &zoomEvent);
        QCoreApplication::processEvents();
        check(preview->zoomPercent() == 110 && textEditor->zoomPercent() == editorZoom,
              QStringLiteral("the Markdown preview keeps its own zoom and leaves the editor zoom alone"));
        preview->resetZoom();
    }

    return failures == 0 ? 0 : 1;
}
