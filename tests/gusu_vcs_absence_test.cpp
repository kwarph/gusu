// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// A deployment without the VCS service: the project view, editors and the C++ window must keep
// working, the VCS file commands stay disabled, and the editor context menu has no Git submenu.

#include "SuCppViewTypes.h"
#include "SuEditorService.h"
#include "SuProjectManager.h"
#include "SuProject.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuVcsActionIds.h"
#include "SuVcsHistoryTarget.h"
#include "SuVcsService.h"
#include "SuVcsViewTypes.h"
#include "SuWindow.h"
#include "SuWindowCreator.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMenu>
#include <QStandardPaths>
#include <QString>
#include <QTableView>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeView>
#include <QTreeWidget>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwView.h>
#include <QcwViewCreator.h>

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
    return QcwPluginLoader::loadPlugin(QDir { QStringLiteral(GUSU_PLUGIN_DIR) }.filePath(fileName));
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(data) == data.size();
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-absence-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    SuServices::resetForTesting();

    const QString workspaceName = QStringLiteral("vcs-absence-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator projectCreator;
    check(QcwPluginManager::instance()->registerPlugin(&projectCreator),
          QStringLiteral("the test project creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString projectPath = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    SuProject* project = projectCreator.create(QStringLiteral("project"), projectPath, &error);
    check(project != nullptr, QStringLiteral("the project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    const auto [added, addError] = SuProjectManager::instance()->add(project);
    check(added, QStringLiteral("the project is added: %1").arg(addError));
    if (!SuProjectManager::instance()->getByName(QStringLiteral("project"))->isOpened())
    {
        SuProjectManager::instance()->open(QStringLiteral("project"));
    }
    const QString filePath = QDir { projectPath }.filePath(QStringLiteral("notes.txt"));
    check(writeFile(filePath, "no version control here\n"), QStringLiteral("the project file is written"));

    // Deliberately no libgsvcsservice.so and no libgsvcsdiffview.so: only the VCS UI plugins are
    // present, as if a service plugin were removed from the deployment.
    check(load(QStringLiteral("libgsvcschangesview.so")), QStringLiteral("the Changes view plugin loads"));
    check(load(QStringLiteral("libgsvcshistoryview.so")), QStringLiteral("the History view plugin loads"));
    check(load(QStringLiteral("libgsvcsconsole.so")), QStringLiteral("the VCS console plugin loads"));
    check(load(QStringLiteral("libgseditorservice.so")), QStringLiteral("the editor service plugin loads"));
    check(load(QStringLiteral("libgsgenericeditor.so")), QStringLiteral("the generic editor plugin loads"));
    check(load(QStringLiteral("libgscppeditor.so")), QStringLiteral("the C++ editor plugin loads"));
    check(load(QStringLiteral("libgscppprojectview.so")), QStringLiteral("the project view plugin loads"));
    check(load(QStringLiteral("libgsoutline.so")), QStringLiteral("the outline plugin loads"));
    check(load(QStringLiteral("libgsproblemsview.so")), QStringLiteral("the problems view plugin loads"));
    check(load(QStringLiteral("libgsbuildconsole.so")), QStringLiteral("the build console plugin loads"));
    check(load(QStringLiteral("libgsexecutablesview.so")), QStringLiteral("the executables view plugin loads"));
    check(load(QStringLiteral("libgsrunconsole.so")), QStringLiteral("the run console plugin loads"));
    check(load(QStringLiteral("libgscppperspective.so")), QStringLiteral("the C++ perspective plugin loads"));
    check(load(QStringLiteral("libgscppwindow.so")), QStringLiteral("the C++ window plugin loads"));

    check(SuServices::startEager(&error), QStringLiteral("the host starts the eager services: %1").arg(error));
    check(SuServices::get<SuVcsService>() == nullptr, QStringLiteral("no VCS service is registered"));

    auto* windowCreator = QcwPluginManager::instance()->getPluginT<SuWindowCreator>(QStringLiteral("gusu.SuCppWindow"));
    check(windowCreator != nullptr, QStringLiteral("the C++ window creator is registered"));
    if (!windowCreator)
    {
        return failures == 0 ? 0 : 1;
    }

    std::unique_ptr<SuWindow> window { windowCreator->create() };
    check(window != nullptr, QStringLiteral("a C++ window is created"));
    if (!window)
    {
        return failures == 0 ? 0 : 1;
    }
    window->setId(QStringLiteral("vcs-absence-test"));
    window->setupUi();
    window->show();
    window->activateWindow();
    QCoreApplication::processEvents();

    auto* changes = window->viewOfType(QString(SuVcsViewTypes::Changes));
    check(changes != nullptr, QStringLiteral("the Changes panel still loads without the service"));
    auto* changesStatus = changes ? changes->findChild<QLabel*>(QStringLiteral("changesStatus")) : nullptr;
    check(changesStatus != nullptr, QStringLiteral("the Changes panel is the VCS view"));
    if (changesStatus)
    {
        const QString status = changesStatus->text();
        check(status.contains(QStringLiteral("Version control is not available")) ||
                  status.contains(QStringLiteral("No repositories")),
              QStringLiteral("the panel reports its empty state; got: %1").arg(status));
    }

    auto* projectView = window->viewOfType(QString(SuCppViewTypes::ProjectView));
    check(projectView != nullptr, QStringLiteral("the ProjectView still loads without the service"));

    QcwView* historyView = window->viewOfType(QString(SuVcsViewTypes::History));
    auto* history = qobject_cast<SuVcsHistoryTarget*>(historyView);
    check(history != nullptr, QStringLiteral("the History view still loads without the service"));
    if (history && historyView)
    {
        history->setTarget(QStringLiteral("/tmp"), QStringLiteral("/tmp/history.txt"));
        auto* status = historyView->findChild<QLabel*>(QStringLiteral("historyStatus"));
        check(status && status->text().contains(QStringLiteral("Version control is not available")),
              QStringLiteral("the History view reports the missing service; got: %1")
                  .arg(status ? status->text() : QStringLiteral("<no status label>")));
        auto* table = historyView->findChild<QTableView*>(QStringLiteral("tableView"));
        check(table && table->model() && table->model()->rowCount() == 0,
              QStringLiteral("the History view stays empty without the service"));
        auto* refresh = historyView->findChild<QAction*>(QStringLiteral("historyRefresh"));
        check(refresh && !refresh->isEnabled(),
              QStringLiteral("the History Refresh action is disabled without the service"));
        auto* comparePrevious = historyView->findChild<QAction*>(QStringLiteral("historyComparePrevious"));
        auto* compareWorking = historyView->findChild<QAction*>(QStringLiteral("historyCompareWorking"));
        check(comparePrevious && compareWorking && !comparePrevious->isEnabled() && !compareWorking->isEnabled(),
              QStringLiteral("the History compare actions are disabled without the service"));
        auto* loadMore = historyView->findChild<QAction*>(QStringLiteral("historyLoadMore"));
        auto* exportVersion = historyView->findChild<QAction*>(QStringLiteral("historyExportThisVersion"));
        check(loadMore && exportVersion && !loadMore->isEnabled() && !exportVersion->isEnabled(),
              QStringLiteral("History paging and export are disabled without the service"));
    }

    check(!window->isCommandEnabled(QString(SuVcsActionIds::DiffFile)),
          QStringLiteral("Diff File is disabled without the service"));
    check(!window->isCommandEnabled(QString(SuVcsActionIds::LogFile)),
          QStringLiteral("Log File is disabled without the service"));
    check(!window->isCommandEnabled(QString(SuVcsActionIds::AnnotateFile)),
          QStringLiteral("Annotate File is disabled without the service"));
    check(!window->isCommandEnabled(QString(SuVcsActionIds::RepositoryHistory)),
          QStringLiteral("Repository History is disabled without the service"));
    for (const QLatin1String id : { SuVcsActionIds::Fetch, SuVcsActionIds::Pull, SuVcsActionIds::Push,
                                    SuVcsActionIds::MergeBranch, SuVcsActionIds::RebaseOnto,
                                    SuVcsActionIds::ContinueRebase, SuVcsActionIds::AbortMerge,
                                    SuVcsActionIds::ContinueOperation, SuVcsActionIds::AbortOperation,
                                    SuVcsActionIds::ManageStashes, SuVcsActionIds::StashPop,
                                    SuVcsActionIds::ManageTags,
                                    SuVcsActionIds::SwitchBranch, SuVcsActionIds::NewBranch,
                                    SuVcsActionIds::AmendCommit })
    {
        check(!window->isCommandEnabled(QString(id)),
              QStringLiteral("%1 is disabled without the service").arg(QString(id)));
    }
    check(!window->isCommandEnabled(QString(SuVcsActionIds::StageFile)),
          QStringLiteral("Stage File is disabled without the service"));
    check(window->executeCommand(QString(SuVcsActionIds::ShowChanges)),
          QStringLiteral("Show Changes still executes (it reveals the empty panel)"));
    QCoreApplication::processEvents();

    auto* editors = SuServices::get<SuEditorService>();
    check(editors != nullptr, QStringLiteral("the editor service is available"));
    SuEditor* editor = editors ? editors->openFile(window.get(), filePath) : nullptr;
    check(editor != nullptr, QStringLiteral("the project file opens in an editor"));
    if (editor)
    {
        editor->focusEditor();
        QCoreApplication::processEvents();
        auto* textEditor = qobject_cast<SuTextEditor*>(editor);
        QMenu* contextMenu = textEditor ? textEditor->createContextMenu() : nullptr;
        check(contextMenu != nullptr, QStringLiteral("the editor context menu is built"));
        bool hasGitSubmenu = false;
        for (QAction* action : contextMenu ? contextMenu->actions() : QList<QAction*> {})
        {
            if (action->menu() && action->menu()->title().remove(QLatin1Char('&')) == QStringLiteral("Git"))
            {
                hasGitSubmenu = true;
            }
        }
        check(!hasGitSubmenu, QStringLiteral("the editor menu has no Git submenu without the service"));
        delete contextMenu;
    }

    window.reset();
    QCoreApplication::processEvents();
    check(true, QStringLiteral("the window closes without a VCS service"));

    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED" : "PASSED") << ": " << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
