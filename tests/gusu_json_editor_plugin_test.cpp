// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The JSON editor plugin: file-type claims, the SuJsonEditor view, highlighting, folding,
// comment-action policy and the snapshot provider.

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorTheme.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuDocumentSyntax.h"
#include "SuFoldingController.h"
#include "SuPlainTextViewer.h"
#include "SuServices.h"
#include "SuSyntaxHighlightProvider.h"
#include "SuTextEditor.h"

#include <QAction>
#include <QApplication>
#include <QColor>
#include <QFile>
#include <QKeyEvent>
#include <QMenu>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>
#include <QTemporaryDir>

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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-json-editor-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgseditorservice.so")),
          QStringLiteral("the editor service plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsjsoneditor.so")),
          QStringLiteral("the JSON plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the services start"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is registered"));
    if (!service)
    {
        return 1;
    }

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/data.json")) == QStringLiteral("json"),
          QStringLiteral("*.json is claimed by suffix"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/config.JSON")) == QStringLiteral("json"),
          QStringLiteral("the JSON suffix is case-insensitive"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/CMakePresets.json")) == QStringLiteral("json"),
          QStringLiteral("CMakePresets.json is now claimed as JSON"));
    check(registry->editorForPath(QStringLiteral("/tmp/data.json")) ==
              QString::fromLatin1(SuEditorViewTypes::JsonEditor),
          QStringLiteral("a .json file maps to the JSON editor"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/notes.jsonc")).isEmpty(),
          QStringLiteral("JSONC is not claimed yet"));

    QTemporaryDir directory;
    const QString path = directory.path() + QStringLiteral("/data.json");
    const QByteArray content { "{\n"
                               "  \"name\": \"demo\",\n"
                               "  \"count\": 3,\n"
                               "  \"enabled\": true,\n"
                               "  \"nothing\": null,\n"
                               "  \"nested\": {\n"
                               "    \"items\": [1, 2]\n"
                               "  }\n"
                               "}\n" };
    check(writeFile(path, content), QStringLiteral("the JSON fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("json-editor-plugin-test"));
    window.setupUi();

    SuEditor* editor = service->openFile(&window, path);
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .json file creates an editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(QString::fromLatin1(editor->metaObject()->className()) == QStringLiteral("SuJsonEditor"),
          QStringLiteral("the JSON plugin produced SuJsonEditor"));
    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the JSON editor owns a syntax session"));

    auto* folding = textEditor->foldingController();
    check(folding != nullptr && folding->ranges().size() >= 2,
          QStringLiteral("objects and arrays produce fold ranges"));

    textEditor->document()->adjustSize();
    const SuEditorTheme theme = SuEditorTheme::fromPalette(QApplication::palette());
    check(colorAtText(textEditor->document(), QStringLiteral("\"name\"")) == theme.color(SuHighlightRole::Field),
          QStringLiteral("an object key is colored as a field"));
    check(colorAtText(textEditor->document(), QStringLiteral("\"demo\"")) == theme.color(SuHighlightRole::String),
          QStringLiteral("a string value is colored as a string"));
    check(colorAtText(textEditor->document(), QStringLiteral("3")) == theme.color(SuHighlightRole::Number),
          QStringLiteral("a number is colored as a number"));
    check(colorAtText(textEditor->document(), QStringLiteral("true")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("a boolean is colored as a builtin"));
    check(colorAtText(textEditor->document(), QStringLiteral("null")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("null is colored as a builtin"));

    QMenu* menu = textEditor->createContextMenu();
    bool hasCommentToggle = false;
    for (QAction* action : menu->actions())
    {
        QString label = action->text();
        label.remove(QLatin1Char('&'));
        if (label == QStringLiteral("Toggle Comment") || label == QStringLiteral("Toggle End-of-Line Comment") ||
            label == QStringLiteral("Add Block Comment") || label == QStringLiteral("Remove Block Comment"))
        {
            hasCommentToggle = true;
        }
    }
    delete menu;
    check(!hasCommentToggle, QStringLiteral("strict JSON offers no comment toggle actions"));

    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the JSON editor has a text viewer"));
    if (viewer)
    {
        const QString before = textEditor->text();
        QKeyEvent slash { QEvent::KeyPress, Qt::Key_Slash, Qt::ControlModifier, QStringLiteral("/") };
        QApplication::sendEvent(viewer->inputWidget(), &slash);
        check(textEditor->text() == before, QStringLiteral("Ctrl+/ does not add a comment to JSON"));
    }

    auto* provider = syntaxHighlightProviderForPath(path);
    check(provider != nullptr, QStringLiteral("a snapshot provider is available for JSON"));
    if (provider)
    {
        const SuTextHighlightSpans spans = provider->highlight(path, QString::fromUtf8(content));
        bool hasField = false;
        bool hasString = false;
        bool hasNumber = false;
        for (const SuTextHighlightSpan& span : spans)
        {
            hasField = hasField || span.role == SuHighlightRole::Field;
            hasString = hasString || span.role == SuHighlightRole::String;
            hasNumber = hasNumber || span.role == SuHighlightRole::Number;
        }
        check(hasField && hasString && hasNumber,
              QStringLiteral("JSON snapshot highlighting returns field, string and number roles"));
    }

    // Above the tree-sitter cap the JSON editor keeps a lexical viewport highlighter and the
    // shared indentation folding fallback.
    const QString largePath = directory.path() + QStringLiteral("/large.json");
    QByteArray largeContent { "{\n" };
    for (int index = 0; index < 6000; ++index)
    {
        largeContent += "  \"key";
        largeContent += QByteArray::number(index);
        largeContent += "\": \"value";
        largeContent += QByteArray::number(index);
        largeContent += "\",\n";
    }
    largeContent += "  \"lastKey\": \"lastValue\"\n}\n";
    check(writeFile(largePath, largeContent), QStringLiteral("the large JSON fixture is written"));
    window.show();
    window.resize(900, 700);
    QCoreApplication::processEvents();
    SuEditor* largeEditor = service->openFile(&window, largePath);
    auto* largeText = qobject_cast<SuTextEditor*>(largeEditor);
    check(largeText != nullptr, QStringLiteral("a large JSON file opens in SuJsonEditor"));
    if (largeText)
    {
        check(largeText->documentSyntax() && largeText->documentSyntax()->isSizeCapped() &&
                  !largeText->documentSyntax()->isAvailable(),
              QStringLiteral("the large JSON syntax session is size-capped"));
        check(largeText->foldingController() && largeText->foldingController()->isAvailable(),
              QStringLiteral("the large JSON file falls back to indentation folding"));
        largeText->document()->adjustSize();
        check(colorAtText(largeText->document(), QStringLiteral("\"key0\"")) == theme.color(SuHighlightRole::Field),
              QStringLiteral("the visible JSON key is colored by the lexical fallback"));
        check(colorAtText(largeText->document(), QStringLiteral("\"lastKey\"")) != theme.color(SuHighlightRole::Field),
              QStringLiteral("an offscreen JSON key stays unformatted on open"));
        auto* largeViewer = largeText->findChild<SuPlainTextViewer*>();
        if (largeViewer)
        {
            largeViewer->scrollToBottom();
            QCoreApplication::processEvents();
            QCoreApplication::processEvents();
            check(colorAtText(largeText->document(), QStringLiteral("\"lastKey\"")) ==
                      theme.color(SuHighlightRole::Field),
                  QStringLiteral("scrolling formats the newly visible JSON keys"));

            if (auto* editWidget = qobject_cast<QPlainTextEdit*>(largeViewer->inputWidget()))
            {
                editWidget->verticalScrollBar()->setValue(0);
            }
            QCoreApplication::processEvents();
            QCoreApplication::processEvents();
            QTextBlock keyBlock;
            for (QTextBlock block = largeText->document()->firstBlock(); block.isValid(); block = block.next())
            {
                if (block.text().contains(QStringLiteral("\"key0\"")))
                {
                    keyBlock = block;
                    break;
                }
            }
            if (keyBlock.isValid())
            {
                QTextCursor cursor { keyBlock };
                cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                cursor.insertText(QStringLiteral("  \"editedKey\": \"editedValue\","));
                QCoreApplication::processEvents();
                QCoreApplication::processEvents();
                check(colorAtText(largeText->document(), QStringLiteral("\"editedKey\"")) ==
                          theme.color(SuHighlightRole::Field),
                      QStringLiteral("editing a visible JSON key invalidates the viewport cache"));
            }
        }
    }

    return failures == 0 ? 0 : 1;
}
