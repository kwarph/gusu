// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Python IDE profile: its window opens the Python perspective/project view and a .py file
// opens in the Python editor.

#include "SuBuildActionIds.h"
#include "SuConsoleTypes.h"
#include "SuEditorService.h"
#include "SuIdeWindowActionIds.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectFilters.h"
#include "SuProjectManager.h"
#include "SuProjectProxyModel.h"
#include "SuProjectView.h"
#include "SuPythonPerspectiveTypes.h"
#include "SuPythonRunConfiguration.h"
#include "SuPythonViewTypes.h"
#include "SuPythonWindowTypes.h"
#include "SuServices.h"
#include "SuRunActionIds.h"
#include "SuRunViewTypes.h"
#include "SuTextEditor.h"
#include "SuTypeHierarchyTypes.h"
#include "SuWindow.h"
#include "SuWindowCreator.h"
#include "SuWorkspacePaths.h"
#include "TestPluginPaths.h"

#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QPoint>
#include <QTemporaryDir>
#include <QTextStream>
#include <QToolBar>
#include <QTreeWidget>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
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
    check(load(QStringLiteral("gspythonrun")), QStringLiteral("the Python run-configurations view loads"));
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
    check(window->menu(QString(SuIdeWindowActionIds::BuildMenu)) == nullptr,
          QStringLiteral("the Python window has no Build menu"));
    check(window->commandAction(QString(SuBuildActionIds::Build)) == nullptr,
          QStringLiteral("the Python window registers no Build command"));
    check(window->viewOfType(QString(SuRunViewTypes::Executables)) == nullptr,
          QStringLiteral("the Python perspective does not install Executables"));
    check(window->viewOfType(QString(SuPythonViewTypes::RunConfigurations)) != nullptr,
          QStringLiteral("the Python perspective installs the Run Configurations view"));
    check(window->viewOfType(QString(SuConsoleTypes::BuildConsole)) == nullptr,
          QStringLiteral("the Python perspective does not install the Build console"));
    QAction* runAction = window->commandAction(QString(SuRunActionIds::Run));
    check(runAction && runAction->text().contains(QStringLiteral("Run Current")) &&
              runAction->text().contains(QStringLiteral("File")),
          QStringLiteral("the Python Run command names the current file"));
    check(window->commandAction(QString(SuRunActionIds::DebugCurrentFile)) != nullptr,
          QStringLiteral("the Python window registers Debug Current File"));
    check(window->commandAction(QString(SuRunActionIds::RunConfigurations)) != nullptr,
          QStringLiteral("the Python window registers Run Configurations"));

    auto* mainToolBar = window->findChild<QToolBar*>(QStringLiteral("mainToolBar"));
    auto* selector = window->findChild<QComboBox*>(QStringLiteral("pythonInterpreterSelector"));
    check(mainToolBar && selector && mainToolBar->isAncestorOf(selector),
          QStringLiteral("the interpreter selector lives on the main toolbar"));
    check(selector && !selector->isEnabled(),
          QStringLiteral("the interpreter selector is disabled without an active project"));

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

            check(selector != nullptr && selector->isEnabled() && selector->count() > 0,
                  QStringLiteral("the main toolbar exposes the project interpreter selector"));

            auto* projectView =
                qobject_cast<SuProjectView*>(window->viewOfType(QString(SuPythonViewTypes::ProjectView)));
            auto* proxy = projectView ? projectView->findChild<SuProjectProxyModel*>() : nullptr;
            SuProjectFilterState* filters = proxy ? proxy->filterState() : nullptr;
            check(filters && filters->isEnabled(QStringLiteral("pythonCaches")),
                  QStringLiteral("the Python project view enables the Python cache filter by default"));
            check(filters &&
                      filters->matchesPath(QStringLiteral("pkg/__pycache__"), QStringLiteral("__pycache__"), false) &&
                      filters->matchesPath(QStringLiteral("pkg/main.pyc"), QStringLiteral("main.pyc"), true) &&
                      filters->matchesPath(QStringLiteral(".venv"), QStringLiteral(".venv"), false),
                  QStringLiteral("Python bytecode caches and virtual environments are hidden"));

            SuPythonRunConfiguration savedRun;
            savedRun.name = QStringLiteral("Menu run");
            savedRun.scriptPath = project->location() + QStringLiteral("/main.py");
            check(SuPythonRunConfigurationStore::put(project, &savedRun),
                  QStringLiteral("a saved run configuration is stored in the project"));
            if (QMenu* runMenu = window->menu(QString(SuIdeWindowActionIds::RunMenu)))
            {
                runMenu->popup(QPoint(0, 0));
                QCoreApplication::processEvents();
                bool listed = false;
                for (QAction* action : runMenu->actions())
                {
                    listed = listed || action->text().contains(QStringLiteral("Menu run"));
                }
                check(listed, QStringLiteral("the Run menu lists the saved configuration"));
                runMenu->hide();
            }

            auto* runViewCreator =
                QcwPluginManager::instance()->getPluginT<QcwViewCreator>(QString(SuPythonViewTypes::RunConfigurations));
            std::unique_ptr<QcwView> runView { runViewCreator ? runViewCreator->create(nullptr, true) : nullptr };
            check(runView != nullptr, QStringLiteral("the Run Configurations view can be created"));
            if (runView)
            {
                runView->show();
                QCoreApplication::processEvents();
                auto* tree = runView->findChild<QTreeWidget*>(QStringLiteral("pythonRunConfigurationsTree"));
                auto* toolBar = runView->findChild<QToolBar*>(QStringLiteral("pythonRunConfigurationsToolBar"));
                check(tree && tree->topLevelItemCount() == 1 &&
                          tree->topLevelItem(0)->text(0) == QStringLiteral("Menu run"),
                      QStringLiteral("the Run Configurations view lists the active project's configurations"));
                check(toolBar && toolBar->actions().size() >= 7,
                      QStringLiteral("the Run Configurations view offers its run, debug and edit actions"));
            }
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
        auto* runToolBar = textEditor->findChild<QToolBar*>(QStringLiteral("pythonEditorRunToolBar"));
        check(runToolBar && runToolBar->actions().size() == 2,
              QStringLiteral("the Python editor offers Run and Debug Current File"));
    }

    return failures == 0 ? 0 : 1;
}
