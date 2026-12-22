// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Rust IDE profile: a Rust window opens its own perspective and project view, and a .rs
// file opens in the Rust editor.

#include "SuEditorService.h"
#include "SuBuildActionIds.h"
#include "SuEditorActionIds.h"
#include "SuBuildService.h"
#include "SuBuildTypes.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuProjectView.h"
#include "SuRustPerspectiveTypes.h"
#include "SuRustViewTypes.h"
#include "SuRustWindowTypes.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuTypeHierarchyTypes.h"
#include "SuWindow.h"
#include "SuWindowActionIds.h"
#include "SuIdeWindowActionIds.h"
#include "SuWindowCreator.h"
#include "SuWorkspacePaths.h"
#include "FakeBuildSystem.h"
#include "TestPluginPaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QAbstractItemModel>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QMenu>
#include <QTranslator>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QTreeView>
#include <QMimeData>
#include <QPoint>
#include <QPointF>
#include <QUrl>
#include <QItemSelectionModel>
#include <QAction>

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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-window-test"));
    QApplication::setApplicationDisplayName(QStringLiteral("Gusu Rust IDE"));

    const QString workspaceName =
        QStringLiteral("rust-window-title-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("the title workspace is created: %1").arg(error));
    TestProjectCreator projectCreator;
    check(QcwPluginManager::instance()->registerPlugin(&projectCreator),
          QStringLiteral("the title project creator is registered"));
    FakeBuildSystem buildSystem;
    check(QcwPluginManager::instance()->registerPlugin(&buildSystem),
          QStringLiteral("the test build system is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager opens the title workspace: %1").arg(error));

    check(load(QStringLiteral("libgsgenericeditor.so")), QStringLiteral("the generic editor loads"));
    check(load(QStringLiteral("libgseditorservice.so")), QStringLiteral("the editor service loads"));
    check(load(QStringLiteral("libgsrusteditor.so")), QStringLiteral("the Rust editor loads"));
    check(load(QStringLiteral("libgsoutline.so")), QStringLiteral("the Outline view loads"));
    check(load(QStringLiteral("libgstypehierarchyview.so")), QStringLiteral("the Type Hierarchy view loads"));
    check(load(QStringLiteral("libgsproblemsview.so")), QStringLiteral("the Problems view loads"));
    check(load(QStringLiteral("libgssearchresultsview.so")), QStringLiteral("the Search Results view loads"));
    check(load(QStringLiteral("libgsvcschangesview.so")), QStringLiteral("the Changes view loads"));
    check(load(QStringLiteral("libgsvcshistoryview.so")), QStringLiteral("the History view loads"));
    check(load(QStringLiteral("libgsbuildconsole.so")), QStringLiteral("the Build console loads"));
    check(load(QStringLiteral("libgsbuildservice.so")), QStringLiteral("the build service loads"));
    check(load(QStringLiteral("libgsrunconsole.so")), QStringLiteral("the Run console loads"));
    check(load(QStringLiteral("libgsexecutablesview.so")), QStringLiteral("the Executables view loads"));
    check(load(QStringLiteral("libgsrustperspective.so")), QStringLiteral("the Rust perspective loads"));
    check(load(QStringLiteral("libgsrustprojectview.so")), QStringLiteral("the Rust project view loads"));
    check(load(QStringLiteral("libgsrustwindow.so")), QStringLiteral("the Rust window loads"));

    check(SuServices::startEager(&error), QStringLiteral("services start: %1").arg(error));

    auto* creator = QcwPluginManager::instance()->getPluginT<SuWindowCreator>(QStringLiteral("gusu.SuRustWindow"));
    check(creator != nullptr, QStringLiteral("the gusu.SuRustWindow creator is registered"));
    if (!creator)
    {
        return 1;
    }

    std::unique_ptr<SuWindow> window { creator->create() };
    check(window != nullptr, QStringLiteral("the Rust window is created"));
    if (!window)
    {
        return 1;
    }

    window->setId(QStringLiteral("rust-window-test"));
    window->setupUi();
    check(window->windowTitle() == QStringLiteral("Gusu Rust IDE"),
          QStringLiteral("without a project or editor the title is the application display name"));
    check(window->viewOfType(QString::fromLatin1(SuRustViewTypes::ProjectView)) != nullptr,
          QStringLiteral("the Rust perspective installs the Rust project view"));
    check(window->viewOfType(QString(SuTypeHierarchyTypes::View)) != nullptr,
          QStringLiteral("the Rust perspective installs the Type Hierarchy view"));

    QTemporaryDir directory;
    QTemporaryDir projectDirectory;
    SuProject* project = projectCreator.create(QStringLiteral("gusu"),
                                               projectDirectory.path() + QStringLiteral("/gusu"), &error);
    check(project != nullptr, QStringLiteral("the title project is created: %1").arg(error));
    if (project)
    {
        check(SuProjectManager::instance()->add(project).first, QStringLiteral("the title project is added"));
        SuProjectManager::instance()->open(QStringLiteral("gusu"));
        QCoreApplication::processEvents();
        check(window->windowTitle() == QStringLiteral("gusu - Gusu Rust IDE"),
              QStringLiteral("without an editor the title names the current project"));
    }

    const QString source = directory.path() + QStringLiteral("/src/main.rs");
    check(writeFile(source, "fn main() {\n    println!(\"hi\");\n}\n"),
          QStringLiteral("the Rust fixture is written"));
    auto* service = SuServices::get<SuEditorService>();
    auto* editor = service ? service->openFile(window.get(), source) : nullptr;
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .rs file in the Rust window creates an editor"));
    if (textEditor)
    {
        check(QString::fromLatin1(textEditor->metaObject()->className()) == QStringLiteral("SuRustEditor"),
              QStringLiteral("the .rs file opens in SuRustEditor"));
    }
    QCoreApplication::processEvents();
    check(window->windowTitle() == QStringLiteral("main.rs - Gusu Rust IDE"),
          QStringLiteral("the current editor's tab text prefixes the title"));

    const QString otherSource = directory.path() + QStringLiteral("/other/main.rs");
    check(writeFile(otherSource, "fn other() {}\n"), QStringLiteral("the second same-name fixture is written"));
    check(service && service->openFile(window.get(), otherSource) != nullptr,
          QStringLiteral("the second same-name editor opens"));
    QCoreApplication::processEvents();
    check(window->windowTitle() == QStringLiteral("other/main.rs - Gusu Rust IDE"),
          QStringLiteral("the title uses the disambiguated tab text"));

    check(window->revealViewOfType(QString::fromLatin1(SuRustViewTypes::ProjectView)) != nullptr,
          QStringLiteral("the Project view becomes current"));
    QCoreApplication::processEvents();
    check(window->windowTitle() == QStringLiteral("other/main.rs - Gusu Rust IDE"),
          QStringLiteral("switching the current view away from the editor keeps its title"));

    auto* problemsCreator =
        QcwPluginManager::instance()->getPluginT<QcwViewCreator>(QStringLiteral("gusu.SuProblemsView"));
    check(problemsCreator != nullptr, QStringLiteral("the Problems view creator is available"));
    if (problemsCreator)
    {
        QcwView* problemsView = problemsCreator->create(nullptr, true);
        auto* shared = window->sharedFolder();
        check(problemsView != nullptr && shared != nullptr, QStringLiteral("the Problems tab fixture is created"));
        if (problemsView && shared)
        {
            const int editorIndex = shared->currentIndex();
            const int problemsIndex = shared->addTab(problemsView, problemsView->windowTitle(), QIcon {});
            check(problemsIndex >= 0, QStringLiteral("the Problems view joins the shared folder"));
            shared->setCurrentIndex(problemsIndex);
            QCoreApplication::processEvents();
            check(window->windowTitle() == QStringLiteral("gusu - Gusu Rust IDE"),
                  QStringLiteral("a non-editor current tab leaves the title to the current project"));
            shared->setCurrentIndex(editorIndex);
            QCoreApplication::processEvents();
            check(window->windowTitle() == QStringLiteral("other/main.rs - Gusu Rust IDE"),
                  QStringLiteral("an editor current tab restores the editor title"));
        }
    }

    // Build uses the project selected in the ProjectView even while an editor is the current view.
    const QString otherProjectLocation = projectDirectory.path() + QStringLiteral("/projectB");
    SuProject* otherProject = projectCreator.create(QStringLiteral("projectB"), otherProjectLocation, &error);
    check(otherProject != nullptr, QStringLiteral("the second project is created: %1").arg(error));
    if (otherProject)
    {
        check(SuProjectManager::instance()->add(otherProject).first, QStringLiteral("the second project is added"));
        SuProjectManager::instance()->open(QStringLiteral("projectB"));
        QCoreApplication::processEvents();
    }
    check(window->revealView(editor), QStringLiteral("the editor becomes the current view"));
    QCoreApplication::processEvents();
    auto* projectView =
        qobject_cast<SuProjectView*>(window->viewOfType(QString::fromLatin1(SuRustViewTypes::ProjectView)));
    QTreeView* treeView = projectView ? projectView->internalView() : nullptr;
    QAbstractItemModel* treeModel = treeView ? treeView->model() : nullptr;
    QModelIndex otherProjectIndex;
    for (int row = 0; treeModel && row < treeModel->rowCount(); ++row)
    {
        const QModelIndex index = treeModel->index(row, 0);
        if (index.data(Qt::EditRole).toString() == QStringLiteral("projectB") ||
            index.data(Qt::DisplayRole).toString() == QStringLiteral("projectB"))
        {
            otherProjectIndex = index;
            break;
        }
    }
    if (treeView && otherProjectIndex.isValid() && treeView->selectionModel())
    {
        treeView->selectionModel()->select(otherProjectIndex,
                                           QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        treeView->selectionModel()->setCurrentIndex(otherProjectIndex, QItemSelectionModel::NoUpdate);
    }
    check(projectView && projectView->currentProjectName() == QStringLiteral("projectB"),
          QStringLiteral("the second project is selected in the ProjectView"));
    buildSystem.successLogPath = directory.path() + QStringLiteral("/fake-build.log");
    buildSystem.buildRequests.clear();
    QAction* buildAction = window->commandAction(QString(SuBuildActionIds::Build));
    check(buildAction != nullptr && buildAction->isEnabled(),
          QStringLiteral("Build is enabled for the selected project while an editor is current"));
    if (buildAction)
    {
        buildAction->trigger();
    }
    QElapsedTimer buildTimer;
    buildTimer.start();
    while (!buildSystem.buildRequests.contains(QStringLiteral("projectB")) && buildTimer.elapsed() < 5000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(10);
    }
    check(buildSystem.buildRequests.contains(QStringLiteral("projectB")),
          QStringLiteral("Build starts for the project selected in ProjectView"));
    if (auto* buildService = SuServices::get<SuBuildService>())
    {
        QElapsedTimer idleTimer;
        idleTimer.start();
        while (buildService->stateForProject(QStringLiteral("projectB")) != SuBuildState::Idle &&
               idleTimer.elapsed() < 5000)
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            QThread::msleep(10);
        }
    }

    // Dropping local files on the editor area opens every file, like Enter on a multi-selection.
    const QString dropA = directory.path() + QStringLiteral("/drop_a.rs");
    const QString dropB = directory.path() + QStringLiteral("/drop_b.rs");
    check(writeFile(dropA, "fn drop_a() {}\n") && writeFile(dropB, "fn drop_b() {}\n"),
          QStringLiteral("the dropped file fixtures are written"));
    QMimeData mime;
    mime.setUrls({ QUrl::fromLocalFile(dropA), QUrl::fromLocalFile(dropB) });
    auto* shared = window->sharedFolder();
    if (shared)
    {
        // Qt 6.10's QDragEnterEvent takes QPoint; the QPointF overload is newer.
        QDragEnterEvent enter { QPoint(4, 4), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier };
        QApplication::sendEvent(shared, &enter);
        check(enter.isAccepted(), QStringLiteral("dropping files on the editor area is accepted"));
        QDropEvent drop { QPointF(4, 4), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier };
        QApplication::sendEvent(shared, &drop);
        check(service && service->editorForFile(dropA) != nullptr && service->editorForFile(dropB) != nullptr,
              QStringLiteral("dropping several files opens all of them"));
    }

    // Installing the Simplified Chinese catalog in place must relabel the open window through
    // QcwWindow's LanguageChange path, not only newly created windows. The translator is
    // installed directly here so this test also runs without a full SuWorkbench startup.
    QAction* openFileAction = window->commandAction(QString(SuWindowActionIds::OpenFileCommand));
    QMenu* buildMenu = window->menu(QString(SuIdeWindowActionIds::BuildMenu));
    check(openFileAction != nullptr, QStringLiteral("the Open File command action exists"));
    check(buildMenu != nullptr, QStringLiteral("the Build menu exists"));
    const QString englishOpen = openFileAction ? openFileAction->text() : QString {};
    const QString englishBuild = buildAction ? buildAction->text() : QString {};

    const QList<QAction*> toolbarActions {
        window->commandAction(QString(SuWindowActionIds::OpenFileCommand)),
        window->commandAction(QString(SuBuildActionIds::Build)),
        window->commandAction(QString(SuEditorActionIds::FindReferences)),
        window->commandAction(QString(SuWindowActionIds::FindInFiles)),
        window->commandAction(QString(SuEditorActionIds::Format)),
    };
    const auto checkToolbarIcons = [&](const QString& when)
    {
        bool allHaveIcons = true;
        for (QAction* action : toolbarActions)
        {
            allHaveIcons = allHaveIcons && action && !action->icon().isNull();
        }
        check(allHaveIcons, QStringLiteral("the main tool bar command icons remain after %1").arg(when));
    };
    checkToolbarIcons(QStringLiteral("startup"));

    QTranslator translator;
    check(translator.load(QStringLiteral("gusu_zh_CN"), QStringLiteral(GUSU_TRANSLATIONS_DIR)),
          QStringLiteral("the Simplified Chinese catalog loads"));
    QCoreApplication::installTranslator(&translator);
    QCoreApplication::processEvents();
    checkToolbarIcons(QStringLiteral("a language switch"));

    if (openFileAction)
    {
        check(openFileAction->text() != englishOpen &&
                  openFileAction->text() == QCoreApplication::translate("SuWindow", "&Open File..."),
              QStringLiteral("the main window relabels its command actions"));
    }
    if (buildMenu)
    {
        check(buildMenu->title() == QCoreApplication::translate("SuIdeWindow", "&Build"),
              QStringLiteral("the Build menu title follows the language change"));
    }
    if (buildAction)
    {
        check(buildAction->text() != englishBuild &&
                  buildAction->text().startsWith(QCoreApplication::translate("SuIdeWindow", "&Build")),
              QStringLiteral("the Build command follows the language change and keeps its configuration suffix"));
    }

    QCoreApplication::removeTranslator(&translator);
    QCoreApplication::processEvents();
    checkToolbarIcons(QStringLiteral("switching back"));

    SuProjectManager::instance()->remove(QStringLiteral("projectB"), false);
    SuProjectManager::instance()->remove(QStringLiteral("gusu"), false);
    QcwPluginManager::instance()->removePlugin(QStringLiteral("gusu.TestProject"));
    QDir { SuWorkspacePaths::pathFor(workspaceName) }.removeRecursively();

    return failures == 0 ? 0 : 1;
}
