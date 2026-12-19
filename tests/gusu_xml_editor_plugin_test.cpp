// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The XML editor plugin: file-type claims, the SuXmlEditor view, folding, block comments and
// snapshot highlighting.

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuFoldingController.h"
#include "SuPlainTextViewer.h"
#include "SuServices.h"
#include "SuSyntaxHighlightProvider.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-xml-editor-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgseditorservice.so")),
          QStringLiteral("the editor service plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsxmleditor.so")),
          QStringLiteral("the XML plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the services start"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is registered"));
    if (!service)
    {
        return 1;
    }

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/config.xml")) == QStringLiteral("xml"),
          QStringLiteral("*.xml is claimed by suffix"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/schema.XSD")) == QStringLiteral("xml"),
          QStringLiteral("XML suffixes are case-insensitive"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/photo.svg")) != QStringLiteral("xml"),
          QStringLiteral("SVG stays out of the XML claim so the image viewer remains its editor"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/Info.plist")) == QStringLiteral("xml"),
          QStringLiteral("*.plist is claimed by the XML editor"));
    check(registry->editorForPath(QStringLiteral("/tmp/config.xml")) ==
              QString::fromLatin1(SuEditorViewTypes::XmlEditor),
          QStringLiteral("an XML file maps to the XML editor"));

    QTemporaryDir directory;
    const QString path = directory.path() + QStringLiteral("/config.xml");
    const QByteArray content { "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                               "<root enabled=\"true\">\n"
                               "  <!-- note\n"
                               "       second line\n"
                               "       third line -->\n"
                               "  <item id=\"one\">&amp;</item>\n"
                               "  <item id=\"two\">text</item>\n"
                               "</root>\n" };
    check(writeFile(path, content), QStringLiteral("the XML fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("xml-editor-plugin-test"));
    window.setupUi();

    SuEditor* editor = service->openFile(&window, path);
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .xml file creates an editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(QString::fromLatin1(editor->metaObject()->className()) == QStringLiteral("SuXmlEditor"),
          QStringLiteral("the XML plugin produced SuXmlEditor"));
    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the XML editor owns a syntax session"));
    check(textEditor->foldingController() && textEditor->foldingController()->ranges().size() >= 1,
          QStringLiteral("XML elements produce fold ranges"));
    check(textEditor->foldingController() && textEditor->foldingController()->hasCommentRanges(),
          QStringLiteral("a multi-line XML comment is a comment fold range"));

    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the XML editor has a text viewer"));
    if (viewer)
    {
        QTextCursor cursor { textEditor->document()->findBlockByNumber(5) };
        viewer->setTextCursor(cursor);
    }
    const QString beforeComment = textEditor->document()->toPlainText();
    if (viewer)
    {
        QKeyEvent addComment { QEvent::KeyPress, Qt::Key_Slash, Qt::ControlModifier | Qt::ShiftModifier,
                               QStringLiteral("/") };
        QApplication::sendEvent(viewer->inputWidget(), &addComment);
    }
    check(textEditor->document()->toPlainText().contains(QStringLiteral("<!--")) &&
              textEditor->document()->toPlainText().contains(QStringLiteral("-->")),
          QStringLiteral("the XML block comment action uses <!-- and -->"));
    if (viewer)
    {
        QKeyEvent removeComment { QEvent::KeyPress, Qt::Key_Backslash, Qt::ControlModifier | Qt::ShiftModifier,
                                  QStringLiteral("\\") };
        QApplication::sendEvent(viewer->inputWidget(), &removeComment);
    }
    check(textEditor->document()->toPlainText() == beforeComment,
          QStringLiteral("the XML block comment action toggles back cleanly"));

    auto* provider = syntaxHighlightProviderForPath(path);
    check(provider != nullptr, QStringLiteral("a snapshot provider is available for XML"));
    if (provider)
    {
        bool hasComment = false;
        bool hasType = false;
        bool hasProperty = false;
        bool hasString = false;
        bool hasConstant = false;
        for (const SuTextHighlightSpan& span : provider->highlight(path, QString::fromUtf8(content)))
        {
            hasComment = hasComment || span.role == SuHighlightRole::Comment;
            hasType = hasType || span.role == SuHighlightRole::Type;
            hasProperty = hasProperty || span.role == SuHighlightRole::Field;
            hasString = hasString || span.role == SuHighlightRole::String;
            hasConstant = hasConstant || span.role == SuHighlightRole::Builtin;
        }
        check(hasComment && hasType && hasProperty && hasString && hasConstant,
              QStringLiteral("XML snapshot highlighting returns comment, tag, attribute and entity roles"));
    }

    return failures == 0 ? 0 : 1;
}
