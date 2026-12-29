// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The HTML editor plugin: file-type claims, the SuHtmlEditor view, folding, block comments and
// snapshot highlighting.

#include "TestPluginPaths.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuFindBar.h"
#include "SuFoldingController.h"
#include "SuHtmlView.h"
#include "SuPlainTextViewer.h"
#include "SuServices.h"
#include "SuSyntaxHighlightProvider.h"
#include "SuTextEditor.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>
#include <QWidget>

#include <functional>

#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>
#include <QcwWindow.h>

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

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-html-editor-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsgenericeditor")),
          QStringLiteral("the generic editor plugin loads"));
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gseditorservice")),
          QStringLiteral("the editor service plugin loads"));
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gshtmleditor")),
          QStringLiteral("the HTML plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the services start"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is registered"));
    if (!service)
    {
        return 1;
    }

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/index.html")) == QStringLiteral("html"),
          QStringLiteral("*.html is claimed by suffix"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/index.HTM")) == QStringLiteral("html"),
          QStringLiteral("*.htm is claimed case-insensitively"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/index.xhtml")).isEmpty(),
          QStringLiteral("XHTML is not claimed by the HTML plugin"));
    check(registry->editorForPath(QStringLiteral("/tmp/index.html")) ==
              QString::fromLatin1(SuEditorViewTypes::HtmlEditor),
          QStringLiteral("an HTML file maps to the HTML editor"));

    QTemporaryDir directory;
    const QString path = directory.path() + QStringLiteral("/index.html");
    const QByteArray content { "<!DOCTYPE html>\n"
                               "<html>\n"
                               "  <head>\n"
                               "    <title>Demo</title>\n"
                               "    <style>.card { color: red; }</style>\n"
                               "  </head>\n"
                               "  <body>\n"
                               "    <!-- note\n"
                               "         second line\n"
                               "         third line -->\n"
                               "    <div id=\"main\" class=\"card\">Hello &amp;</div>\n"
                               "    <script>console.log(\"hi\");</script>\n"
                               "  </body>\n"
                               "</html>\n" };
    check(writeFile(path, content), QStringLiteral("the HTML fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("html-editor-plugin-test"));
    window.setupUi();
    window.resize(1000, 700);
    window.show();
    QCoreApplication::processEvents();

    SuEditor* editor = service->openFile(&window, path);
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .html file creates an editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(QString::fromLatin1(editor->metaObject()->className()) == QStringLiteral("SuHtmlEditor"),
          QStringLiteral("the HTML plugin produced SuHtmlEditor"));
    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the HTML editor owns a syntax session"));
    check(textEditor->foldingController() && textEditor->foldingController()->ranges().size() >= 2,
          QStringLiteral("HTML elements produce fold ranges"));
    check(textEditor->foldingController() && textEditor->foldingController()->hasCommentRanges(),
          QStringLiteral("a multi-line HTML comment is a comment fold range"));

    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the HTML editor has a text viewer"));

    auto* preview = textEditor->findChild<SuHtmlView*>(QStringLiteral("htmlPreview"));
    auto* editorOnly = textEditor->findChild<QAction*>(QStringLiteral("htmlModeEditor"));
    auto* splitMode = textEditor->findChild<QAction*>(QStringLiteral("htmlModeSplit"));
    auto* previewOnly = textEditor->findChild<QAction*>(QStringLiteral("htmlModePreview"));
    auto* sourcePane = textEditor->findChild<QWidget*>(QStringLiteral("htmlSourcePane"));
    auto* previewPane = textEditor->findChild<QWidget*>(QStringLiteral("htmlPreviewPane"));
    check(preview && editorOnly && splitMode && previewOnly, QStringLiteral("the HTML editor offers the three view modes and a preview"));
    check(sourcePane && previewPane, QStringLiteral("the HTML editor has source and preview panes"));
    if (preview)
    {
        check(previewOnly && previewOnly->isChecked() && viewer && !viewer->isVisible() && preview->isVisible(),
              QStringLiteral("the default mode shows only the rendered HTML preview"));
        check(sourcePane && previewPane && !sourcePane->isVisible() && previewPane->isVisible(),
              QStringLiteral("the default mode collapses the source pane out of the splitter"));
        check(waitFor([preview]()
        {
            return preview->plainText().contains(QStringLiteral("Hello"));
        }),
              QStringLiteral("the HTML preview renders the document"));
        check(preview->baseUrl() == QUrl::fromLocalFile(path),
              QStringLiteral("the preview resolves relative resources against the HTML file"));
    }
    if (editorOnly)
    {
        editorOnly->trigger();
        QCoreApplication::processEvents();
        check(viewer && viewer->isVisible() && preview && !preview->isVisible() && editorOnly->isChecked(),
              QStringLiteral("editor-only mode hides the preview"));
        check(sourcePane && previewPane && sourcePane->isVisible() && !previewPane->isVisible(),
              QStringLiteral("editor-only mode collapses the preview pane out of the splitter"));
    }
    if (splitMode)
    {
        splitMode->trigger();
        QCoreApplication::processEvents();
        check(viewer && viewer->isVisible() && preview && preview->isVisible(),
              QStringLiteral("split mode shows source and preview"));
        check(sourcePane && previewPane && sourcePane->isVisible() && previewPane->isVisible(),
              QStringLiteral("split mode shows both splitter panes"));
    }
    if (previewOnly)
    {
        previewOnly->trigger();
        QCoreApplication::processEvents();
        check(viewer && !viewer->isVisible() && preview && preview->isVisible() && previewOnly->isChecked(),
              QStringLiteral("preview-only mode hides the source"));
    }
    const QString beforeComment = textEditor->document()->toPlainText();
    if (viewer)
    {
        QTextCursor cursor { textEditor->document()->findBlockByNumber(10) };
        viewer->setTextCursor(cursor);
        QKeyEvent addComment { QEvent::KeyPress, Qt::Key_Slash, Qt::ControlModifier | Qt::ShiftModifier,
                               QStringLiteral("/") };
        QApplication::sendEvent(viewer->inputWidget(), &addComment);
        check(textEditor->document()->toPlainText().contains(QStringLiteral("<!--")) &&
                  textEditor->document()->toPlainText().contains(QStringLiteral("-->")),
              QStringLiteral("the HTML block comment action uses <!-- and -->"));
        QKeyEvent removeComment { QEvent::KeyPress, Qt::Key_Backslash, Qt::ControlModifier | Qt::ShiftModifier,
                                  QStringLiteral("\\") };
        QApplication::sendEvent(viewer->inputWidget(), &removeComment);
        check(textEditor->document()->toPlainText() == beforeComment,
              QStringLiteral("the HTML block comment action toggles back cleanly"));
    }

    auto* provider = syntaxHighlightProviderForPath(path);
    check(provider != nullptr, QStringLiteral("a snapshot provider is available for HTML"));
    if (provider)
    {
        const QString text = QString::fromUtf8(content);
        const SuTextHighlightSpans spans = provider->highlight(path, text);
        bool hasComment = false;
        bool hasType = false;
        bool hasField = false;
        bool hasString = false;
        bool hasConstant = false;
        for (const SuTextHighlightSpan& span : spans)
        {
            hasComment = hasComment || span.role == SuHighlightRole::Comment;
            hasType = hasType || span.role == SuHighlightRole::Type;
            hasField = hasField || span.role == SuHighlightRole::Field;
            hasString = hasString || span.role == SuHighlightRole::String;
            hasConstant = hasConstant || span.role == SuHighlightRole::Builtin;
        }
        check(hasComment && hasType && hasField && hasString && hasConstant,
              QStringLiteral("HTML snapshot highlighting returns comment, tag, attribute and entity roles"));
        const int styleOffset = text.indexOf(QStringLiteral("color: red"));
        const int scriptOffset = text.indexOf(QStringLiteral("console.log"));
        bool bodyHighlighted = false;
        for (const SuTextHighlightSpan& span : spans)
        {
            if (span.role == SuHighlightRole::Normal)
            {
                continue;
            }
            const int spanEnd = span.start + span.length;
            if (span.start < styleOffset + 10 && spanEnd > styleOffset)
            {
                bodyHighlighted = true;
            }
            if (span.start < scriptOffset + 11 && spanEnd > scriptOffset)
            {
                bodyHighlighted = true;
            }
        }
        check(!bodyHighlighted, QStringLiteral("script and style bodies stay raw text"));
    }

    auto* previewFindBar = textEditor->findChild<SuFindBar*>(QStringLiteral("htmlPreviewFindBar"));
    auto* editorFindBar = textEditor->findChild<SuFindBar*>(QStringLiteral("htmlEditorFindBar"));
    check(previewFindBar && editorFindBar && previewFindBar->isHidden() && editorFindBar->isHidden(),
          QStringLiteral("the HTML editor has hidden find strips for the source and preview"));
    if (preview && previewFindBar)
    {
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
        check(findAction != nullptr, QStringLiteral("the HTML editor exposes the Find action"));
        if (findAction)
        {
            preview->setFocus(Qt::OtherFocusReason);
            QCoreApplication::processEvents();
            findAction->trigger();
            QCoreApplication::processEvents();
            check(previewFindBar->isVisible() && editorFindBar && editorFindBar->isHidden(),
                  QStringLiteral("Find with the HTML preview focused opens the preview find strip"));
            previewFindBar->setFindText(QStringLiteral("Hello"));
            check(waitFor([preview]()
            {
                return preview->findMatchCount() > 0;
            }),
                  QStringLiteral("the HTML preview Find highlights matches"));
        }
    }
    if (preview && previewFindBar)
    {
        auto* previewFindAction = preview->findChild<QAction*>(QStringLiteral("htmlViewFindAction"));
        check(previewFindAction != nullptr, QStringLiteral("the HTML preview exposes its Find action"));
        if (previewFindAction)
        {
            previewFindBar->hide();
            previewFindAction->trigger();
            QCoreApplication::processEvents();
            check(previewFindBar->isVisible(),
                  QStringLiteral("the preview Find action opens the HTML preview find strip"));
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
              QStringLiteral("the HTML preview keeps its own zoom and leaves the editor zoom alone"));
        preview->resetZoom();
    }

    if (preview)
    {
        QTextCursor cursor { textEditor->document() };
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("<p>Live preview update</p>\n"));
        check(waitFor([preview]()
        {
            return preview->plainText().contains(QStringLiteral("Live preview update"));
        }),
              QStringLiteral("editing the HTML source updates the live preview"));
    }

    return failures == 0 ? 0 : 1;
}
