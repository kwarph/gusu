// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The YAML editor plugin: file-type claims, the SuYamlEditor view, highlighting, folding,
// `#` comment toggling and the snapshot provider.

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

#include <QApplication>
#include <QColor>
#include <QFile>
#include <QKeyEvent>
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-yaml-editor-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgseditorservice.so")),
          QStringLiteral("the editor service plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsyamleditor.so")),
          QStringLiteral("the YAML plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the services start"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is registered"));
    if (!service)
    {
        return 1;
    }

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/config.yaml")) == QStringLiteral("yaml"),
          QStringLiteral("*.yaml is claimed by suffix"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/deploy.yml")) == QStringLiteral("yaml"),
          QStringLiteral("*.yml is claimed by suffix"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/config.YML")) == QStringLiteral("yaml"),
          QStringLiteral("the YAML suffix is case-insensitive"));
    check(registry->editorForPath(QStringLiteral("/tmp/config.yaml")) ==
              QString::fromLatin1(SuEditorViewTypes::YamlEditor),
          QStringLiteral("a .yaml file maps to the YAML editor"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/notes.yaml.txt")).isEmpty(),
          QStringLiteral("a .yaml.txt file is not claimed"));

    QTemporaryDir directory;
    const QString path = directory.path() + QStringLiteral("/config.yaml");
    const QByteArray content { "name: demo\n"
                               "enabled: true\n"
                               "count: 3\n"
                               "nested:\n"
                               "  - one\n"
                               "  - two\n"
                               "items:\n"
                               "  - name: inner\n"
                               "    value: \"quoted\"\n"
                               "# note\n"
                               "description: |\n"
                               "  block line\n" };
    check(writeFile(path, content), QStringLiteral("the YAML fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("yaml-editor-plugin-test"));
    window.setupUi();

    SuEditor* editor = service->openFile(&window, path);
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .yaml file creates an editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(QString::fromLatin1(editor->metaObject()->className()) == QStringLiteral("SuYamlEditor"),
          QStringLiteral("the YAML plugin produced SuYamlEditor"));
    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the YAML editor owns a syntax session"));

    auto* folding = textEditor->foldingController();
    check(folding != nullptr && folding->ranges().size() >= 2,
          QStringLiteral("mappings and sequences produce fold ranges"));
    const SuFoldRange* nestedMapping = folding ? folding->rangeStartingAt(3) : nullptr;
    check(nestedMapping != nullptr && nestedMapping->endBlock == 5 && !nestedMapping->keepLastLine,
          QStringLiteral("a mapping key starts the fold and hides its whole nested body"));
    const SuFoldRange* itemsMapping = folding ? folding->rangeStartingAt(6) : nullptr;
    check(itemsMapping != nullptr && itemsMapping->endBlock == 9 && !itemsMapping->keepLastLine,
          QStringLiteral("a sequence-valued key starts the fold at the key line"));
    const SuFoldRange* sequenceItem = folding ? folding->rangeStartingAt(7) : nullptr;
    check(sequenceItem != nullptr && sequenceItem->endBlock == 9 && sequenceItem->keepLastLine == false,
          QStringLiteral("a sequence item mapping folds from its dash line"));
    check(folding && folding->rangeStartingAt(4) == nullptr,
          QStringLiteral("a single-line sequence item is not foldable"));
    const SuFoldRange* blockScalar = folding ? folding->rangeStartingAt(10) : nullptr;
    check(blockScalar != nullptr && blockScalar->endBlock == 11 && !blockScalar->keepLastLine,
          QStringLiteral("a block scalar folds from its key line through the last body line"));
    if (folding)
    {
        // The `- name: inner` line is both a sequence item and a mapping pair. Folding and
        // expanding that one marker must not leave the other range hidden.
        folding->foldAll();
        check(!textEditor->document()->findBlockByNumber(8).isVisible(),
              QStringLiteral("folding the sequence item hides its mapping body"));
        folding->toggleAt(6);
        folding->toggleAt(7);
        check(textEditor->document()->findBlockByNumber(7).isVisible() &&
                  textEditor->document()->findBlockByNumber(8).isVisible(),
              QStringLiteral("expanding the sequence item shows the whole mapping body"));
    }

    textEditor->document()->adjustSize();
    const SuEditorTheme theme = SuEditorTheme::fromPalette(QApplication::palette());
    check(colorAtText(textEditor->document(), QStringLiteral("name")) == theme.color(SuHighlightRole::Field),
          QStringLiteral("a mapping key is colored as a field"));
    check(colorAtText(textEditor->document(), QStringLiteral("demo")) == theme.color(SuHighlightRole::String),
          QStringLiteral("a string scalar is colored as a string"));
    check(colorAtText(textEditor->document(), QStringLiteral("3")) == theme.color(SuHighlightRole::Number),
          QStringLiteral("an integer scalar is colored as a number"));
    check(colorAtText(textEditor->document(), QStringLiteral("true")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("a boolean scalar is colored as a builtin"));
    check(colorAtText(textEditor->document(), QStringLiteral("# note")) == theme.color(SuHighlightRole::Comment),
          QStringLiteral("a # comment is colored as a comment"));
    check(!colorAtText(textEditor->document(), QStringLiteral("block line")).isValid(),
          QStringLiteral("a block scalar body is left unformatted"));

    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the YAML editor has a text viewer"));
    if (viewer)
    {
        QTextCursor cursor { textEditor->document() };
        cursor.setPosition(0);
        viewer->setTextCursor(cursor);
        const QString original = viewer->document()->firstBlock().text();
        const auto toggleComment = [viewer]()
        {
            QKeyEvent event { QEvent::KeyPress, Qt::Key_Slash, Qt::ControlModifier, QStringLiteral("/") };
            QApplication::sendEvent(viewer->inputWidget(), &event);
        };
        toggleComment();
        check(viewer->document()->firstBlock().text() == QStringLiteral("# ") + original,
              QStringLiteral("Ctrl+/ comments a YAML line with #"));
        toggleComment();
        check(viewer->document()->firstBlock().text() == original,
              QStringLiteral("Ctrl+/ toggles the YAML comment back"));
    }

    auto* provider = syntaxHighlightProviderForPath(path);
    check(provider != nullptr, QStringLiteral("a snapshot provider is available for YAML"));
    if (provider)
    {
        const SuTextHighlightSpans spans = provider->highlight(path, QString::fromUtf8(content));
        bool hasField = false;
        bool hasString = false;
        bool hasNumber = false;
        bool hasComment = false;
        for (const SuTextHighlightSpan& span : spans)
        {
            hasField = hasField || span.role == SuHighlightRole::Field;
            hasString = hasString || span.role == SuHighlightRole::String;
            hasNumber = hasNumber || span.role == SuHighlightRole::Number;
            hasComment = hasComment || span.role == SuHighlightRole::Comment;
        }
        check(hasField && hasString && hasNumber && hasComment,
              QStringLiteral("YAML snapshot highlighting returns field, string, number and comment roles"));
    }

    // Above the tree-sitter cap the YAML editor keeps a lexical viewport highlighter and the
    // shared indentation folding fallback.
    const QString largePath = directory.path() + QStringLiteral("/large.yaml");
    QByteArray largeContent { "name: demo\n"
                              "enabled: true\n"
                              "count: 987654\n"
                              "# note\n"
                              "description: |\n"
                              "  first line\n"
                              "  second line\n"
                              "items:\n" };
    for (int index = 0; index < 7000; ++index)
    {
        largeContent += "  key";
        largeContent += QByteArray::number(index);
        largeContent += ": value";
        largeContent += QByteArray::number(index);
        largeContent += "\n";
    }
    largeContent += "lastKey: lastValue\n";
    check(writeFile(largePath, largeContent), QStringLiteral("the large YAML fixture is written"));
    window.show();
    window.resize(900, 700);
    QCoreApplication::processEvents();
    SuEditor* largeEditor = service->openFile(&window, largePath);
    auto* largeText = qobject_cast<SuTextEditor*>(largeEditor);
    check(largeText != nullptr, QStringLiteral("a large YAML file opens in SuYamlEditor"));
    if (largeText)
    {
        check(largeText->documentSyntax() && largeText->documentSyntax()->isSizeCapped() &&
                  !largeText->documentSyntax()->isAvailable(),
              QStringLiteral("the large YAML syntax session is size-capped"));
        check(largeText->foldingController() && largeText->foldingController()->isAvailable(),
              QStringLiteral("the large YAML file falls back to indentation folding"));
        largeText->document()->adjustSize();
        check(colorAtText(largeText->document(), QStringLiteral("name")) == theme.color(SuHighlightRole::Field),
              QStringLiteral("the visible YAML key is colored by the lexical fallback"));
        check(colorAtText(largeText->document(), QStringLiteral("demo")) == theme.color(SuHighlightRole::String),
              QStringLiteral("the visible YAML string is colored by the lexical fallback"));
        check(colorAtText(largeText->document(), QStringLiteral("true")) == theme.color(SuHighlightRole::Builtin),
              QStringLiteral("the visible YAML boolean is colored by the lexical fallback"));
        check(colorAtText(largeText->document(), QStringLiteral("987654")) == theme.color(SuHighlightRole::Number),
              QStringLiteral("the visible YAML number is colored by the lexical fallback"));
        check(colorAtText(largeText->document(), QStringLiteral("# note")) == theme.color(SuHighlightRole::Comment),
              QStringLiteral("the visible YAML comment is colored by the lexical fallback"));
        check(!colorAtText(largeText->document(), QStringLiteral("first line")).isValid(),
              QStringLiteral("a YAML block scalar continuation is left unformatted"));
        check(colorAtText(largeText->document(), QStringLiteral("lastKey")) != theme.color(SuHighlightRole::Field),
              QStringLiteral("an offscreen YAML key stays unformatted on open"));
        auto* largeViewer = largeText->findChild<SuPlainTextViewer*>();
        if (largeViewer)
        {
            largeViewer->scrollToBottom();
            QCoreApplication::processEvents();
            QCoreApplication::processEvents();
            check(colorAtText(largeText->document(), QStringLiteral("lastKey")) == theme.color(SuHighlightRole::Field),
                  QStringLiteral("scrolling formats the newly visible YAML keys"));

            QTextBlock descriptionBlock;
            for (QTextBlock block = largeText->document()->firstBlock(); block.isValid(); block = block.next())
            {
                if (block.text() == QStringLiteral("description: |"))
                {
                    descriptionBlock = block;
                    break;
                }
            }
            if (descriptionBlock.isValid())
            {
                QTextCursor edit { descriptionBlock };
                edit.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                edit.insertText(QStringLiteral("description: value"));
                if (auto* editWidget = qobject_cast<QPlainTextEdit*>(largeViewer->inputWidget()))
                {
                    editWidget->verticalScrollBar()->setValue(0);
                }
                QCoreApplication::processEvents();
                QCoreApplication::processEvents();
                check(colorAtText(largeText->document(), QStringLiteral("first line")) ==
                          theme.color(SuHighlightRole::String),
                      QStringLiteral("editing the block scalar header invalidates the classification"));

                QTextCursor restore { descriptionBlock };
                restore.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                restore.insertText(QStringLiteral("description: |"));
                QCoreApplication::processEvents();
                QCoreApplication::processEvents();
                check(!colorAtText(largeText->document(), QStringLiteral("first line")).isValid(),
                      QStringLiteral("restoring the header makes the body plain again"));
            }
        }
    }

    return failures == 0 ? 0 : 1;
}
