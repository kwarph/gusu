// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Python IDE profile: its window opens the Python perspective/project view and a .py file
// opens in the Python editor.

#include "SuEditorService.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectManager.h"
#include "SuProjectView.h"
#include "SuPythonPerspectiveTypes.h"
#include "SuPythonViewTypes.h"
#include "SuPythonWindowTypes.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuTypeHierarchyTypes.h"
#include "SuWindow.h"
#include "SuWindowCreator.h"
#include "SuWorkspacePaths.h"
#include "TestPluginPaths.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwViewCreator.h>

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

bool load(const QString& fileName)
{
    return loadGusuTestPlugin(fileName);
}

bool writeFile(const QString& path, const QByteArray& content)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(content) == content.size();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-python-window-test"));
    QApplication::setApplicationDisplayName(QStringLiteral("Gusu Python IDE"));

    const QString workspaceName = QStringLiteral("python-window-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("the workspace is created: %1").arg(error));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager opens the workspace: %1").arg(error));

    check(load(QStringLiteral("gsgenericeditor")), QStringLiteral("the generic editor loads"));
    check(load(QStringLiteral("gseditorservice")), QStringLiteral("the editor service loads"));
    check(load(QStringLiteral("gspythoneditor")), QStringLiteral("the Python editor loads"));
    check(load(QStringLiteral("gspythonproject")), QStringLiteral("the Python project creator loads"));
    check(load(QStringLiteral("gspythonbuild")), QStringLiteral("the Python build system loads"));
    check(load(QStringLiteral("gspythontoolchain")), QStringLiteral("the Python toolchain loads"));
    check(load(QStringLiteral("gsoutline")), QStringLiteral("the Outline view loads"));
    check(load(QStringLiteral("gstypehierarchyview")), QStringLiteral("the Type Hierarchy view loads"));
    check(load(QStringLiteral("gsproblemsview")), QStringLiteral("the Problems view loads"));
    check(load(QStringLiteral("gssearchresultsview")), QStringLiteral("the Search Results view loads"));
    check(load(QStringLiteral("gsvcschangesview")), QStringLiteral("the Changes view loads"));
    check(load(QStringLiteral("gsvcshistoryview")), QStringLiteral("the History view loads"));
    check(load(QStringLiteral("gsbuildconsole")), QStringLiteral("the Build console loads"));
    check(load(QStringLiteral("gsbuildservice")), QStringLiteral("the build service loads"));
    check(load(QStringLiteral("gsrunconsole")), QStringLiteral("the Run console loads"));
    check(load(QStringLiteral("gsexecutablesview")), QStringLiteral("the Executables view loads"));
    check(load(QStringLiteral("gspythonperspective")), QStringLiteral("the Python perspective loads"));
    check(load(QStringLiteral("gspythonprojectview")), QStringLiteral("the Python project view loads"));
    check(load(QStringLiteral("gspythonwindow")), QStringLiteral("the Python window loads"));
    check(SuServices::startEager(&error), QStringLiteral("services start: %1").arg(error));

    auto* windowCreator =
        QcwPluginManager::instance()->getPluginT<SuWindowCreator>(QStringLiteral("gusu.SuPythonWindow"));
    check(windowCreator != nullptr, QStringLiteral("the gusu.SuPythonWindow creator is registered"));
    if (!windowCreator)
    {
        return 1;
    }
    std::unique_ptr<SuWindow> window { windowCreator->create() };
    check(window != nullptr, QStringLiteral("the Python window is created"));
    if (!window)
    {
        return 1;
    }
    window->setId(QStringLiteral("python-window-test"));
    window->setupUi();
    check(window->windowTitle() == QStringLiteral("Gusu Python IDE"),
          QStringLiteral("without a project the title is the application display name"));
    check(window->viewOfType(QString::fromLatin1(SuPythonViewTypes::ProjectView)) != nullptr,
          QStringLiteral("the Python perspective installs the Python project view"));
    check(window->viewOfType(QString(SuTypeHierarchyTypes::View)) != nullptr,
          QStringLiteral("the Python perspective installs the Type Hierarchy view"));

    SuProjectCreator* projectCreator = nullptr;
    for (QcwPlugin* plugin : QcwPluginManager::instance()->getPluginsByCategory(QStringLiteral("Project")))
    {
        auto* candidate = qobject_cast<SuProjectCreator*>(plugin);
        if (candidate && candidate->buildSystemId() == QStringLiteral("python"))
        {
            projectCreator = candidate;
            break;
        }
    }
    QTemporaryDir directory;
    check(projectCreator != nullptr, QStringLiteral("the Python project creator is available"));
    if (projectCreator)
    {
        SuProject* project =
            projectCreator->create(QStringLiteral("pyapp"), directory.path() + QStringLiteral("/pyapp"), &error);
        check(project != nullptr, QStringLiteral("the Python project is created: %1").arg(error));
        if (project)
        {
            check(SuProjectManager::instance()->add(project).first, QStringLiteral("the project is added"));
            SuProjectManager::instance()->open(QStringLiteral("pyapp"));
            QCoreApplication::processEvents();
            check(window->windowTitle() == QStringLiteral("pyapp - Gusu Python IDE"),
                  QStringLiteral("the title names the current project"));
        }
    }

    const QString source = directory.path() + QStringLiteral("/src/main.py");
    check(writeFile(source, "def main():\n    print('hi')\n"), QStringLiteral("the Python fixture is written"));
    auto* service = SuServices::get<SuEditorService>();
    auto* editor = service ? service->openFile(window.get(), source) : nullptr;
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .py file creates an editor"));
    if (textEditor)
    {
        check(QString::fromLatin1(textEditor->metaObject()->className()) == QStringLiteral("SuPythonEditor"),
              QStringLiteral("the .py file opens in SuPythonEditor"));
    }

    return failures == 0 ? 0 : 1;
}
