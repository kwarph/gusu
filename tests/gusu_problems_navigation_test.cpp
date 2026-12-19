// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Problems -> editor navigation: the view creator opens the file at the problem's position
// through the editor service, without knowing any editor class.

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuProblemManager.h"
#include "SuServices.h"

#include <QApplication>
#include <QFile>
#include <QPlainTextEdit>
#include <QTextCursor>
#include <QTextStream>
#include <QTemporaryDir>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwViewCreator.h>
#include <QcwWindow.h>

#include <memory>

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
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-problems-navigation-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsproblemsview.so")),
          QStringLiteral("the Problems view plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));

    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the editor service starts"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is reachable"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString path = directory.path() + QStringLiteral("/target.cpp");
    check(writeFile(path, QByteArray { "line one\nline two\nline three\n" }),
          QStringLiteral("the target fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("problems-navigation-test"));
    window.setupUi();

    auto* creator = QcwPluginManager::instance()->getPluginT<QcwViewCreator>(QStringLiteral("gusu.SuProblemsView"));
    check(creator != nullptr, QStringLiteral("the Problems view creator is registered"));
    QcwView* problems = creator ? creator->create(&window, true, {}) : nullptr;
    check(problems != nullptr, QStringLiteral("the Problems view is created in the window"));

    const bool invoked = problems && QMetaObject::invokeMethod(problems, "problemActivated", Qt::DirectConnection,
                                                               Q_ARG(QString, path), Q_ARG(int, 2), Q_ARG(int, 3));
    check(invoked, QStringLiteral("the Problems view can activate a location"));

    SuEditor* editor = service->editorForFile(path);
    check(editor != nullptr, QStringLiteral("activation opens the target file"));
    check(editor && editor->filePath() == path, QStringLiteral("the editor shows the target file"));
    check(window.sharedFolder() && window.sharedFolder()->count() == 1,
          QStringLiteral("navigation creates exactly one tab"));

    auto* text = editor ? editor->findChild<QPlainTextEdit*>() : nullptr;
    check(text != nullptr, QStringLiteral("the editor has a text widget"));
    if (text)
    {
        const QTextCursor cursor = text->textCursor();
        check(cursor.blockNumber() == 1 && cursor.positionInBlock() == 2,
              QStringLiteral("the cursor is at the problem's line and column"));
    }

    delete problems;
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
