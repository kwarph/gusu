// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The CSS editor plugin: file-type claims, the SuCssEditor view, folding, block comments and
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-css-editor-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgseditorservice.so")),
          QStringLiteral("the editor service plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgscsseditor.so")),
          QStringLiteral("the CSS plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the services start"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is registered"));
    if (!service)
    {
        return 1;
    }

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/style.css")) == QStringLiteral("css"),
          QStringLiteral("*.css is claimed by suffix"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/style.SCSS")).isEmpty(),
          QStringLiteral("SCSS is not claimed by the CSS grammar"));
    check(registry->editorForPath(QStringLiteral("/tmp/style.css")) ==
              QString::fromLatin1(SuEditorViewTypes::CssEditor),
          QStringLiteral("a CSS file maps to the CSS editor"));

    QTemporaryDir directory;
    const QString path = directory.path() + QStringLiteral("/style.css");
    const QByteArray content { "/* note\n"
                               "   second line\n"
                               "   third line */\n"
                               ":root {\n"
                               "  color: red;\n"
                               "}\n"
                               ".card > a:hover {\n"
                               "  background: rgb(1, 2, 3);\n"
                               "  content: \"hi\";\n"
                               "}\n"
                               "@media (min-width: 600px) {\n"
                               "  .card { display: none; }\n"
                               "}\n" };
    check(writeFile(path, content), QStringLiteral("the CSS fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("css-editor-plugin-test"));
    window.setupUi();

    SuEditor* editor = service->openFile(&window, path);
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .css file creates an editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(QString::fromLatin1(editor->metaObject()->className()) == QStringLiteral("SuCssEditor"),
          QStringLiteral("the CSS plugin produced SuCssEditor"));
    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the CSS editor owns a syntax session"));
    check(textEditor->foldingController() && textEditor->foldingController()->ranges().size() >= 3,
          QStringLiteral("CSS blocks produce fold ranges"));
    check(textEditor->foldingController() && textEditor->foldingController()->hasCommentRanges(),
          QStringLiteral("a multi-line CSS comment is a comment fold range"));

    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the CSS editor has a text viewer"));
    const QString beforeComment = textEditor->document()->toPlainText();
    if (viewer)
    {
        QTextCursor cursor { textEditor->document()->findBlockByNumber(4) };
        viewer->setTextCursor(cursor);
        QKeyEvent addComment { QEvent::KeyPress, Qt::Key_Slash, Qt::ControlModifier | Qt::ShiftModifier,
                               QStringLiteral("/") };
        QApplication::sendEvent(viewer->inputWidget(), &addComment);
        check(textEditor->document()->toPlainText().contains(QStringLiteral("/*")) &&
                  textEditor->document()->toPlainText().contains(QStringLiteral("*/")),
              QStringLiteral("the CSS block comment action uses /* and */"));
        QKeyEvent removeComment { QEvent::KeyPress, Qt::Key_Backslash, Qt::ControlModifier | Qt::ShiftModifier,
                                  QStringLiteral("\\") };
        QApplication::sendEvent(viewer->inputWidget(), &removeComment);
        check(textEditor->document()->toPlainText() == beforeComment,
              QStringLiteral("the CSS block comment action toggles back cleanly"));
    }

    auto* provider = syntaxHighlightProviderForPath(path);
    check(provider != nullptr, QStringLiteral("a snapshot provider is available for CSS"));
    if (provider)
    {
        bool hasComment = false;
        bool hasKeyword = false;
        bool hasField = false;
        bool hasString = false;
        bool hasNumber = false;
        bool hasFunction = false;
        for (const SuTextHighlightSpan& span : provider->highlight(path, QString::fromUtf8(content)))
        {
            hasComment = hasComment || span.role == SuHighlightRole::Comment;
            hasKeyword = hasKeyword || span.role == SuHighlightRole::Keyword;
            hasField = hasField || span.role == SuHighlightRole::Field;
            hasString = hasString || span.role == SuHighlightRole::String;
            hasNumber = hasNumber || span.role == SuHighlightRole::Number;
            hasFunction = hasFunction || span.role == SuHighlightRole::Function;
        }
        check(hasComment && hasKeyword && hasField && hasString && hasNumber && hasFunction,
              QStringLiteral(
                  "CSS snapshot highlighting returns comment, keyword, property, string, number and function roles"));
    }

    return failures == 0 ? 0 : 1;
}
