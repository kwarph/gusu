// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The shell editor plugin: file-type claims, shebang detection, the SuShellEditor view, folding,
// `#` comments and snapshot highlighting.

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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-shell-editor-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgseditorservice.so")),
          QStringLiteral("the editor service plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsshelleditor.so")),
          QStringLiteral("the shell plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the services start"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is registered"));
    if (!service)
    {
        return 1;
    }

    QTemporaryDir directory;
    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(directory.path() + QStringLiteral("/deploy.sh")) == QStringLiteral("shell"),
          QStringLiteral("*.sh is claimed by suffix"));
    check(registry->fileTypeForPath(directory.path() + QStringLiteral("/deploy.BASH")) == QStringLiteral("shell"),
          QStringLiteral("shell suffixes are case-insensitive"));
    check(registry->fileTypeForPath(directory.path() + QStringLiteral("/config.fish")).isEmpty(),
          QStringLiteral("Fish is not claimed by the Bash grammar"));
    check(registry->fileTypeForPath(directory.path() + QStringLiteral("/.bashrc")) == QStringLiteral("shell"),
          QStringLiteral(".bashrc is claimed by exact name"));
    check(registry->editorForPath(directory.path() + QStringLiteral("/deploy.sh")) ==
              QString::fromLatin1(SuEditorViewTypes::ShellEditor),
          QStringLiteral("a shell file maps to the shell editor"));

    const QString extensionlessPath = directory.path() + QStringLiteral("/run");
    check(writeFile(extensionlessPath, QByteArray { "#!/usr/bin/env bash\necho hi\n" }),
          QStringLiteral("the extensionless shell fixture is written"));
    check(registry->fileTypeForPath(extensionlessPath) == QStringLiteral("shell"),
          QStringLiteral("a shell shebang claims an extensionless script"));
    const QString dashPath = directory.path() + QStringLiteral("/dash-script");
    check(writeFile(dashPath, QByteArray { "#!/bin/dash\necho hi\n" }), QStringLiteral("the Dash fixture is written"));
    check(registry->fileTypeForPath(dashPath) == QStringLiteral("shell"),
          QStringLiteral("a /bin/dash shebang claims an extensionless script"));
    const QString envOptionPath = directory.path() + QStringLiteral("/env-option");
    check(writeFile(envOptionPath, QByteArray { "#!/usr/bin/env -u FOO bash\necho hi\n" }),
          QStringLiteral("the env-option fixture is written"));
    check(registry->fileTypeForPath(envOptionPath) == QStringLiteral("shell"),
          QStringLiteral("an env option before bash still claims the extensionless script"));
    const QString pythonPath = directory.path() + QStringLiteral("/tool");
    check(writeFile(pythonPath, QByteArray { "#!/usr/bin/env python3\nprint('hi')\n" }),
          QStringLiteral("the extensionless Python fixture is written"));
    check(registry->fileTypeForPath(pythonPath).isEmpty(), QStringLiteral("a Python shebang is not claimed as shell"));

    const QString path = directory.path() + QStringLiteral("/deploy.sh");
    const QByteArray content { "#!/usr/bin/env bash\n"
                               "# note one\n"
                               "# note two\n"
                               "# note three\n"
                               "name=\"demo\"\n"
                               "count=3\n"
                               "greet() {\n"
                               "  echo \"hello $name\"\n"
                               "}\n"
                               "if [ \"$count\" -gt 1 ]; then\n"
                               "  greet\n"
                               "fi\n" };
    check(writeFile(path, content), QStringLiteral("the shell fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("shell-editor-plugin-test"));
    window.setupUi();

    SuEditor* editor = service->openFile(&window, path);
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .sh file creates an editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(QString::fromLatin1(editor->metaObject()->className()) == QStringLiteral("SuShellEditor"),
          QStringLiteral("the shell plugin produced SuShellEditor"));
    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the shell editor owns a syntax session"));
    check(textEditor->foldingController() && textEditor->foldingController()->ranges().size() >= 2,
          QStringLiteral("shell functions and conditionals produce fold ranges"));
    check(textEditor->foldingController() && textEditor->foldingController()->hasCommentRanges(),
          QStringLiteral("consecutive shell comments form a comment fold range"));

    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the shell editor has a text viewer"));
    const QString original = textEditor->document()->findBlockByNumber(4).text();
    if (viewer)
    {
        QTextCursor cursor { textEditor->document()->findBlockByNumber(4) };
        viewer->setTextCursor(cursor);
        QKeyEvent comment { QEvent::KeyPress, Qt::Key_Slash, Qt::ControlModifier, QStringLiteral("/") };
        QApplication::sendEvent(viewer->inputWidget(), &comment);
        check(textEditor->document()->findBlockByNumber(4).text() == QStringLiteral("# ") + original,
              QStringLiteral("Ctrl+/ comments a shell line with #"));
        QApplication::sendEvent(viewer->inputWidget(), &comment);
        check(textEditor->document()->findBlockByNumber(4).text() == original,
              QStringLiteral("Ctrl+/ toggles the shell comment back"));
    }

    auto* provider = syntaxHighlightProviderForPath(path);
    check(provider != nullptr, QStringLiteral("a snapshot provider is available for shell"));
    if (provider)
    {
        bool hasComment = false;
        bool hasKeyword = false;
        bool hasString = false;
        bool hasFunction = false;
        bool hasVariable = false;
        for (const SuTextHighlightSpan& span : provider->highlight(path, QString::fromUtf8(content)))
        {
            hasComment = hasComment || span.role == SuHighlightRole::Comment;
            hasKeyword = hasKeyword || span.role == SuHighlightRole::Keyword;
            hasString = hasString || span.role == SuHighlightRole::String;
            hasFunction = hasFunction || span.role == SuHighlightRole::Function;
            hasVariable = hasVariable || span.role == SuHighlightRole::Variable;
        }
        check(hasComment && hasKeyword && hasString && hasFunction && hasVariable,
              QStringLiteral(
                  "shell snapshot highlighting returns comment, keyword, string, function and variable roles"));
    }

    return failures == 0 ? 0 : 1;
}
