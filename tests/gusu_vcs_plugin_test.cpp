// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The VCS Changes panel end to end: real gsvcsservice + gsvcschangesview plugins, the C++
// perspective placement, rows from a temporary repository, and editor navigation.

#include "TestTools.h"
#include "SuDiffModel.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorTheme.h"
#include "SuConsole.h"
#include "SuNamedFolders.h"
#include "SuPerspective.h"
#include "SuProblemsTypes.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuVcsChangesModel.h"
#include "SuVcsBranchDialog.h"
#include "SuVcsCommitDialog.h"
#include "SuVcsStashDialog.h"
#include "SuVcsTagDialog.h"
#include "SuPlainTextViewer.h"
#include "SuVcsDiffView.h"
#include "SuVcsHistoryTarget.h"
#include "SuVcsService.h"
#include "SuPlainTextViewer.h"
#include "SuProjectView.h"
#include "SuVcsActionIds.h"
#include "SuBuildActionIds.h"
#include "SuEditorActionIds.h"
#include "SuEditorSettings.h"
#include "SuNavigateActionIds.h"
#include "SuWindowActionIds.h"
#include <QcwCommandRegistry.h>
#include <QcwWindowActionIds.h>
#include "SuCppViewTypes.h"
#include "SuCppWindowActionIds.h"
#include "SuTextEditor.h"
#include "SuVcsViewTypes.h"
#include "SuWindow.h"
#include "SuWindowCreator.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"
#include "TestPluginPaths.h"
#include "TestGitProcess.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLabel>
#include <QProcess>
#include <QRegularExpression>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>
#include <QTextStream>
#include <QThread>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QTreeWidget>
#include <QInputDialog>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QTranslator>

#include <QcwTreeView.h>
#include <QcwPerspectiveCreator.h>
#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>
#include <QcwPreferencesPage.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwViewCreator.h>

#include <functional>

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

bool runGit(const QString& directory, const QStringList& arguments)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.setProcessEnvironment(gitTestEnvironment());
    process.setProgram(QStringLiteral("git"));
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted(5000) || !process.waitForFinished(15000))
    {
        process.kill();
        process.waitForFinished(1000);
        QTextStream { stderr } << "FAIL: git " << arguments.join(QLatin1Char(' ')) << " did not finish\n";
        ++failures;
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
    {
        QTextStream { stderr } << "FAIL: git " << arguments.join(QLatin1Char(' ')) << " exited " << process.exitCode()
                               << '\n'
                               << QString::fromUtf8(process.readAllStandardError()) << '\n';
        ++failures;
        return false;
    }
    return true;
}

int gitExitCode(const QString& directory, const QStringList& arguments)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.setProcessEnvironment(gitTestEnvironment());
    process.setProgram(QStringLiteral("git"));
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted(5000) || !process.waitForFinished(20000))
    {
        process.kill();
        process.waitForFinished(1000);
        return -1;
    }
    return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
}

QString gitOutput(const QString& directory, const QStringList& arguments)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.setProcessEnvironment(gitTestEnvironment());
    process.setProgram(QStringLiteral("git"));
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted(5000) || !process.waitForFinished(20000))
    {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    return QString::fromUtf8(process.readAllStandardOutput());
}

bool writeFile(const QString& path, const QByteArray& text)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        check(false, QStringLiteral("the fixture file is writable: %1").arg(path));
        return false;
    }
    file.write(text);
    return true;
}

bool initRepository(const QString& path)
{
    if (!runGit(path, { QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main") }))
    {
        return false;
    }
    runGit(path, { QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Gusu Test") });
    runGit(path, { QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("gusu@example.com") });
    runGit(path, { QStringLiteral("config"), QStringLiteral("commit.gpgsign"), QStringLiteral("false") });
    if (!writeFile(QDir { path }.filePath(QStringLiteral("README.md")), "initial\n"))
    {
        return false;
    }
    runGit(path, { QStringLiteral("add"), QStringLiteral("README.md") });
    return runGit(path,
                  { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("initial") });
}

bool waitUntil(const std::function<bool()>& predicate, int timeoutMs = 10000)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!predicate())
    {
        if (elapsed.elapsed() > timeoutMs)
        {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QThread::msleep(5);
    }
    return true;
}

QcwView* changesView(QcwWindow* window)
{
    return window ? window->viewOfType(QString(SuVcsViewTypes::Changes)) : nullptr;
}

SuVcsChangesModel* changesModelOf(QcwView* view)
{
    auto* tree = view ? view->findChild<QcwTreeView*>() : nullptr;
    return tree ? qobject_cast<SuVcsChangesModel*>(tree->sourceModel()) : nullptr;
}

QString changesStatusText(QcwView* view)
{
    auto* label = view ? view->findChild<QLabel*>(QStringLiteral("changesStatus")) : nullptr;
    return label ? label->text() : QString {};
}

QcwTreeView* changesTree(QcwView* view)
{
    return view ? view->findChild<QcwTreeView*>() : nullptr;
}

QModelIndex sourceIndexForPath(const SuVcsChangesModel& model, const QString& path)
{
    const auto search = [&](const QModelIndex& parent, auto&& self) -> QModelIndex
    {
        for (int row = 0; row < model.rowCount(parent); ++row)
        {
            const QModelIndex index = model.index(row, 0, parent);
            if (QDir::cleanPath(index.data(SuVcsChangesRoles::PathRole).toString()) == QDir::cleanPath(path))
            {
                return index;
            }
            if (const QModelIndex child = self(index, self); child.isValid())
            {
                return child;
            }
        }
        return {};
    };
    return search(QModelIndex {}, search);
}

QModelIndex sourceIndexForFileInArea(const SuVcsChangesModel& model, const QString& path, SuVcsChangesArea area)
{
    const auto search = [&](const QModelIndex& parent, auto&& self) -> QModelIndex
    {
        for (int row = 0; row < model.rowCount(parent); ++row)
        {
            const QModelIndex index = model.index(row, 0, parent);
            if (QDir::cleanPath(index.data(SuVcsChangesRoles::PathRole).toString()) == QDir::cleanPath(path) &&
                index.data(SuVcsChangesRoles::AreaRole).toInt() == int(area))
            {
                return index;
            }
            if (const QModelIndex child = self(index, self); child.isValid())
            {
                return child;
            }
        }
        return {};
    };
    return search(QModelIndex {}, search);
}

SuVcsDiffView* diffView(QcwWindow* window, const QString& path)
{
    for (QcwView* candidate : window->allViews())
    {
        auto* diff = qobject_cast<SuVcsDiffView*>(candidate);
        if (diff && QDir::cleanPath(diff->rightSide().path) == QDir::cleanPath(path))
        {
            return diff;
        }
    }
    return nullptr;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
    {
        QTextStream { stderr } << "skip: git is unavailable\n";
        return 77;
    }

    QTemporaryDir configDirectory;
    if (!configDirectory.isValid())
    {
        QTextStream { stderr } << "FAIL: no temporary config directory\n";
        return 1;
    }
    const QString globalConfig = configDirectory.filePath(QStringLiteral("gitconfig"));
    QFile configFile { globalConfig };
    if (configFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        configFile.close();
    }
    qputenv("GIT_CONFIG_GLOBAL", globalConfig.toUtf8());
    qputenv("GIT_CONFIG_SYSTEM", gusuTestNullDevice().toUtf8());
    qputenv("GIT_AUTHOR_NAME", "Gusu Test");
    qputenv("GIT_AUTHOR_EMAIL", "gusu@example.com");
    qputenv("GIT_COMMITTER_NAME", "Gusu Test");
    qputenv("GIT_COMMITTER_EMAIL", "gusu@example.com");

    SuServices::resetForTesting();

    const QString workspaceName = QStringLiteral("vcs-plugin-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator projectCreator;
    check(QcwPluginManager::instance()->registerPlugin(&projectCreator),
          QStringLiteral("the test project creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString repository = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    SuProject* project = projectCreator.create(QStringLiteral("project"), repository, &error);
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

    if (!initRepository(repository))
    {
        return 1;
    }
    const QString bareRemote = QDir { temporary.path() }.filePath(QStringLiteral("project-remote.git"));
    check(QDir { temporary.path() }.mkpath(QStringLiteral("project-remote.git")),
          QStringLiteral("the bare remote directory is created"));
    runGit(temporary.path(), { QStringLiteral("init"), QStringLiteral("--bare"), QStringLiteral("-q"), bareRemote });
    runGit(repository, { QStringLiteral("remote"), QStringLiteral("add"), QStringLiteral("origin"), bareRemote });
    runGit(repository, { QStringLiteral("push"), QStringLiteral("-q"), QStringLiteral("-u"), QStringLiteral("origin"),
                         QStringLiteral("main") });
    const QString tracked = QDir { repository }.filePath(QStringLiteral("tracked.txt"));
    const QString untracked = QDir { repository }.filePath(QStringLiteral("untracked.txt"));
    check(writeFile(tracked, "one\n"), QStringLiteral("tracked.txt is created"));
    runGit(repository, { QStringLiteral("add"), QStringLiteral("tracked.txt") });
    runGit(repository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("tracked") });
    check(writeFile(tracked, "two\n"), QStringLiteral("tracked.txt is modified"));

    // A staged rename: the rename is the staged change, the working tree has no extra edit.
    const QString renameOld = QDir { repository }.filePath(QStringLiteral("renameold.txt"));
    const QString renameNew = QDir { repository }.filePath(QStringLiteral("renamenew.txt"));
    check(writeFile(renameOld, "renamed content\n"), QStringLiteral("renameold.txt is created"));
    runGit(repository, { QStringLiteral("add"), QStringLiteral("renameold.txt") });
    runGit(repository, { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"),
                         QStringLiteral("rename fixture"), QStringLiteral("--"), QStringLiteral("renameold.txt") });
    runGit(repository, { QStringLiteral("mv"), QStringLiteral("renameold.txt"), QStringLiteral("renamenew.txt") });

    // A C++ change so the real editor plugin's highlighter is exercised by the diff.
    const QString shapePath = QDir { repository }.filePath(QStringLiteral("shape.cpp"));
    check(writeFile(shapePath, "int value = 1;\n"), QStringLiteral("shape.cpp is created"));
    runGit(repository, { QStringLiteral("add"), QStringLiteral("shape.cpp") });
    runGit(repository, { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("shape"),
                         QStringLiteral("--"), QStringLiteral("shape.cpp") });
    check(writeFile(shapePath, "int value = 2;\n"), QStringLiteral("shape.cpp is modified"));

    check(writeFile(untracked, "new\n"), QStringLiteral("untracked.txt is created"));
    check(QDir { repository }.mkpath(QStringLiteral("newdir")), QStringLiteral("the untracked directory is created"));
    check(writeFile(QDir { repository }.filePath(QStringLiteral("newdir/inside.txt")), "inside\n"),
          QStringLiteral("the untracked directory has a file"));

    // --- Plugins --------------------------------------------------------------------------
    check(load(QStringLiteral("gsvcsservice")), QStringLiteral("the VCS service plugin loads"));
    auto* gitPreferences = QcwPreferencesManager::instance()->getPage(QStringLiteral("vcs/git"));
    check(gitPreferences != nullptr, QStringLiteral("the VCS service registers its Git preferences page"));
    auto* pullMode = gitPreferences ? gitPreferences->findChild<QComboBox*>(QStringLiteral("vcsPullMode")) : nullptr;
    check(pullMode && pullMode->findData(QStringLiteral("rebase")) >= 0,
          QStringLiteral("the Git page offers a rebase pull strategy"));
    check(load(QStringLiteral("gsvcschangesview")), QStringLiteral("the Changes view plugin loads"));
    check(load(QStringLiteral("gsvcsdiffview")), QStringLiteral("the VCS diff view plugin loads"));
    check(load(QStringLiteral("gsvcshistoryview")), QStringLiteral("the VCS history view plugin loads"));
    check(load(QStringLiteral("gseditorservice")), QStringLiteral("the editor service plugin loads"));
    check(load(QStringLiteral("gsgenericeditor")), QStringLiteral("the generic editor plugin loads"));
    check(load(QStringLiteral("gscppeditor")), QStringLiteral("the C++ editor plugin loads"));

    check(SuServices::startEager(&error), QStringLiteral("the host starts the eager services: %1").arg(error));
    auto* service = SuServices::get<SuVcsService>();
    check(service != nullptr, QStringLiteral("the VCS service is reachable"));
    if (!service)
    {
        return 1;
    }
    check(waitUntil(
              [service]()
    {
        return service->repositories().size() == 1 && service->repositoryStatuses().size() == 1;
    }),
          QStringLiteral("discovery and the first status arrive"));

    auto* creator = pluginManager->getPluginT<QcwViewCreator>(QString(SuVcsViewTypes::Changes));
    check(creator != nullptr, QStringLiteral("the Changes view creator is registered"));
    check(creator && creator->singleInstancePerWindow(), QStringLiteral("the panel is a per-window singleton"));
    check(creator && creator->defaultWindowTitle() == QStringLiteral("Changes"),
          QStringLiteral("the creator names the panel"));
    check(creator && !creator->defaultViewIcon().isNull(), QStringLiteral("the creator has an icon"));

    // The other view plugins make the whole C++ layout build, as in a real start.
    check(load(QStringLiteral("gscppprojectview")), QStringLiteral("the project view plugin loads"));
    check(load(QStringLiteral("gsoutline")), QStringLiteral("the outline plugin loads"));
    check(load(QStringLiteral("gsproblemsview")), QStringLiteral("the problems view plugin loads"));
    check(load(QStringLiteral("gsbuildconsole")), QStringLiteral("the build console plugin loads"));
    check(load(QStringLiteral("gsvcsconsole")), QStringLiteral("the VCS console plugin loads"));
    check(load(QStringLiteral("gsexecutablesview")), QStringLiteral("the executables view plugin loads"));
    check(load(QStringLiteral("gsrunconsole")), QStringLiteral("the run console plugin loads"));
    check(load(QStringLiteral("gscppperspective")), QStringLiteral("the C++ perspective plugin loads"));
    check(load(QStringLiteral("gscppwindow")), QStringLiteral("the C++ window plugin loads"));

    SuWindow window;
    window.setId(QStringLiteral("vcs-plugin-test"));
    window.setupUi();
    check(window.sharedFolder() != nullptr, QStringLiteral("the window has a shared folder"));

    auto* perspectiveCreator =
        pluginManager->getPluginT<QcwPerspectiveCreator>(QStringLiteral("gusu.SuCppPerspective"));
    check(perspectiveCreator != nullptr, QStringLiteral("the C++ perspective creator is registered"));
    if (perspectiveCreator)
    {
        auto* perspective = qobject_cast<SuPerspective*>(perspectiveCreator->create(&window));
        check(perspective != nullptr, QStringLiteral("the perspective is a SuPerspective"));
        if (perspective)
        {
            perspective->createInitialLayout();
            window.openPerspective(perspective);
            QCoreApplication::processEvents();

            auto* bottom = perspective->getFolder(SuNamedFolders::Bottom);
            check(bottom != nullptr, QStringLiteral("the layout has a bottom folder"));
            auto* changesFolder = perspective->folderOfViewType(SuVcsViewTypes::Changes);
            check(changesFolder != nullptr, QStringLiteral("the layout places the Changes panel"));
            check(bottom && changesFolder == bottom, QStringLiteral("the Changes panel is in the bottom folder"));
            check(perspective->folderOfViewType(SuVcsViewTypes::Changes) ==
                      perspective->folderOfViewType(SuProblemsTypes::Problems),
                  QStringLiteral("Changes shares the bottom folder with Problems"));
            auto* historyFolder = perspective->folderOfViewType(SuVcsViewTypes::History);
            check(historyFolder != nullptr && historyFolder == bottom,
                  QStringLiteral("the History view is pre-created in the bottom folder"));
            check(perspective->folderOfViewType(SuVcsViewTypes::Console) == bottom,
                  QStringLiteral("the VCS console is pre-created in the bottom folder"));

            // A remote command streams into the VCS console: the header/finish markers prove the
            // service signals reach the view even when a local fetch prints no progress.
            bool remoteFinished = false;
            SuVcsRemoteResult remoteResult;
            const auto remoteConnection =
                QObject::connect(service, &SuVcsService::remoteFinished, &window,
                                 [&remoteFinished, &remoteResult](const SuVcsRemoteResult& result)
            {
                remoteFinished = true;
                remoteResult = result;
            });
            service->requestRemote({ repository, SuVcsRemoteOperation::Fetch });
            check(waitUntil(
                      [&remoteFinished]()
            {
                return remoteFinished;
            }),
                  QStringLiteral("the fetch completes through the service"));
            QObject::disconnect(remoteConnection);
            check(remoteResult.success, QStringLiteral("the fetch succeeds against the local remote"));
            auto* vcsConsoleView = window.viewOfType(QString(SuVcsViewTypes::Console));
            auto* vcsConsole = qobject_cast<SuConsole*>(vcsConsoleView);
            check(vcsConsole != nullptr, QStringLiteral("the VCS console is a SuConsole"));
            check(vcsConsole && vcsConsole->text().contains(QStringLiteral("[Fetch project]")),
                  QStringLiteral("the VCS console shows the remote start header"));
            check(vcsConsole && vcsConsole->text().contains(QStringLiteral("[Fetch completed]")),
                  QStringLiteral("the VCS console shows the remote completion"));
            QcwView* historyView = window.viewOfType(QString(SuVcsViewTypes::History));
            auto* history = qobject_cast<SuVcsHistoryTarget*>(historyView);
            check(history != nullptr, QStringLiteral("the perspective creates one History view"));
            auto* historyTable =
                historyView ? historyView->findChild<QTableView*>(QStringLiteral("tableView")) : nullptr;
            check(history && historyTable && historyTable->model() && historyTable->model()->rowCount() == 0,
                  QStringLiteral("the History view starts without a target"));
        }
    }

    auto* view = changesView(&window);
    check(view != nullptr, QStringLiteral("the perspective created one Changes panel in the window"));
    if (!view)
    {
        return 1;
    }
    check(changesModelOf(view) != nullptr, QStringLiteral("the panel installed its model"));
    check(view->topRightToolBar() != nullptr, QStringLiteral("the panel contributes a top-right toolbar"));
    check(changesModelOf(view) != nullptr && changesModelOf(view)->repositoryCount() == 1,
          QStringLiteral("the panel shows the repository from the live service"));
    check(changesModelOf(view) && changesModelOf(view)->changeCount() >= 2,
          QStringLiteral("the panel shows the modified and untracked files"));
    check(changesStatusText(view).contains(QStringLiteral("repository")),
          QStringLiteral("the status line describes the live snapshot; got: %1").arg(changesStatusText(view)));

    // --- Navigation from the panel to the editor ------------------------------------------
    const QModelIndex trackedSource = sourceIndexForPath(*changesModelOf(view), tracked);
    check(trackedSource.isValid(), QStringLiteral("tracked.txt is a file row in the panel"));
    const QModelIndex trackedProxy =
        qobject_cast<QSortFilterProxyModel*>(changesTree(view)->model())->mapFromSource(trackedSource);
    check(trackedProxy.isValid(), QStringLiteral("the tracked row maps into the view proxy"));
    emit changesTree(view)->activated(trackedProxy);

    auto* editors = SuServices::get<SuEditorService>();
    check(editors != nullptr, QStringLiteral("the editor service is reachable"));
    check(waitUntil(
              [editors, &tracked]()
    {
        if (!editors)
        {
            return false;
        }
        for (SuEditor* editor : editors->openEditors())
        {
            if (editor && QDir::cleanPath(editor->filePath()) == QDir::cleanPath(tracked))
            {
                return true;
            }
        }
        return false;
    }),
          QStringLiteral("activating the row opened tracked.txt in an editor"));

    // A directory row must not open an editor tab; the creator only notifies.
    const int editorCountBefore = editors ? editors->openEditors().size() : 0;
    const QString untrackedDirectory = QDir { repository }.filePath(QStringLiteral("newdir"));
    const QModelIndex directorySource = sourceIndexForPath(*changesModelOf(view), untrackedDirectory);
    check(directorySource.isValid(), QStringLiteral("the untracked directory is one directory row"));
    if (directorySource.isValid())
    {
        const QModelIndex directoryProxy =
            qobject_cast<QSortFilterProxyModel*>(changesTree(view)->model())->mapFromSource(directorySource);
        emit changesTree(view)->activated(directoryProxy);
        QCoreApplication::processEvents();
        check(editors && editors->openEditors().size() == editorCountBefore,
              QStringLiteral("activating the untracked directory does not open an editor"));
    }

    // Refresh goes through the service and updates the same shared model.
    if (auto* refresh = view->findChild<QAction*>(QStringLiteral("changesRefresh")))
    {
        refresh->trigger();
        check(waitUntil(
                  [view]()
        {
            return changesModelOf(view) && changesModelOf(view)->repositoryCount() == 1;
        }),
              QStringLiteral("Refresh keeps the repository row"));
    }
    else
    {
        check(false, QStringLiteral("the panel has a Refresh action"));
    }

    // --- Opening the diff from the panel ---------------------------------------------------
    auto* changesModel = changesModelOf(view);
    const QModelIndex trackedUnstaged = sourceIndexForFileInArea(*changesModel, tracked, SuVcsChangesArea::Unstaged);
    check(trackedUnstaged.isValid(), QStringLiteral("tracked.txt is in the working-tree group"));
    auto* changesProxy = qobject_cast<QSortFilterProxyModel*>(changesTree(view)->model());
    auto* selection = changesTree(view)->selectionModel();
    check(changesProxy != nullptr && selection != nullptr, QStringLiteral("the panel has a proxy and a selection"));
    if (changesProxy && selection)
    {
        selection->select(changesProxy->mapFromSource(trackedUnstaged),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }

    auto* diffAction = view->findChild<QAction*>(QStringLiteral("changesDiff"));
    check(diffAction != nullptr && diffAction->isEnabled(),
          QStringLiteral("Open Diff is enabled for the selected working-tree row"));
    if (diffAction)
    {
        diffAction->trigger();
    }
    check(waitUntil(
              [&window, &tracked]()
    {
        auto* diff = diffView(&window, tracked);
        return diff && !diff->isLoading() && diff->model() && !diff->model()->hunks().isEmpty();
    }),
          QStringLiteral("Open Diff creates a loaded VCS diff view"));
    auto* diff = diffView(&window, tracked);
    check(diff != nullptr, QStringLiteral("the window holds the diff view"));
    if (diff)
    {
        check(diff->repositoryRoot() == repository, QStringLiteral("the diff view knows the repository root"));
        check(diff->leftSide().revision == SuVcsRevision::Index &&
                  diff->rightSide().revision == SuVcsRevision::WorkTree,
              QStringLiteral("an unstaged row compares the index with the working tree"));
        check(diff->model() && diff->model()->leftText() == QStringLiteral("one\n") &&
                  diff->model()->rightText() == QStringLiteral("two\n"),
              QStringLiteral("the diff shows the real HEAD/index and working-tree texts"));
        check(diff->windowTitle().contains(QStringLiteral("tracked.txt")),
              QStringLiteral("the tab is named after the file; got: %1").arg(diff->windowTitle()));
        check(diff->stageAction() && diff->stageAction()->isEnabled(),
              QStringLiteral("Stage is offered for the unstaged comparison"));

        // Reopening the same comparison reuses the tab instead of stacking one.
        const int viewsBefore = window.allViews().size();
        if (diffAction)
        {
            diffAction->trigger();
        }
        QCoreApplication::processEvents();
        check(window.allViews().size() == viewsBefore,
              QStringLiteral("opening the same comparison again reuses the tab"));
        check(diffView(&window, tracked) == diff, QStringLiteral("the reused view is the open comparison"));

        // Staging from the diff view moves the file into the staged group.
        if (diff->stageAction())
        {
            diff->stageAction()->trigger();
        }
        check(waitUntil(
                  [changesModel, &tracked]()
        {
            return sourceIndexForFileInArea(*changesModel, tracked, SuVcsChangesArea::Staged).isValid() &&
                   !sourceIndexForFileInArea(*changesModel, tracked, SuVcsChangesArea::Unstaged).isValid();
        }),
              QStringLiteral("staging from the diff view updates the shared Changes model"));
        check(waitUntil(
                  [&window, &tracked]()
        {
            auto* current = diffView(&window, tracked);
            return current && !current->isLoading() && current->model() &&
                   current->model()->leftText() == QStringLiteral("two\n");
        }),
              QStringLiteral("the diff re-reads the index after the stage"));

        // The staged row is a different comparison (HEAD vs Index) and opens another tab.
        const QModelIndex stagedRow = sourceIndexForFileInArea(*changesModel, tracked, SuVcsChangesArea::Staged);
        check(stagedRow.isValid(), QStringLiteral("tracked.txt moved into the staged group"));
        const int viewsAfterStage = window.allViews().size();
        if (changesProxy && selection && stagedRow.isValid())
        {
            selection->select(changesProxy->mapFromSource(stagedRow),
                              QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            if (diffAction)
            {
                diffAction->trigger();
            }
        }
        check(waitUntil(
                  [&window, &tracked, viewsAfterStage]()
        {
            return window.allViews().size() > viewsAfterStage;
        }),
              QStringLiteral("the staged row opens a second comparison"));
        bool hasStagedView = false;
        for (QcwView* candidate : window.allViews())
        {
            auto* candidateDiff = qobject_cast<SuVcsDiffView*>(candidate);
            if (candidateDiff && QDir::cleanPath(candidateDiff->rightSide().path) == QDir::cleanPath(tracked) &&
                candidateDiff->leftSide().revision == SuVcsRevision::Head &&
                candidateDiff->rightSide().revision == SuVcsRevision::Index)
            {
                hasStagedView = true;
            }
        }
        check(hasStagedView, QStringLiteral("the second comparison is HEAD against the index"));
    }

    // Unstage from the panel: the row returns to the working-tree group.
    const QModelIndex stagedTracked = sourceIndexForFileInArea(*changesModel, tracked, SuVcsChangesArea::Staged);
    if (changesProxy && selection && stagedTracked.isValid())
    {
        selection->select(changesProxy->mapFromSource(stagedTracked),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    auto* unstageAction = view->findChild<QAction*>(QStringLiteral("changesUnstage"));
    check(unstageAction != nullptr && unstageAction->isEnabled(),
          QStringLiteral("Unstage is enabled for the staged row"));
    if (unstageAction)
    {
        unstageAction->trigger();
    }
    check(waitUntil(
              [changesModel, &tracked]()
    {
        return sourceIndexForFileInArea(*changesModel, tracked, SuVcsChangesArea::Unstaged).isValid() &&
               !sourceIndexForFileInArea(*changesModel, tracked, SuVcsChangesArea::Staged).isValid();
    }),
          QStringLiteral("unstaging from the panel returns the file to the working-tree group"));

    // --- A staged rename compares the original path at HEAD with the new path in the index ----
    const QModelIndex renameRow = sourceIndexForFileInArea(*changesModel, renameNew, SuVcsChangesArea::Staged);
    check(renameRow.isValid(), QStringLiteral("the staged rename is a row in the staged group"));
    check(renameRow.isValid() && QDir::cleanPath(renameRow.data(SuVcsChangesRoles::OriginalPathRole).toString()) ==
                                     QDir::cleanPath(renameOld),
          QStringLiteral("the rename row carries its original path"));
    if (changesProxy && selection && renameRow.isValid())
    {
        selection->select(changesProxy->mapFromSource(renameRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        if (diffAction)
        {
            diffAction->trigger();
        }
    }
    check(waitUntil(
              [&window, &renameNew]()
    {
        auto* candidate = diffView(&window, renameNew);
        return candidate && !candidate->isLoading() && candidate->model() && !candidate->model()->leftText().isEmpty();
    }),
          QStringLiteral("the staged rename opens a loaded comparison"));
    auto* renameDiff = diffView(&window, renameNew);
    if (renameDiff)
    {
        check(QDir::cleanPath(renameDiff->leftSide().path) == QDir::cleanPath(renameOld),
              QStringLiteral("the left side is the original path"));
        check(renameDiff->leftSide().revision == SuVcsRevision::Head &&
                  renameDiff->rightSide().revision == SuVcsRevision::Index,
              QStringLiteral("the staged rename compares HEAD with the index"));
        check(renameDiff->model() && renameDiff->model()->leftText() == QStringLiteral("renamed content\n") &&
                  renameDiff->model()->rightText() == QStringLiteral("renamed content\n"),
              QStringLiteral("the rename comparison shows the same content on both sides"));
    }

    // --- The real C++ editor highlighter reaches the diff panes -----------------------------
    const QModelIndex shapeRow = sourceIndexForFileInArea(*changesModel, shapePath, SuVcsChangesArea::Unstaged);
    check(shapeRow.isValid(), QStringLiteral("shape.cpp is a working-tree row"));
    if (changesProxy && selection && shapeRow.isValid())
    {
        selection->select(changesProxy->mapFromSource(shapeRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        if (diffAction)
        {
            diffAction->trigger();
        }
    }
    check(waitUntil(
              [&window, &shapePath]()
    {
        auto* candidate = diffView(&window, shapePath);
        return candidate && !candidate->isLoading() && candidate->model() && !candidate->model()->hunks().isEmpty();
    }),
          QStringLiteral("the C++ row opens a loaded comparison"));
    auto* shapeDiff = diffView(&window, shapePath);
    check(shapeDiff != nullptr, QStringLiteral("the window holds the C++ diff"));
    if (shapeDiff)
    {
        auto* leftPane = shapeDiff->findChild<SuPlainTextViewer*>(QStringLiteral("diffLeftPane"));
        auto* rightPane = shapeDiff->findChild<SuPlainTextViewer*>(QStringLiteral("diffRightPane"));
        const SuEditorTheme theme = SuEditorTheme::fromPalette(leftPane ? leftPane->palette() : shapeDiff->palette());
        const auto hasTypeColor = [&theme](SuPlainTextViewer* pane)
        {
            if (!pane)
            {
                return false;
            }
            const QTextBlock block = pane->document()->findBlockByNumber(0);
            if (!block.isValid() || !block.layout())
            {
                return false;
            }
            for (const QTextLayout::FormatRange& range : block.layout()->formats())
            {
                if (range.start == 0 && range.length == 3 &&
                    range.format.foreground().color() == theme.color(SuHighlightRole::Type))
                {
                    return true;
                }
            }
            return false;
        };
        check(hasTypeColor(leftPane) && hasTypeColor(rightPane),
              QStringLiteral("the C++ editor's highlighter colours both diff panes"));
    }

    // --- Stage All from the panel ----------------------------------------------------------
    auto* stageAllAction = view->findChild<QAction*>(QStringLiteral("changesStageAll"));
    check(stageAllAction != nullptr && stageAllAction->isEnabled(),
          QStringLiteral("Stage All is enabled for the repository"));
    if (stageAllAction)
    {
        stageAllAction->trigger();
    }
    check(waitUntil(
              [service, &shapePath, &untracked]()
    {
        SuVcsFileStatus shapeStatus;
        SuVcsFileStatus untrackedStatus;
        return service->statusForPath(shapePath, &shapeStatus) && shapeStatus.hasStagedChange() &&
               service->statusForPath(untracked, &untrackedStatus) && untrackedStatus.hasStagedChange();
    }),
          QStringLiteral("Stage All stages every working-tree change"));

    // --- Commit from the panel -------------------------------------------------------------
    auto* commitAction = view->findChild<QAction*>(QStringLiteral("changesCommit"));
    check(commitAction != nullptr && commitAction->isEnabled(),
          QStringLiteral("Commit is enabled while the staged rename exists"));
    if (commitAction)
    {
        // The action opens a modal dialog; answer it from inside its own event loop.
        QTimer::singleShot(0, []()
        {
            auto* dialog = qobject_cast<SuVcsCommitDialog*>(QApplication::activeModalWidget());
            if (dialog)
            {
                dialog->setMessage(QStringLiteral("plugin commit\n\nbody"));
                dialog->accept();
            }
        });
        commitAction->trigger();
    }
    check(waitUntil(
              [&repository]()
    {
        return gitOutput(repository, { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--pretty=%s") })
                   .trimmed() == QStringLiteral("plugin commit");
    }),
          QStringLiteral("the panel commit reaches the repository"));
    check(gitOutput(repository, { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--pretty=%B") })
                  .trimmed() == QStringLiteral("plugin commit\n\nbody"),
          QStringLiteral("the commit body is kept"));
    check(waitUntil(
              [changesModel, &renameNew]()
    {
        return !sourceIndexForFileInArea(*changesModel, renameNew, SuVcsChangesArea::Staged).isValid();
    }),
          QStringLiteral("the committed rename leaves the staged group"));
    check(waitUntil(
              [changesModel, &renameNew]()
    {
        return !sourceIndexForFileInArea(*changesModel, renameNew, SuVcsChangesArea::Unstaged).isValid();
    }),
          QStringLiteral("the committed rename leaves the working-tree group too"));
    check(waitUntil(
              [&repository]()
    {
        return gitOutput(repository, { QStringLiteral("status"), QStringLiteral("--porcelain") }).trimmed().isEmpty();
    }),
          QStringLiteral("Stage All plus commit leaves a clean working tree"));

    // --- A conflicted file opens the two merge sides ---------------------------------------
    const QString conflictRepository = QDir { temporary.path() }.filePath(QStringLiteral("conflict"));
    SuProject* conflictProject = projectCreator.create(QStringLiteral("conflict"), conflictRepository, &error);
    check(conflictProject != nullptr, QStringLiteral("the conflict project is created: %1").arg(error));
    if (conflictProject)
    {
        const auto [conflictAdded, conflictAddError] = SuProjectManager::instance()->add(conflictProject);
        check(conflictAdded, QStringLiteral("the conflict project is added: %1").arg(conflictAddError));
        if (!SuProjectManager::instance()->getByName(QStringLiteral("conflict"))->isOpened())
        {
            SuProjectManager::instance()->open(QStringLiteral("conflict"));
        }
    }
    const auto conflictPath = [&conflictRepository](const QString& relative)
    {
        return QDir { conflictRepository }.filePath(relative);
    };
    check(runGit(conflictRepository,
                 { QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main") }),
          QStringLiteral("the conflict repository is initialized"));
    runGit(conflictRepository, { QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Gusu Test") });
    runGit(conflictRepository,
           { QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("gusu@example.com") });
    check(writeFile(conflictPath(QStringLiteral("both.txt")), "base\n") &&
              writeFile(conflictPath(QStringLiteral("moddel.txt")), "modbase\n"),
          QStringLiteral("the conflict base files are written"));
    runGit(conflictRepository, { QStringLiteral("add"), QStringLiteral(".") });
    runGit(conflictRepository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("base") });
    runGit(conflictRepository,
           { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("other") });
    check(writeFile(conflictPath(QStringLiteral("both.txt")), "theirs\n") &&
              QFile::remove(conflictPath(QStringLiteral("moddel.txt"))),
          QStringLiteral("the other branch changes both files"));
    runGit(conflictRepository, { QStringLiteral("add"), QStringLiteral("-A") });
    runGit(conflictRepository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("other") });
    runGit(conflictRepository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    check(writeFile(conflictPath(QStringLiteral("both.txt")), "ours\n") &&
              writeFile(conflictPath(QStringLiteral("moddel.txt")), "ours-mod\n"),
          QStringLiteral("our branch changes both files"));
    runGit(conflictRepository, { QStringLiteral("add"), QStringLiteral("-A") });
    runGit(conflictRepository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("ours") });
    check(gitExitCode(conflictRepository, { QStringLiteral("merge"), QStringLiteral("other") }) != 0,
          QStringLiteral("the merge leaves unresolved conflicts"));

    QString conflictRoot;
    check(waitUntil(
              [service, &conflictRoot]()
    {
        for (const SuVcsRepository& repositoryInfo : service->repositories())
        {
            if (QFileInfo { repositoryInfo.root }.fileName() == QStringLiteral("conflict"))
            {
                conflictRoot = repositoryInfo.root;
                return true;
            }
        }
        return false;
    }),
          QStringLiteral("the conflict repository is discovered"));
    const QString conflictFile = QDir { conflictRoot }.filePath(QStringLiteral("both.txt"));
    check(waitUntil(
              [service, &conflictFile]()
    {
        SuVcsFileStatus status;
        return service->statusForPath(conflictFile, &status) && status.conflict;
    }),
          QStringLiteral("the conflict shows up in the status"));

    QModelIndex conflictRow;
    check(waitUntil(
              [changesModel, &conflictRow, &conflictFile]()
    {
        conflictRow = sourceIndexForFileInArea(*changesModel, conflictFile, SuVcsChangesArea::Conflict);
        return conflictRow.isValid();
    }),
          QStringLiteral("the conflict is a row in the Changes panel"));
    if (changesProxy && selection && conflictRow.isValid())
    {
        selection->select(changesProxy->mapFromSource(conflictRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        if (diffAction)
        {
            diffAction->trigger();
        }
    }
    check(waitUntil(
              [&window, &conflictFile]()
    {
        auto* candidate = diffView(&window, conflictFile);
        return candidate && !candidate->isLoading() && candidate->leftSide().revision == SuVcsRevision::Ours &&
               candidate->rightSide().revision == SuVcsRevision::Theirs && candidate->model() &&
               !candidate->model()->leftText().isEmpty();
    }),
          QStringLiteral("the conflict row opens an ours/theirs comparison"));
    auto* conflictDiff = diffView(&window, conflictFile);
    if (conflictDiff && conflictDiff->model())
    {
        check(conflictDiff->model()->leftText() == QStringLiteral("ours\n") &&
                  conflictDiff->model()->rightText() == QStringLiteral("theirs\n"),
              QStringLiteral("the conflict comparison shows both merge sides"));
        check(conflictDiff->windowTitle().contains(QStringLiteral("Conflict")),
              QStringLiteral("the conflict tab is named after the state; got: %1").arg(conflictDiff->windowTitle()));
    }

    // --- Settle the conflicts from the comparison and the panel ----------------------------
    auto* acceptTheirs = conflictDiff ? conflictDiff->acceptTheirsAction() : nullptr;
    check(acceptTheirs != nullptr && acceptTheirs->isVisible() && acceptTheirs->isEnabled(),
          QStringLiteral("the conflict comparison offers Accept Theirs"));
    if (acceptTheirs)
    {
        acceptTheirs->trigger();
    }
    check(waitUntil(
              [&conflictFile]()
    {
        QFile file { conflictFile };
        return file.open(QIODevice::ReadOnly) && file.readAll() == QByteArray { "theirs\n" };
    }),
          QStringLiteral("Accept Theirs writes their side to the working tree"));
    check(waitUntil(
              [changesModel, &conflictFile]()
    {
        return !sourceIndexForFileInArea(*changesModel, conflictFile, SuVcsChangesArea::Conflict).isValid();
    }),
          QStringLiteral("the resolved file leaves the Merge Conflicts group"));
    check(waitUntil(
              [&conflictRepository, &conflictFile]()
    {
        return gitOutput(conflictRepository, { QStringLiteral("ls-files"), QStringLiteral("-u"), QStringLiteral("--"),
                                               QFileInfo { conflictFile }.fileName() })
            .trimmed()
            .isEmpty();
    }),
          QStringLiteral("no unmerged entry remains for the accepted file"));
    check(conflictDiff && conflictDiff->messageText() == QStringLiteral("The conflict has been resolved."),
          QStringLiteral("the comparison confirms the resolution"));

    // The remaining conflict is edited by hand and marked resolved from the Changes panel.
    const QString moddelFile = QDir { conflictRoot }.filePath(QStringLiteral("moddel.txt"));
    check(writeFile(moddelFile, "manual resolution\n"), QStringLiteral("the remaining conflict is edited"));
    const QModelIndex moddelRow = sourceIndexForFileInArea(*changesModel, moddelFile, SuVcsChangesArea::Conflict);
    auto* markResolved = view->findChild<QAction*>(QStringLiteral("changesMarkResolved"));
    if (changesProxy && selection && markResolved && moddelRow.isValid())
    {
        selection->select(changesProxy->mapFromSource(moddelRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        check(markResolved->isEnabled(), QStringLiteral("the panel enables Mark Resolved for the conflict"));
        markResolved->trigger();
    }
    check(waitUntil(
              [&service, &moddelFile]()
    {
        SuVcsFileStatus status;
        return !service->statusForPath(moddelFile, &status) || !status.conflict;
    }),
          QStringLiteral("Mark Resolved clears the remaining conflict"));
    check(waitUntil(
              [&conflictRepository, &moddelFile]()
    {
        return gitOutput(conflictRepository,
                         { QStringLiteral("show"), QStringLiteral(":0:") + QFileInfo { moddelFile }.fileName() }) ==
               QStringLiteral("manual resolution\n");
    }),
          QStringLiteral("Mark Resolved stages the edited content"));

    // --- Hunk staging from the diff view ---------------------------------------------------
    const QString hunksRepository = QDir { temporary.path() }.filePath(QStringLiteral("hunks"));
    SuProject* hunksProject = projectCreator.create(QStringLiteral("hunks"), hunksRepository, &error);
    check(hunksProject != nullptr, QStringLiteral("the hunk project is created: %1").arg(error));
    if (hunksProject)
    {
        const auto [hunksAdded, hunksAddError] = SuProjectManager::instance()->add(hunksProject);
        check(hunksAdded, QStringLiteral("the hunk project is added: %1").arg(hunksAddError));
        if (!SuProjectManager::instance()->getByName(QStringLiteral("hunks"))->isOpened())
        {
            SuProjectManager::instance()->open(QStringLiteral("hunks"));
        }
    }
    check(initRepository(hunksRepository), QStringLiteral("the hunk repository is initialized"));
    const QString hunkFile = QDir { hunksRepository }.filePath(QStringLiteral("file.txt"));
    check(writeFile(hunkFile, "line1\nline2\nline3\nline4\nline5\nline6\nline7\nline8\nline9\nline10\n"),
          QStringLiteral("the hunk file is written"));
    runGit(hunksRepository, { QStringLiteral("add"), QStringLiteral("file.txt") });
    runGit(hunksRepository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("file") });
    check(writeFile(hunkFile, "LINE1\nline2\nline3\nline4\nline5\nline6\nline7\nline8\nLINE9\nline10\n"),
          QStringLiteral("two separated lines are edited"));
    check(waitUntil(
              [&service, &hunkFile]()
    {
        SuVcsFileStatus status;
        return service->statusForPath(hunkFile, &status) && status.unstaged == SuVcsChangeKind::Modified;
    }),
          QStringLiteral("the hunk file reaches the status"));

    QModelIndex hunkRow;
    check(waitUntil(
              [changesModel, &hunkRow, &hunkFile]()
    {
        hunkRow = sourceIndexForFileInArea(*changesModel, hunkFile, SuVcsChangesArea::Unstaged);
        return hunkRow.isValid();
    }),
          QStringLiteral("the hunk file is an unstaged row"));
    if (changesProxy && selection && hunkRow.isValid())
    {
        selection->select(changesProxy->mapFromSource(hunkRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        if (diffAction)
        {
            diffAction->trigger();
        }
    }
    const auto findHunkDiff = [&window, &hunkFile](SuVcsRevision leftRevision, SuVcsRevision rightRevision)
    {
        for (QcwView* candidate : window.allViews())
        {
            auto* diff = qobject_cast<SuVcsDiffView*>(candidate);
            if (diff && diff->leftSide().revision == leftRevision && diff->rightSide().revision == rightRevision &&
                QDir::cleanPath(diff->rightSide().path) == QDir::cleanPath(hunkFile))
            {
                return diff;
            }
        }
        return static_cast<SuVcsDiffView*>(nullptr);
    };
    check(waitUntil(
              [&findHunkDiff]()
    {
        auto* diff = findHunkDiff(SuVcsRevision::Index, SuVcsRevision::WorkTree);
        return diff && !diff->isLoading() && diff->model() && diff->model()->hunks().size() == 2;
    }),
          QStringLiteral("the unstaged comparison has two hunks"));
    auto* unstagedDiff = findHunkDiff(SuVcsRevision::Index, SuVcsRevision::WorkTree);
    if (unstagedDiff)
    {
        unstagedDiff->nextHunk();
    }
    check(unstagedDiff && unstagedDiff->currentHunk() == 0 && unstagedDiff->stageHunkAction() &&
              unstagedDiff->stageHunkAction()->isEnabled(),
          QStringLiteral("the first hunk is selected and stageable"));
    if (unstagedDiff && unstagedDiff->stageHunkAction())
    {
        unstagedDiff->stageHunkAction()->trigger();
    }
    check(waitUntil(
              [&hunksRepository, &hunkFile]()
    {
        return gitOutput(hunksRepository, { QStringLiteral("diff"), QStringLiteral("--cached"), QStringLiteral("--"),
                                            QFileInfo { hunkFile }.fileName() })
                   .contains(QStringLiteral("+LINE1")) &&
               !gitOutput(hunksRepository,
                          { QStringLiteral("diff"), QStringLiteral("--"), QFileInfo { hunkFile }.fileName() })
                    .contains(QStringLiteral("+LINE1"));
    }),
          QStringLiteral("Stage Hunk moves only the first hunk into the index"));

    QModelIndex stagedHunkRow;
    check(waitUntil(
              [changesModel, &stagedHunkRow, &hunkFile]()
    {
        stagedHunkRow = sourceIndexForFileInArea(*changesModel, hunkFile, SuVcsChangesArea::Staged);
        return stagedHunkRow.isValid();
    }),
          QStringLiteral("the staged hunk appears in the staged group"));
    if (changesProxy && selection && stagedHunkRow.isValid())
    {
        selection->select(changesProxy->mapFromSource(stagedHunkRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        if (diffAction)
        {
            diffAction->trigger();
        }
    }
    check(waitUntil(
              [&findHunkDiff]()
    {
        auto* diff = findHunkDiff(SuVcsRevision::Head, SuVcsRevision::Index);
        return diff && !diff->isLoading() && diff->model() && !diff->model()->hunks().isEmpty();
    }),
          QStringLiteral("the staged comparison shows the staged hunk"));
    auto* stagedDiff = findHunkDiff(SuVcsRevision::Head, SuVcsRevision::Index);
    if (stagedDiff)
    {
        stagedDiff->nextHunk();
    }
    check(stagedDiff && stagedDiff->currentHunk() == 0 && stagedDiff->unstageHunkAction() &&
              stagedDiff->unstageHunkAction()->isEnabled(),
          QStringLiteral("the staged hunk can be unstaged"));
    if (stagedDiff && stagedDiff->unstageHunkAction())
    {
        stagedDiff->unstageHunkAction()->trigger();
    }
    check(waitUntil(
              [&hunksRepository, &hunkFile]()
    {
        return gitOutput(hunksRepository, { QStringLiteral("diff"), QStringLiteral("--cached"), QStringLiteral("--"),
                                            QFileInfo { hunkFile }.fileName() })
                   .trimmed()
                   .isEmpty() &&
               gitOutput(hunksRepository,
                         { QStringLiteral("diff"), QStringLiteral("--"), QFileInfo { hunkFile }.fileName() })
                   .contains(QStringLiteral("+LINE9"));
    }),
          QStringLiteral("Unstage Hunk puts the index back while the working tree keeps both edits"));
    check(waitUntil(
              [&service, &hunkFile]()
    {
        SuVcsFileStatus status;
        return service->statusForPath(hunkFile, &status) && !status.hasStagedChange() &&
               status.unstaged == SuVcsChangeKind::Modified;
    }),
          QStringLiteral("Unstage Hunk clears the staged status before the command test"));

    // --- Vcs > Show Changes ----------------------------------------------------------------
    auto* windowCreator = pluginManager->getPluginT<SuWindowCreator>(QStringLiteral("gusu.SuCppWindow"));
    check(windowCreator != nullptr, QStringLiteral("the C++ window creator is registered"));
    if (windowCreator)
    {
        std::unique_ptr<SuWindow> menuWindow { windowCreator->create() };
        check(menuWindow != nullptr, QStringLiteral("a C++ window is created for the menu"));
        if (menuWindow)
        {
            menuWindow->setId(QStringLiteral("vcs-menu-test"));
            menuWindow->setupUi();
            menuWindow->show();
            menuWindow->activateWindow();
            QCoreApplication::processEvents();

            // The Navigate menu appends its two history lists when it opens; opening it must not
            // crash and must leave the lists as the last entries.
            if (QMenu* navigate = menuWindow->menu(QString(SuNavigateActionIds::NavigateMenu)))
            {
                // The common commands come from SuWindow; SuCppWindow only slots its
                // C++-specific Switch Header/Source between Go to Line and Back.
                QAction* goToLine = menuWindow->commandAction(QString(SuNavigateActionIds::GoToLine));
                QAction* switchHeader = menuWindow->commandAction(QString(SuNavigateActionIds::SwitchHeaderSource));
                QAction* back = menuWindow->commandAction(QString(SuNavigateActionIds::Back));
                check(switchHeader != nullptr && navigate->actions().contains(switchHeader),
                      QStringLiteral("the C++ window adds Switch Header/Source to the base Navigate menu"));
                if (goToLine && switchHeader && back)
                {
                    const int goToLineIndex = navigate->actions().indexOf(goToLine);
                    const int switchIndex = navigate->actions().indexOf(switchHeader);
                    const int backIndex = navigate->actions().indexOf(back);
                    check(goToLineIndex >= 0 && switchIndex > goToLineIndex && backIndex > switchIndex,
                          QStringLiteral("Switch Header/Source stays between Go to Line and Back"));
                }
                auto* vcsMenu = menuWindow->menu(QString(SuVcsActionIds::VcsMenu));
                check(vcsMenu != nullptr, QStringLiteral("the C++ window still exposes the base Vcs menu"));
                auto* buildMenu = menuWindow->menu(QString(SuCppWindowActionIds::BuildMenu));
                auto* runMenu = menuWindow->menu(QString(SuCppWindowActionIds::RunMenu));
                if (buildMenu && runMenu && vcsMenu)
                {
                    const auto menuIndex = [&menuWindow](QMenu* menu)
                    {
                        return menuWindow->menuBar()->actions().indexOf(menu->menuAction());
                    };
                    check(menuIndex(buildMenu) < menuIndex(runMenu) && menuIndex(runMenu) < menuIndex(navigate) &&
                              menuIndex(navigate) < menuIndex(vcsMenu),
                          QStringLiteral("Build/Run are inserted before the base Navigate/Vcs menus"));
                }

                navigate->popup(QPoint(0, 0));
                QCoreApplication::processEvents();
                const QList<QAction*> entries = navigate->actions();
                check(!entries.isEmpty(), QStringLiteral("the Navigate menu has entries"));
                check(!entries.isEmpty() && entries.constLast()->text().contains(QStringLiteral("Edit")),
                      QStringLiteral("the recent-edit list is the last Navigate entry"));
                navigate->hide();
            }
            else
            {
                check(false, QStringLiteral("the C++ window has a Navigate menu"));
            }

            // The main tool bar is a fixed window-level strip; its entries are the window's own
            // command actions, so a missing entry means a command that never got registered.
            auto* mainToolBar = menuWindow->findChild<QToolBar*>(QStringLiteral("mainToolBar"));
            check(mainToolBar != nullptr, QStringLiteral("the C++ window has a main tool bar"));
            if (mainToolBar)
            {
                check(menuWindow->toolBarArea(mainToolBar) == Qt::TopToolBarArea,
                      QStringLiteral("the main tool bar sits in the top area"));
                const auto hasCommand = [mainToolBar, &menuWindow](const QString& commandId)
                {
                    QAction* action = menuWindow->commandAction(commandId);
                    if (!action || !menuWindow)
                    {
                        return false;
                    }
                    if (mainToolBar->actions().contains(action))
                    {
                        return true;
                    }
                    // A history entry sits on a QToolButton with a dropdown menu, so the action is
                    // the button's default action rather than a plain tool bar action.
                    for (auto* button : mainToolBar->findChildren<QToolButton*>())
                    {
                        if (button->defaultAction() == action)
                        {
                            return true;
                        }
                    }
                    return false;
                };
                check(hasCommand(QString(QcwWindowActionIds::ActionSave)),
                      QStringLiteral("the main tool bar has Save"));
                check(hasCommand(QString(QcwWindowActionIds::ActionSaveAll)),
                      QStringLiteral("the main tool bar has Save All"));
                check(hasCommand(QString(SuBuildActionIds::Build)), QStringLiteral("the main tool bar has Build"));
                check(hasCommand(QString(SuEditorActionIds::FindReferences)),
                      QStringLiteral("the main tool bar has Find References"));
                check(hasCommand(QString(SuEditorActionIds::ToggleVimMode)),
                      QStringLiteral("the main tool bar has Vim Mode"));
                check(hasCommand(QString(SuEditorActionIds::ToggleWhitespace)),
                      QStringLiteral("the main tool bar has Show Whitespace"));
                check(hasCommand(QString(SuEditorActionIds::ToggleWordWrap)),
                      QStringLiteral("the main tool bar has Word Wrap"));
                check(hasCommand(QString(SuNavigateActionIds::Back)),
                      QStringLiteral("the main tool bar has Navigate Back"));
                QAction* buildSettings = menuWindow->commandAction(QString(SuBuildActionIds::Settings));
                check(buildSettings != nullptr && mainToolBar->actions().contains(buildSettings),
                      QStringLiteral("Build Settings is a real command on the main tool bar"));
                check(buildSettings != nullptr && buildSettings->isEnabled(),
                      QStringLiteral("Build Settings is enabled while a project is open"));
                auto* configurationCombo =
                    mainToolBar->findChild<QComboBox*>(QStringLiteral("mainToolBarBuildConfiguration"));
                check(configurationCombo != nullptr,
                      QStringLiteral("the main tool bar shows the active build configuration"));

                // QCW re-syncs every command action's icon from the catalogue on commandsChanged.
                // The main tool bar's glyphs must therefore live in the catalogue, or one
                // command registration blanks the buttons (Build/References/Find in Files).
                const auto cataloguedIcon = [](const QString& commandId)
                {
                    const auto info = commandRegistry->command(commandId);
                    return info && !info->icon.isNull();
                };
                check(cataloguedIcon(QString(SuBuildActionIds::Build)) &&
                          cataloguedIcon(QString(SuEditorActionIds::FindReferences)) &&
                          cataloguedIcon(QString(SuWindowActionIds::FindInFiles)),
                      QStringLiteral("main tool bar glyphs live in the command catalogue"));

                auto* buildButton = menuWindow->commandAction(QString(SuBuildActionIds::Build));
                auto* referencesButton = menuWindow->commandAction(QString(SuEditorActionIds::FindReferences));
                auto* findFilesButton = menuWindow->commandAction(QString(SuWindowActionIds::FindInFiles));
                check(buildButton && !buildButton->icon().isNull() && referencesButton &&
                          !referencesButton->icon().isNull() && findFilesButton && !findFilesButton->icon().isNull(),
                      QStringLiteral("Build / Find References / Find in Files keep their tool bar icons"));

                // A re-registration (language change, plugin update) must not blank them.
                if (const auto referencesInfo = commandRegistry->command(QString(SuEditorActionIds::FindReferences)))
                {
                    QcwCommandInfo changed = *referencesInfo;
                    changed.label = changed.label + QLatin1Char(' ');
                    commandRegistry->registerCommand(changed);
                    commandRegistry->registerCommand(*referencesInfo);
                    QCoreApplication::processEvents();
                }
                check(buildButton && !buildButton->icon().isNull() && referencesButton &&
                          !referencesButton->icon().isNull() && findFilesButton && !findFilesButton->icon().isNull(),
                      QStringLiteral("a command re-registration keeps the tool bar icons"));

                QAction* vimAction = menuWindow->commandAction(QString(SuEditorActionIds::ToggleVimMode));
                check(vimAction != nullptr && vimAction->isCheckable(),
                      QStringLiteral("Vim Mode is a checkable action"));
                check(vimAction != nullptr && !vimAction->icon().isNull() && !vimAction->icon().pixmap(16, 16).isNull(),
                      QStringLiteral("Vim Mode has a rendered icon"));
                QMenu* editMenu = menuWindow->menu(QString(QcwWindowActionIds::MenuEdit));
                check(editMenu != nullptr && vimAction != nullptr && editMenu->actions().contains(vimAction),
                      QStringLiteral("Vim Mode is in the Edit menu"));
                if (vimAction)
                {
                    const bool oldVim = SuEditorSettings::load().vim;
                    check(vimAction->isChecked() == oldVim, QStringLiteral("Vim Mode starts in sync with the setting"));
                    vimAction->trigger();
                    check(SuEditorSettings::load().vim != oldVim && vimAction->isChecked() == !oldVim,
                          QStringLiteral("Vim Mode toggles the editor setting"));
                    vimAction->trigger();
                    check(SuEditorSettings::load().vim == oldVim && vimAction->isChecked() == oldVim,
                          QStringLiteral("Vim Mode toggles the setting back"));
                    SuEditorSettings external = SuEditorSettings::load();
                    external.vim = !oldVim;
                    SuEditorSettings::save(external);
                    SuEditorSettings::publishChanged();
                    QCoreApplication::processEvents();
                    check(vimAction->isChecked() == !oldVim,
                          QStringLiteral("Vim Mode follows a Preferences/settings change"));
                    external.vim = oldVim;
                    SuEditorSettings::save(external);
                    SuEditorSettings::publishChanged();
                    QCoreApplication::processEvents();
                    check(vimAction->isChecked() == oldVim,
                          QStringLiteral("Vim Mode follows the settings change back"));
                }

                QAction* whitespaceAction =
                    menuWindow->commandAction(QString(SuEditorActionIds::ToggleWhitespace));
                check(whitespaceAction != nullptr && whitespaceAction->isCheckable(),
                      QStringLiteral("Show Whitespace is a checkable action"));
                check(whitespaceAction != nullptr && !whitespaceAction->icon().isNull() &&
                          !whitespaceAction->icon().pixmap(16, 16).isNull(),
                      QStringLiteral("Show Whitespace has a rendered icon"));
                check(editMenu != nullptr && whitespaceAction != nullptr &&
                          editMenu->actions().contains(whitespaceAction),
                      QStringLiteral("Show Whitespace is in the Edit menu"));
                if (whitespaceAction)
                {
                    const bool oldWhitespace = SuEditorSettings::load().showWhitespace;
                    check(whitespaceAction->isChecked() == oldWhitespace,
                          QStringLiteral("Show Whitespace starts in sync with the setting"));
                    whitespaceAction->trigger();
                    check(SuEditorSettings::load().showWhitespace != oldWhitespace &&
                              whitespaceAction->isChecked() == !oldWhitespace,
                          QStringLiteral("Show Whitespace toggles the editor setting"));
                    whitespaceAction->trigger();
                    check(SuEditorSettings::load().showWhitespace == oldWhitespace &&
                              whitespaceAction->isChecked() == oldWhitespace,
                          QStringLiteral("Show Whitespace toggles the setting back"));
                    SuEditorSettings external = SuEditorSettings::load();
                    external.showWhitespace = !oldWhitespace;
                    SuEditorSettings::save(external);
                    SuEditorSettings::publishChanged();
                    QCoreApplication::processEvents();
                    check(whitespaceAction->isChecked() == !oldWhitespace,
                          QStringLiteral("Show Whitespace follows a Preferences/settings change"));
                    external.showWhitespace = oldWhitespace;
                    SuEditorSettings::save(external);
                    SuEditorSettings::publishChanged();
                    QCoreApplication::processEvents();
                    check(whitespaceAction->isChecked() == oldWhitespace,
                          QStringLiteral("Show Whitespace follows the settings change back"));
                }

                QAction* wordWrapAction =
                    menuWindow->commandAction(QString(SuEditorActionIds::ToggleWordWrap));
                check(wordWrapAction != nullptr && wordWrapAction->isCheckable(),
                      QStringLiteral("Word Wrap is a checkable action"));
                check(wordWrapAction != nullptr && !wordWrapAction->icon().isNull() &&
                          !wordWrapAction->icon().pixmap(16, 16).isNull(),
                      QStringLiteral("Word Wrap has a rendered icon"));
                check(editMenu != nullptr && wordWrapAction != nullptr &&
                          editMenu->actions().contains(wordWrapAction),
                      QStringLiteral("Word Wrap is in the Edit menu"));
                if (wordWrapAction)
                {
                    const bool oldWrap = SuEditorSettings::load().wordWrap;
                    check(wordWrapAction->isChecked() == oldWrap,
                          QStringLiteral("Word Wrap starts in sync with the setting"));
                    wordWrapAction->trigger();
                    check(SuEditorSettings::load().wordWrap != oldWrap &&
                              wordWrapAction->isChecked() == !oldWrap,
                          QStringLiteral("Word Wrap toggles the editor setting"));
                    wordWrapAction->trigger();
                    check(SuEditorSettings::load().wordWrap == oldWrap &&
                              wordWrapAction->isChecked() == oldWrap,
                          QStringLiteral("Word Wrap toggles the setting back"));
                }
            }

            auto* panel = menuWindow->viewOfType(QString(SuVcsViewTypes::Changes));
            check(panel != nullptr, QStringLiteral("the C++ window has a Changes panel"));
            QWidget* ancestor = panel ? panel->parentWidget() : nullptr;
            while (ancestor && !qobject_cast<QcwTabFolder*>(ancestor))
            {
                ancestor = ancestor->parentWidget();
            }
            auto* folder = qobject_cast<QcwTabFolder*>(ancestor);
            check(folder != nullptr, QStringLiteral("the Changes panel lives in a tab folder"));
            auto* problems = menuWindow->viewOfType(QString(SuProblemsTypes::Problems));
            if (folder && problems)
            {
                const int problemsIndex = folder->indexOf(problems);
                if (problemsIndex >= 0)
                {
                    folder->setCurrentIndex(problemsIndex);
                }
            }
            check(folder && panel && folder->currentWidget() != panel,
                  QStringLiteral("the panel starts behind another bottom tab"));
            check(menuWindow->executeCommand(QString(SuVcsActionIds::ShowChanges)),
                  QStringLiteral("Vcs > Show Changes executes"));
            QCoreApplication::processEvents();
            check(folder && panel && folder->currentWidget() == panel,
                  QStringLiteral("Show Changes brings the panel back to the front"));

            // File-level VCS commands act on the current editor.
            auto* editors = SuServices::get<SuEditorService>();
            SuEditor* commandEditor = editors ? editors->openFile(menuWindow.get(), hunkFile) : nullptr;
            check(commandEditor != nullptr, QStringLiteral("the command test editor opens"));
            if (commandEditor)
            {
                commandEditor->focusEditor();
                QCoreApplication::processEvents();
                menuWindow->activateWindow();
                commandEditor->focusEditor();
                QCoreApplication::processEvents();
                check(menuWindow->currentView() == commandEditor,
                      QStringLiteral("the editor is the current view for the Vcs menu"));
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::DiffFile)),
                      QStringLiteral("Diff File is enabled for a changed file in the editor"));
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::StageFile)),
                      QStringLiteral("Stage File is enabled for an unstaged file"));
                check(menuWindow->executeCommand(QString(SuVcsActionIds::StageFile)),
                      QStringLiteral("Stage File executes"));
                check(waitUntil(
                          [&service, &hunkFile]()
                {
                    SuVcsFileStatus status;
                    return service->statusForPath(hunkFile, &status) && status.hasStagedChange() &&
                           !status.hasUnstagedChange();
                }),
                      QStringLiteral("Stage File stages the editor's file and leaves nothing unstaged"));
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::UnstageFile)),
                      QStringLiteral("Unstage File is enabled once the file is staged"));
                bool unstageFinished = false;
                QString unstageError;
                const auto unstageConnection =
                    QObject::connect(service, &SuVcsService::operationFinished, menuWindow.get(),
                                     [&unstageFinished, &unstageError](const SuVcsOperationResult& result)
                {
                    if (result.kind != SuVcsOperationKind::Unstage)
                    {
                        return;
                    }
                    unstageFinished = true;
                    if (!result.success && !result.canceled)
                    {
                        unstageError = result.error;
                    }
                });
                check(menuWindow->executeCommand(QString(SuVcsActionIds::UnstageFile)),
                      QStringLiteral("Unstage File executes"));
                const bool unstageReported = waitUntil(
                    [&unstageFinished]()
                {
                    return unstageFinished;
                }, 20000);
                check(unstageReported,
                      QStringLiteral("Unstage File reports completion; result=%1").arg(unstageError));
                check(waitUntil(
                          [&service, &hunkFile]()
                {
                    SuVcsFileStatus status;
                    return service->statusForPath(hunkFile, &status) && !status.hasStagedChange() &&
                           status.unstaged == SuVcsChangeKind::Modified;
                }, 20000),
                      QStringLiteral("Unstage File un-stages the editor's file; result=%1").arg(unstageError));
                QObject::disconnect(unstageConnection);
                check(menuWindow->executeCommand(QString(SuVcsActionIds::DiffFile)),
                      QStringLiteral("Diff File executes"));
                check(waitUntil(
                          [&findHunkDiff]()
                {
                    auto* diff = findHunkDiff(SuVcsRevision::Index, SuVcsRevision::WorkTree);
                    return diff && !diff->isLoading();
                }),
                      QStringLiteral("Diff File opens the editor's comparison"));

                // Revert asks for confirmation; accept the dialog from a timer.
                QTimer::singleShot(100, []
                {
                    auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                    if (!box)
                    {
                        return;
                    }
                    for (QAbstractButton* button : box->buttons())
                    {
                        if (button->text().contains(QStringLiteral("Revert")))
                        {
                            button->click();
                            return;
                        }
                    }
                });
                check(menuWindow->executeCommand(QString(SuVcsActionIds::RevertFile)),
                      QStringLiteral("Revert File executes after confirmation"));
                check(waitUntil(
                          [&service, &hunkFile]()
                {
                    SuVcsFileStatus status;
                    return !service->statusForPath(hunkFile, &status);
                }),
                      QStringLiteral("Revert File restores the editor's file"));

                // The editor's context menu carries the same actions under Git.
                auto* commandViewer = commandEditor->findChild<SuPlainTextViewer*>();
                check(commandViewer != nullptr, QStringLiteral("the command editor has a viewer"));
                auto* commandTextEditor = qobject_cast<SuTextEditor*>(commandEditor);
                QMenu* contextMenu = commandTextEditor ? commandTextEditor->createContextMenu() : nullptr;
                QMenu* gitMenu = nullptr;
                for (QAction* action : contextMenu ? contextMenu->actions() : QList<QAction*> {})
                {
                    if (action->menu() && action->menu()->title().remove(QLatin1Char('&')) == QStringLiteral("Git"))
                    {
                        gitMenu = action->menu();
                    }
                }
                {
                    QStringList debugNames;
                    for (QAction* action : gitMenu ? gitMenu->actions() : QList<QAction*> {})
                    {
                        debugNames.append(action->text());
                    }
                    QTextStream { stdout }
                        << "DEBUG pre-annotate annotations: "
                        << (commandViewer ? commandViewer->inlineAnnotations(QStringLiteral("vcs")).size() : -1)
                        << " actions: " << debugNames.join(QLatin1Char('|')) << "\n";
                }
                check(gitMenu != nullptr && gitMenu->actions().size() == 6,
                      QStringLiteral("the editor context menu has a six-action Git submenu; got %1")
                          .arg(gitMenu ? gitMenu->actions().size() : -1));
                delete contextMenu;

                // Log fills the window's History view (a docked view, not a dialog).
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::LogFile)),
                      QStringLiteral("Log File is enabled for a repository file"));
                QcwView* historyView = menuWindow->viewOfType(QString(SuVcsViewTypes::History));
                auto* history = qobject_cast<SuVcsHistoryTarget*>(historyView);
                check(history != nullptr && historyView != nullptr, QStringLiteral("the window has a History view"));
                auto* historyTable =
                    historyView ? historyView->findChild<QTableView*>(QStringLiteral("tableView")) : nullptr;
                auto* historyFiles =
                    historyView ? historyView->findChild<QcwTreeView*>(QStringLiteral("historyFiles")) : nullptr;
                auto* historyHeader =
                    historyView ? historyView->findChild<QLabel*>(QStringLiteral("historyHeader")) : nullptr;
                auto* historyDiff =
                    historyView ? historyView->findChild<SuVcsDiffView*>(QStringLiteral("historyDiff")) : nullptr;
                const auto historyAction = [historyView](const char* name)
                {
                    return historyView ? historyView->findChild<QAction*>(QLatin1String(name)) : nullptr;
                };
                const auto commitRows = [historyTable]()
                {
                    return historyTable && historyTable->model() ? historyTable->model()->rowCount() : 0;
                };
                const auto commitText = [historyTable](int row, int column)
                {
                    return historyTable && historyTable->model() ?
                               historyTable->model()->index(row, column).data().toString() :
                               QString {};
                };
                const auto fileRows = [historyFiles]()
                {
                    return historyFiles && historyFiles->model() ? historyFiles->model()->rowCount() : 0;
                };
                const auto fileText = [historyFiles](int row, int column)
                {
                    return historyFiles && historyFiles->model() ?
                               historyFiles->model()->index(row, column).data().toString() :
                               QString {};
                };
                const auto commitIdAt = [historyTable](int row)
                {
                    if (!historyTable || !historyTable->model())
                    {
                        return QString {};
                    }
                    static const QRegularExpression pattern(QStringLiteral("commit ([0-9a-f]{7,64})"));
                    const auto match =
                        pattern.match(historyTable->model()->index(row, 0).data(Qt::ToolTipRole).toString());
                    return match.hasMatch() ? match.captured(1) : QString {};
                };
                const auto currentCommitId = [historyTable, &commitIdAt]()
                {
                    if (!historyTable || !historyTable->currentIndex().isValid())
                    {
                        return QString {};
                    }
                    return commitIdAt(historyTable->currentIndex().row());
                };
                if (history && historyView)
                {
                    check(commitRows() == 0, QStringLiteral("the History view has no target before Log"));
                    check(menuWindow->executeCommand(QString(SuVcsActionIds::LogFile)),
                          QStringLiteral("Log File executes"));
                    check(waitUntil(
                              [&commitRows]()
                    {
                        return commitRows() > 0;
                    }),
                          QStringLiteral("the History view lists the file's commit"));
                    check(commitText(0, 1) == QStringLiteral("file"),
                          QStringLiteral("the History view shows the commit subject"));
                    check(historyHeader && historyHeader->text().contains(QStringLiteral("file.txt")),
                          QStringLiteral("the History header names the file"));
                    check(historyTable && historyTable->model() &&
                              historyTable->model()
                                  ->index(0, 0)
                                  .data(Qt::ToolTipRole)
                                  .toString()
                                  .contains(QStringLiteral("Committer:")),
                          QStringLiteral("the commit id tooltip shows the commit metadata"));
                    check(waitUntil(
                              [&fileRows, &historyDiff]()
                    {
                        return fileRows() > 0 && historyDiff && historyDiff->model() != nullptr &&
                               !historyDiff->isLoading();
                    }),
                          QStringLiteral("the History view loads the selected commit's file and diff"));
                    if (fileRows() > 0)
                    {
                        check(fileText(0, 0) == QStringLiteral("A  file.txt"),
                              QStringLiteral("the History file pane lists the added file with its status letter"));
                    }
                    check(historyDiff && historyDiff->leftSide().revision == SuVcsRevision::Empty,
                          QStringLiteral("the root-side file diff starts from Empty"));
                    check(historyDiff && historyDiff->layout() == SuDiffView::Layout::Unified &&
                              historyDiff->isCompactMode(),
                          QStringLiteral("the History diff starts unified and collapsed"));
                    auto* unifiedDiff = historyView->findChild<QAction*>(QStringLiteral("historyUnifiedDiff"));
                    auto* collapseUnchanged =
                        historyView->findChild<QAction*>(QStringLiteral("historyCollapseUnchanged"));
                    check(unifiedDiff && unifiedDiff->isChecked() && collapseUnchanged &&
                              collapseUnchanged->isChecked(),
                          QStringLiteral("the History toolbar toggles mirror the compact diff"));
                    check(historyDiff && historyDiff->model() &&
                              historyDiff->model()->rightText().contains(QStringLiteral("line1")),
                          QStringLiteral("the History diff shows the committed text"));

                    // The real window path: right-clicking the files row opens the popup
                    // without crashing (the menu used to be parented to the view).
                    bool filesPopupSeen = false;
                    QTimer popupCloser;
                    popupCloser.setInterval(20);
                    QObject::connect(&popupCloser, &QTimer::timeout, [&filesPopupSeen, &popupCloser]()
                    {
                        if (QWidget* popup = QApplication::activePopupWidget())
                        {
                            filesPopupSeen = true;
                            popup->close();
                            popupCloser.stop();
                        }
                    });
                    popupCloser.start();
                    if (historyFiles && historyFiles->model() && historyFiles->model()->rowCount() > 0)
                    {
                        const QModelIndex row = historyFiles->model()->index(0, 0);
                        const QPoint position = historyFiles->visualRect(row).center();
                        QContextMenuEvent event { QContextMenuEvent::Mouse, position,
                                                  historyFiles->viewport()->mapToGlobal(position) };
                        QApplication::sendEvent(historyFiles->viewport(), &event);
                    }
                    popupCloser.stop();
                    QCoreApplication::processEvents();
                    check(filesPopupSeen,
                          QStringLiteral("right-clicking the History files row opens the context menu"));
                    QWidget* historyAncestor = historyView->parentWidget();
                    while (historyAncestor && !qobject_cast<QcwTabFolder*>(historyAncestor))
                    {
                        historyAncestor = historyAncestor->parentWidget();
                    }
                    auto* historyFolder = qobject_cast<QcwTabFolder*>(historyAncestor);
                    check(historyFolder && historyFolder->currentWidget() == historyView,
                          QStringLiteral("Log reveals the History view in its bottom folder"));
                    check(menuWindow->findChild<QWidget*>(QStringLiteral("vcsLogDialog")) == nullptr,
                          QStringLiteral("Log no longer opens the old dialog"));

                    // The two history comparisons open standalone diff tabs.
                    const auto findHistoryDiff =
                        [&menuWindow, &hunkFile](SuVcsRevision leftRevision, SuVcsRevision rightRevision)
                    {
                        for (QcwView* candidate : menuWindow->allViews())
                        {
                            auto* diff = qobject_cast<SuVcsDiffView*>(candidate);
                            if (diff && diff->leftSide().revision == leftRevision &&
                                diff->rightSide().revision == rightRevision &&
                                QDir::cleanPath(diff->rightSide().path) == QDir::cleanPath(hunkFile))
                            {
                                return diff;
                            }
                        }
                        return static_cast<SuVcsDiffView*>(nullptr);
                    };

                    auto* comparePrevious = historyAction("historyComparePrevious");
                    auto* compareWorking = historyAction("historyCompareWorking");
                    check(comparePrevious && compareWorking && comparePrevious->isEnabled() &&
                              compareWorking->isEnabled(),
                          QStringLiteral("the History view enables both comparison actions"));
                    const QString historyCommit = currentCommitId();
                    comparePrevious->trigger();
                    check(waitUntil(
                              [&findHistoryDiff]()
                    {
                        auto* diff = findHistoryDiff(SuVcsRevision::Empty, SuVcsRevision::Commit);
                        return diff && !diff->isLoading() && diff->model() != nullptr;
                    }),
                          QStringLiteral("Compare With Previous Version opens a standalone diff"));
                    auto* previousDiff = findHistoryDiff(SuVcsRevision::Empty, SuVcsRevision::Commit);
                    check(previousDiff && previousDiff->rightSide().revisionId == historyCommit &&
                              previousDiff->leftSide().path.isEmpty() && previousDiff->stageAction() &&
                              !previousDiff->stageAction()->isEnabled(),
                          QStringLiteral("the previous-version diff compares Empty with the commit and is read-only"));
                    check(previousDiff && previousDiff->model() &&
                              previousDiff->model()->rightText().contains(QStringLiteral("line1")),
                          QStringLiteral("the previous-version diff shows the committed text"));

                    compareWorking->trigger();
                    check(waitUntil(
                              [&findHistoryDiff]()
                    {
                        auto* diff = findHistoryDiff(SuVcsRevision::Commit, SuVcsRevision::WorkTree);
                        return diff && !diff->isLoading() && diff->model() != nullptr;
                    }),
                          QStringLiteral("Compare With Working Tree opens a standalone diff"));
                    auto* workingDiff = findHistoryDiff(SuVcsRevision::Commit, SuVcsRevision::WorkTree);
                    check(workingDiff && workingDiff->leftSide().revisionId == historyCommit &&
                              workingDiff->stageAction() && !workingDiff->stageAction()->isEnabled(),
                          QStringLiteral("the working-tree diff is read-only for history"));
                    check(workingDiff && workingDiff->model() &&
                              workingDiff->model()->rightText().contains(QStringLiteral("line1")),
                          QStringLiteral("the working-tree diff reads the file on disk"));

                    // Open This Version opens the commit content in a read-only editor tab
                    // with a pseudo path and a [<short id>] badge.
                    auto* editorService = SuServices::get<SuEditorService>();
                    auto* openVersion = historyAction("historyOpenThisVersion");
                    check(editorService && openVersion && openVersion->isEnabled(),
                          QStringLiteral("Open This Version is enabled for the History file"));
                    if (openVersion)
                    {
                        openVersion->trigger();
                    }
                    SuEditor* snapshotEditor = nullptr;
                    check(waitUntil(
                              [&editorService, &historyCommit, &snapshotEditor]()
                    {
                        if (!editorService)
                        {
                            return false;
                        }
                        for (SuEditor* editor : editorService->openEditors())
                        {
                            if (editor->filePath().contains(QStringLiteral(".gusu-history-%1").arg(historyCommit)))
                            {
                                snapshotEditor = editor;
                                return true;
                            }
                        }
                        return false;
                    }),
                          QStringLiteral("Open This Version opens a read-only snapshot editor"));
                    const QString historyShort = historyCommit.left(7);
                    check(snapshotEditor && snapshotEditor->isReadOnly() &&
                              snapshotEditor->text().contains(QStringLiteral("line1")),
                          QStringLiteral("the snapshot editor holds the commit's text and is read-only"));
                    check(snapshotEditor &&
                              snapshotEditor->windowTitle().contains(historyShort + QStringLiteral("/file.txt")),
                          QStringLiteral("the snapshot editor tab is titled <short-sha>/<file>; got: %1")
                              .arg(snapshotEditor ? snapshotEditor->windowTitle() : QString()));
                    check(editorService && editorService->editorForFile(hunkFile) != snapshotEditor,
                          QStringLiteral("the snapshot editor does not replace the worktree editor"));

                    // Leave the worktree editor current for the Annotate checks below.
                    if (snapshotEditor && editorService)
                    {
                        editorService->closeEditorsUnder({ snapshotEditor->filePath() });
                    }
                    if (editorService)
                    {
                        editorService->openFile(menuWindow.get(), hunkFile);
                    }
                    QCoreApplication::processEvents();

                    check(menuWindow->executeCommand(QString(SuVcsActionIds::LogFile)) &&
                              menuWindow->viewOfType(QString(SuVcsViewTypes::History)) == historyView,
                          QStringLiteral("a second Log reuses the same History view"));

                    // Repository History has no file path and lists HEAD's commits.
                    check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::RepositoryHistory)),
                          QStringLiteral("Repository History is enabled in a repository"));
                    check(menuWindow->executeCommand(QString(SuVcsActionIds::RepositoryHistory)),
                          QStringLiteral("Repository History executes"));
                    check(history->path().isEmpty(),
                          QStringLiteral("Repository History targets the repository, not a file"));
                    check(waitUntil(
                              [&commitRows]()
                    {
                        return commitRows() > 0;
                    }),
                          QStringLiteral("the repository history fills the commit table"));
                    check(historyHeader && historyHeader->text().contains(QStringLiteral("Repository")),
                          QStringLiteral("the repository-history header says Repository; got: %1")
                              .arg(historyHeader ? historyHeader->text() : QString()));

                    auto* createTag = historyAction("historyCreateTag");
                    check(createTag && createTag->isEnabled() && !currentCommitId().isEmpty(),
                          QStringLiteral("Create Tag is enabled with a selected repository commit"));
                    // Create Tag... asks for a name and creates a lightweight tag at the
                    // selected commit through the real service.
                    QTimer::singleShot(100, []()
                    {
                        auto* input = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
                        if (input)
                        {
                            input->setTextValue(QStringLiteral("plugin-tag"));
                            input->accept();
                        }
                    });
                    if (createTag)
                    {
                        createTag->trigger();
                    }
                    check(waitUntil(
                              [history]()
                    {
                        return gitOutput(history->repositoryRoot(), { QStringLiteral("tag"), QStringLiteral("--list"),
                                                                      QStringLiteral("plugin-tag") })
                                   .trimmed() == QStringLiteral("plugin-tag");
                    }),
                          QStringLiteral("Create Tag creates a lightweight tag at the selected commit"));

                    // Leave the view on the file target so the file-level commands below still
                    // see a path (the repository mode deliberately has none).
                    history->setTarget(history->repositoryRoot(), hunkFile);
                }

                // Annotate fills the editor gutter with per-line blame information.
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::AnnotateFile)),
                      QStringLiteral("Annotate File is enabled for a repository file"));
                check(menuWindow->executeCommand(QString(SuVcsActionIds::AnnotateFile)),
                      QStringLiteral("Annotate File executes"));
                QHash<int, SuInlineAnnotation> annotations;
                check(waitUntil(
                          [&commandViewer, &annotations]()
                {
                    if (!commandViewer)
                    {
                        return false;
                    }
                    annotations = commandViewer->inlineAnnotations(QStringLiteral("vcs"));
                    return !annotations.isEmpty();
                }),
                      QStringLiteral("the editor receives the blame annotations"));
                if (!annotations.isEmpty())
                {
                    check(annotations.value(0).text.contains(QStringLiteral("Gusu Test")),
                          QStringLiteral("the annotation names the commit author; got: %1")
                              .arg(annotations.value(0).text));
                    check(annotations.value(0).text.contains(QStringLiteral(":")),
                          QStringLiteral("the annotation carries the time of day; got: %1")
                              .arg(annotations.value(0).text));
                    check(annotations.value(0).toolTip.contains(QStringLiteral("Commit:")),
                          QStringLiteral("the annotation tooltip carries the commit details"));
                }

                // The editor context menu shows Hide Annotations at the top level while the
                // column is visible.
                QMenu* annotatedMenu = commandTextEditor ? commandTextEditor->createContextMenu() : nullptr;
                QAction* hideAnnotations = nullptr;
                for (QAction* action : annotatedMenu ? annotatedMenu->actions() : QList<QAction*> {})
                {
                    if (action->text().remove(QLatin1Char('&')) == QStringLiteral("Hide Annotations"))
                    {
                        hideAnnotations = action;
                    }
                }
                check(hideAnnotations != nullptr, QStringLiteral("the editor menu adds Hide Annotations"));

                QAction* showCommitAction = nullptr;
                for (QAction* action : annotatedMenu ? annotatedMenu->actions() : QList<QAction*> {})
                {
                    if (action->text().remove(QLatin1Char('&')) == QStringLiteral("Show Annotating Commit in History"))
                    {
                        showCommitAction = action;
                    }
                }
                check(showCommitAction != nullptr,
                      QStringLiteral("the editor menu offers Show Annotating Commit in History"));
                QcwView* annotatedHistoryView = menuWindow->viewOfType(QString(SuVcsViewTypes::History));
                auto* annotatedHistoryTable =
                    annotatedHistoryView ? annotatedHistoryView->findChild<QTableView*>(QStringLiteral("tableView")) :
                                           nullptr;
                if (showCommitAction && annotatedHistoryTable && commandViewer && !annotations.isEmpty())
                {
                    int annotatedBlock = -1;
                    QString annotatedCommit;
                    for (auto it = annotations.constBegin(); it != annotations.constEnd(); ++it)
                    {
                        for (const QString& line : it->toolTip.split(QLatin1Char('\n')))
                        {
                            if (line.startsWith(QStringLiteral("Commit: ")))
                            {
                                const QString id = line.mid(8).trimmed();
                                if (!id.startsWith(QStringLiteral("0000000")))
                                {
                                    annotatedBlock = it.key();
                                    annotatedCommit = id;
                                }
                                break;
                            }
                        }
                        if (annotatedBlock >= 0)
                        {
                            break;
                        }
                    }
                    check(annotatedBlock >= 0 && !annotatedCommit.isEmpty(),
                          QStringLiteral("a committed line carries its full commit id in the tooltip"));
                    if (annotatedBlock >= 0)
                    {
                        QTextCursor cursor { commandViewer->document()->findBlockByNumber(annotatedBlock) };
                        commandViewer->setTextCursor(cursor);
                        showCommitAction->trigger();
                        check(waitUntil(
                                  [annotatedHistoryTable, &annotatedCommit]()
                        {
                            if (!annotatedHistoryTable || !annotatedHistoryTable->currentIndex().isValid())
                            {
                                return false;
                            }
                            return annotatedHistoryTable->model()
                                ->index(annotatedHistoryTable->currentIndex().row(), 0)
                                .data(Qt::ToolTipRole)
                                .toString()
                                .contains(annotatedCommit);
                        }),
                              QStringLiteral("Show Annotating Commit reveals that commit in History"));

                        // Saving an edited line refreshes blame: the touched line becomes
                        // Uncommitted, and undoing+saving brings its commit annotation back.
                        QTextCursor edit { commandViewer->document()->findBlockByNumber(annotatedBlock) };
                        edit.movePosition(QTextCursor::EndOfBlock);
                        edit.insertText(QStringLiteral(" edited"));
                        QString saveError;
                        check(commandTextEditor->saveDocument(&saveError),
                              QStringLiteral("the annotate fixture saves: %1").arg(saveError));
                        check(waitUntil(
                                  [commandViewer, annotatedBlock]()
                        {
                            const auto current = commandViewer->inlineAnnotations(QStringLiteral("vcs"));
                            return current.value(annotatedBlock).text == QStringLiteral("Uncommitted");
                        }),
                              QStringLiteral("saving refreshes the annotations to Uncommitted"));
                        commandViewer->document()->undo();
                        check(commandTextEditor->saveDocument(&saveError),
                              QStringLiteral("the annotate fixture restores and saves: %1").arg(saveError));
                        check(waitUntil(
                                  [commandViewer, annotatedBlock]()
                        {
                            const auto current = commandViewer->inlineAnnotations(QStringLiteral("vcs"));
                            return !current.value(annotatedBlock).text.isEmpty() &&
                                   current.value(annotatedBlock).text != QStringLiteral("Uncommitted");
                        }),
                              QStringLiteral("saving the reverted line restores its commit annotation"));
                    }
                }

                if (hideAnnotations)
                {
                    hideAnnotations->trigger();
                    check(commandViewer && commandViewer->inlineAnnotations(QStringLiteral("vcs")).isEmpty(),
                          QStringLiteral("Hide Annotations clears the editor column"));
                }
                delete annotatedMenu;

                // Repository-level V5 commands: remote, integration and stash.
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::Fetch)),
                      QStringLiteral("Fetch is enabled for a repository file"));
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::Pull)),
                      QStringLiteral("Pull is enabled for a repository file"));
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::Push)),
                      QStringLiteral("Push is enabled for a repository file"));
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::MergeBranch)) &&
                          menuWindow->isCommandEnabled(QString(SuVcsActionIds::RebaseOnto)),
                      QStringLiteral("Merge Branch and Rebase onto Branch are enabled"));
                check(!menuWindow->isCommandEnabled(QString(SuVcsActionIds::ContinueRebase)) &&
                          !menuWindow->isCommandEnabled(QString(SuVcsActionIds::SkipRebase)) &&
                          !menuWindow->isCommandEnabled(QString(SuVcsActionIds::AbortRebase)) &&
                          !menuWindow->isCommandEnabled(QString(SuVcsActionIds::AbortMerge)) &&
                          !menuWindow->isCommandEnabled(QString(SuVcsActionIds::ContinueOperation)) &&
                          !menuWindow->isCommandEnabled(QString(SuVcsActionIds::AbortOperation)),
                      QStringLiteral("the multi-step commands stay disabled without an operation"));
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::ManageStashes)) &&
                          menuWindow->isCommandEnabled(QString(SuVcsActionIds::StashPop)) &&
                          menuWindow->isCommandEnabled(QString(SuVcsActionIds::ManageTags)),
                      QStringLiteral("the stash and tag commands are enabled for a repository file"));
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::SwitchBranch)) &&
                          menuWindow->isCommandEnabled(QString(SuVcsActionIds::NewBranch)),
                      QStringLiteral("Switch Branch and New Branch are enabled for a repository file"));
                check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::AmendCommit)),
                      QStringLiteral("Amend Last Commit is enabled for a repository file"));

                // Vcs > Pull Mode: the strategy belongs to the project that owns the repository,
                // so choosing Merge here must not change how another repository pulls.
                if (QMenu* vcsMenu = menuWindow->menu(QString(SuVcsActionIds::VcsMenu)))
                {
                    vcsMenu->popup(QPoint(0, 0));
                    QCoreApplication::processEvents();

                    auto* pullModeMenu = menuWindow->findChild<QMenu*>(QStringLiteral("vcsPullModeMenu"));
                    auto* fastAction =
                        menuWindow->findChild<QAction*>(QStringLiteral("vcsPullModeFastForward"));
                    auto* mergeAction = menuWindow->findChild<QAction*>(QStringLiteral("vcsPullModeMerge"));
                    auto* rebaseAction = menuWindow->findChild<QAction*>(QStringLiteral("vcsPullModeRebase"));
                    auto* defaultAction = menuWindow->findChild<QAction*>(QStringLiteral("vcsPullModeDefault"));

                    check(pullModeMenu != nullptr && fastAction != nullptr && rebaseAction != nullptr,
                          QStringLiteral("the Vcs menu carries a Pull Mode submenu with every mode"));
                    check(pullModeMenu && !vcsMenu->actions().isEmpty() &&
                              vcsMenu->actions().contains(pullModeMenu->menuAction()),
                          QStringLiteral("the Pull Mode submenu is placed in the Vcs menu"));
                    if (pullModeMenu)
                    {
                        QAction* pull = menuWindow->commandAction(QString(SuVcsActionIds::Pull));
                        const QList<QAction*> entries = vcsMenu->actions();
                        const int pullIndex = pull ? entries.indexOf(pull) : -1;
                        const int modeIndex = entries.indexOf(pullModeMenu->menuAction());
                        check(pullIndex >= 0 && modeIndex == pullIndex + 1,
                              QStringLiteral("the submenu sits directly below Pull"));
                    }
                    check(mergeAction && mergeAction->isCheckable() && mergeAction->actionGroup() &&
                              mergeAction->actionGroup()->isExclusive(),
                          QStringLiteral("the three modes are mutually exclusive"));
                    check(defaultAction && defaultAction->isChecked(),
                          QStringLiteral("a project without an override starts on the workspace default"));

                    // The submenu acts on the repository of the current Vcs context (the file in
                    // the editor here), so the assertion finds whichever project the service
                    // attributed the value to instead of guessing it.
                    const auto projectWithPullMode = []()
                    {
                        for (SuProject* candidate : SuProjectManager::instance()->allProjects())
                        {
                            if (candidate->hasSettingValue(QStringLiteral("vcs/pullMode")))
                            {
                                return candidate;
                            }
                        }
                        return static_cast<SuProject*>(nullptr);
                    };

                    check(projectWithPullMode() == nullptr,
                          QStringLiteral("no project carries a pull mode before the choice"));
                    if (mergeAction)
                    {
                        mergeAction->trigger();
                        QCoreApplication::processEvents();
                    }
                    SuProject* written = projectWithPullMode();
                    check(written != nullptr &&
                              written->settingValue(QStringLiteral("vcs/pullMode")).toString() ==
                                  QStringLiteral("merge"),
                          QStringLiteral("choosing Merge stores the project setting"));
                    check(mergeAction && mergeAction->isChecked() && defaultAction && !defaultAction->isChecked(),
                          QStringLiteral("the submenu shows the project's own value"));

                    if (defaultAction)
                    {
                        defaultAction->trigger();
                        QCoreApplication::processEvents();
                    }
                    check(projectWithPullMode() == nullptr,
                          QStringLiteral("Use Workspace Default removes the project value"));
                    check(defaultAction && defaultAction->isChecked(),
                          QStringLiteral("the submenu falls back to the workspace default"));

                    vcsMenu->hide();
                }
                else
                {
                    check(false, QStringLiteral("the menu window has a Vcs menu"));
                }

                // The ProjectView offers the repository-level commands even on a directory row.
                auto* projectTree =
                    qobject_cast<SuProjectView*>(menuWindow->viewOfType(QString(SuCppViewTypes::ProjectView)));
                check(projectTree != nullptr, QStringLiteral("the window has a project tree"));
                if (projectTree)
                {
                    auto* treeView = projectTree->findChild<QTreeView*>();
                    QMenu* repositoryMenu = nullptr;
                    for (QMenu* menu : projectTree->findChildren<QMenu*>())
                    {
                        if (menu && menu->title().remove(QLatin1Char('&')) == QStringLiteral("Git Repository"))
                        {
                            repositoryMenu = menu;
                            break;
                        }
                    }
                    check(repositoryMenu != nullptr,
                          QStringLiteral("the project context menu has a Git Repository submenu"));
                    // The menu the tree actually pops up must be the QcwView context menu the
                    // Git sections are attached to; a separate widget menu would leave them
                    // invisible even though the submenu object exists.
                    QMenu* shownProjectMenu = projectTree->treeView()->contextMenu();
                    check(shownProjectMenu && repositoryMenu &&
                              shownProjectMenu->actions().contains(repositoryMenu->menuAction()),
                          QStringLiteral("the Git Repository submenu is in the menu the project tree shows"));
                    QStringList repositoryActions;
                    for (QAction* action : repositoryMenu ? repositoryMenu->actions() : QList<QAction*> {})
                    {
                        if (!action->isSeparator())
                        {
                            repositoryActions.append(action->text().remove(QLatin1Char('&')));
                        }
                    }
                    check(
                        repositoryActions.contains(QStringLiteral("Repository History")) &&
                            repositoryActions.contains(QStringLiteral("Amend Last Commit...")) &&
                            repositoryActions.contains(QStringLiteral("Switch Branch...")) &&
                            repositoryActions.contains(QStringLiteral("New Branch...")) &&
                            repositoryActions.contains(QStringLiteral("Fetch")) &&
                            repositoryActions.contains(QStringLiteral("Merge Branch...")) &&
                            repositoryActions.contains(QStringLiteral("Tags...")),
                        QStringLiteral("the Git Repository submenu carries history, branch and remote actions; got: %1")
                            .arg(repositoryActions.join(QLatin1Char('|'))));
                    if (treeView && treeView->model() && treeView->model()->rowCount() > 0)
                    {
                        treeView->setCurrentIndex(treeView->model()->index(0, 0));
                        check(!projectTree->currentPath().isEmpty(),
                              QStringLiteral("the project row resolves to a repository path"));
                        check(menuWindow->isCommandEnabled(QString(SuVcsActionIds::SwitchBranch)),
                              QStringLiteral("Switch Branch is enabled with a project row selected"));
                    }
                    // The project's own menu carries the same Pull Mode choice: the strategy
                    // belongs to the project, and the entries act on the row that was clicked.
                    QMenu* projectPullMode =
                        projectTree->findChild<QMenu*>(QStringLiteral("projectPullModeMenu"));
                    check(projectPullMode != nullptr,
                          QStringLiteral("the Git Repository submenu carries a Pull Mode submenu"));
                    if (repositoryMenu && projectPullMode)
                    {
                        const QList<QAction*> entries = repositoryMenu->actions();
                        int pullIndex = -1;
                        for (int index = 0; index < entries.size(); ++index)
                        {
                            if (entries.at(index)->text().remove(QLatin1Char('&')) == QStringLiteral("Pull"))
                            {
                                pullIndex = index;
                            }
                        }
                        check(pullIndex >= 0 && entries.indexOf(projectPullMode->menuAction()) == pullIndex + 1,
                              QStringLiteral("the project Pull Mode submenu sits directly below Pull"));
                    }

                    if (treeView && treeView->model() && treeView->model()->rowCount() > 0 && repositoryMenu &&
                        projectPullMode)
                    {
                        treeView->setCurrentIndex(treeView->model()->index(0, 0));
                        QCoreApplication::processEvents();

                        // The entries refresh from the repository menu's aboutToShow, so open it
                        // the way the tree does before reading their state.
                        repositoryMenu->popup(QPoint(0, 0));
                        QCoreApplication::processEvents();

                        auto* projectMerge =
                            projectPullMode->findChild<QAction*>(QStringLiteral("projectPullModeMerge"));
                        auto* projectDefault =
                            projectPullMode->findChild<QAction*>(QStringLiteral("projectPullModeDefault"));
                        check(projectMerge && projectMerge->actionGroup() &&
                                  projectMerge->actionGroup()->isExclusive(),
                              QStringLiteral("the project menu's modes are mutually exclusive"));
                        check(projectDefault && projectDefault->isChecked(),
                              QStringLiteral("the project menu starts on the workspace default"));

                        const auto projectWithPullMode = []()
                        {
                            for (SuProject* candidate : SuProjectManager::instance()->allProjects())
                            {
                                if (candidate->hasSettingValue(QStringLiteral("vcs/pullMode")))
                                {
                                    return candidate;
                                }
                            }
                            return static_cast<SuProject*>(nullptr);
                        };

                        if (projectMerge)
                        {
                            projectMerge->trigger();
                            QCoreApplication::processEvents();
                        }
                        SuProject* written = projectWithPullMode();
                        check(written != nullptr &&
                                  written->settingValue(QStringLiteral("vcs/pullMode")).toString() ==
                                      QStringLiteral("merge"),
                              QStringLiteral("the project menu stores the mode in the clicked project"));
                        check(projectMerge && projectMerge->isChecked() && projectDefault &&
                                  !projectDefault->isChecked(),
                              QStringLiteral("the project menu shows the project's own value"));

                        if (projectDefault)
                        {
                            projectDefault->trigger();
                            QCoreApplication::processEvents();
                        }
                        check(projectWithPullMode() == nullptr,
                              QStringLiteral("the project menu can drop the override again"));
                        repositoryMenu->hide();
                    }

                    // A live language switch must also relabel the Git submenus attached to the
                    // project context menu. They are created once, so refresh them on menu show.
                    if (shownProjectMenu && repositoryMenu)
                    {
                        QTranslator chinese;
                        const bool chineseLoaded =
                            chinese.load(QStringLiteral("gusu_zh_CN"), QStringLiteral(GUSU_TRANSLATIONS_DIR));
                        check(chineseLoaded,
                              QStringLiteral("the Simplified Chinese catalog loads for the VCS menus"));
                        if (chineseLoaded)
                        {
                            QCoreApplication::installTranslator(&chinese);
                            QEvent languageChange { QEvent::LanguageChange };
                            QCoreApplication::sendEvent(menuWindow.get(), &languageChange);
                            QCoreApplication::sendEvent(projectTree, &languageChange);
                            shownProjectMenu->popup(QPoint(0, 0));
                            QCoreApplication::processEvents();

                            const auto translated = [](const char* text)
                            {
                                return QCoreApplication::translate("SuWindow", text);
                            };
                            check(repositoryMenu->title() == translated("Git Repository"),
                                  QStringLiteral("the Git Repository submenu title follows the language change"));
                            QStringList repositoryLabels;
                            for (QAction* action : repositoryMenu->actions())
                            {
                                if (!action->isSeparator())
                                {
                                    repositoryLabels.append(action->text().remove(QLatin1Char('&')));
                                }
                            }
                            check(repositoryLabels.contains(translated("Repository History")) &&
                                      repositoryLabels.contains(translated("Fetch")),
                                  QStringLiteral("the Git Repository actions follow the language change; got: %1")
                                      .arg(repositoryLabels.join(QLatin1Char('|'))));

                            QMenu* gitMenu = nullptr;
                            for (QMenu* menu : projectTree->findChildren<QMenu*>())
                            {
                                if (menu && menu->title() == QStringLiteral("Git") &&
                                    menu->actions().size() == 6)
                                {
                                    gitMenu = menu;
                                    break;
                                }
                            }
                            check(gitMenu != nullptr,
                                  QStringLiteral("the project context menu has a file-level Git submenu"));
                            if (gitMenu)
                            {
                                QStringList gitLabels;
                                for (QAction* action : gitMenu->actions())
                                {
                                    gitLabels.append(action->text().remove(QLatin1Char('&')));
                                }
                                check(gitLabels.contains(translated("Diff")) &&
                                          gitLabels.contains(translated("Revert...")),
                                      QStringLiteral("the file-level Git actions follow the language change; got: %1")
                                          .arg(gitLabels.join(QLatin1Char('|'))));
                            }

                            shownProjectMenu->hide();
                            QCoreApplication::removeTranslator(&chinese);
                            QCoreApplication::sendEvent(menuWindow.get(), &languageChange);
                            QCoreApplication::sendEvent(projectTree, &languageChange);
                            shownProjectMenu->popup(QPoint(0, 0));
                            QCoreApplication::processEvents();
                            shownProjectMenu->hide();
                            check(repositoryMenu->title() == QStringLiteral("Git Repository"),
                                  QStringLiteral("the Git Repository submenu returns to the source language"));
                        }
                    }

                }

                // Merge Branch... lists the branches and opens the picker; closing it must not
                // touch the repository.
                bool branchDialogSeen = false;
                int branchRows = 0;
                QTimer branchCloser;
                branchCloser.setInterval(20);
                QObject::connect(&branchCloser, &QTimer::timeout, [&branchDialogSeen, &branchRows, &branchCloser]()
                {
                    auto* branchDialog = qobject_cast<SuVcsBranchDialog*>(QApplication::activeModalWidget());
                    if (!branchDialog)
                    {
                        return;
                    }
                    branchDialogSeen = true;
                    branchRows = branchDialog->branchList()->topLevelItemCount();
                    branchCloser.stop();
                    branchDialog->reject();
                });
                branchCloser.start();
                check(menuWindow->executeCommand(QString(SuVcsActionIds::MergeBranch)),
                      QStringLiteral("Merge Branch executes"));
                check(waitUntil(
                          [&branchDialogSeen]()
                {
                    return branchDialogSeen;
                }),
                      QStringLiteral("Merge Branch opens the branch picker"));
                branchCloser.stop();
                check(branchRows > 0, QStringLiteral("the branch picker lists the repository's branches"));

                // Stashes... opens the manager; closing it leaves the repository alone.
                bool stashDialogSeen = false;
                QTimer stashCloser;
                stashCloser.setInterval(20);
                QObject::connect(&stashCloser, &QTimer::timeout, [&stashDialogSeen, &stashCloser]()
                {
                    auto* stashDialog = qobject_cast<SuVcsStashDialog*>(QApplication::activeModalWidget());
                    if (!stashDialog)
                    {
                        return;
                    }
                    stashDialogSeen = true;
                    stashCloser.stop();
                    stashDialog->reject();
                });
                stashCloser.start();
                check(menuWindow->executeCommand(QString(SuVcsActionIds::ManageStashes)),
                      QStringLiteral("Stashes executes"));
                check(waitUntil(
                          [&stashDialogSeen]()
                {
                    return stashDialogSeen;
                }),
                      QStringLiteral("Stashes opens the stash manager"));
                stashCloser.stop();

                // Tags... opens the tag manager; closing it leaves the repository alone.
                bool tagDialogSeen = false;
                QTimer tagCloser;
                tagCloser.setInterval(20);
                QObject::connect(&tagCloser, &QTimer::timeout, [&tagDialogSeen, &tagCloser]()
                {
                    auto* tagDialog = qobject_cast<SuVcsTagDialog*>(QApplication::activeModalWidget());
                    if (!tagDialog)
                    {
                        return;
                    }
                    tagDialogSeen = true;
                    tagCloser.stop();
                    tagDialog->reject();
                });
                tagCloser.start();
                check(menuWindow->executeCommand(QString(SuVcsActionIds::ManageTags)), QStringLiteral("Tags executes"));
                check(waitUntil(
                          [&tagDialogSeen]()
                {
                    return tagDialogSeen;
                }),
                      QStringLiteral("Tags opens the tag manager"));
                tagCloser.stop();
            }
        }
    }

    // --- Stash Selected from the Changes panel --------------------------------------------
    {
        const QString stashFile = QDir { repository }.filePath(QStringLiteral("stash-ui.txt"));
        check(writeFile(stashFile, "stash selected\n"), QStringLiteral("the selected-stash fixture is written"));
        service->requestRefresh(stashFile);
        check(waitUntil(
                  [view, &stashFile]()
        {
            return changesModelOf(view) &&
                   sourceIndexForFileInArea(*changesModelOf(view), stashFile, SuVcsChangesArea::Unstaged).isValid();
        }),
              QStringLiteral("the selected-stash file appears in the Changes panel"));
        if (changesProxy && selection)
        {
            const QModelIndex row =
                sourceIndexForFileInArea(*changesModelOf(view), stashFile, SuVcsChangesArea::Unstaged);
            selection->select(changesProxy->mapFromSource(row),
                              QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        }
        auto* stashSelected = view->findChild<QAction*>(QStringLiteral("changesStashSelected"));
        check(stashSelected != nullptr && stashSelected->isEnabled(),
              QStringLiteral("Stash Selected is enabled for the selected file"));
        QTimer stashCloser;
        stashCloser.setInterval(20);
        QObject::connect(&stashCloser, &QTimer::timeout, [&stashCloser]()
        {
            auto* input = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            if (!input)
            {
                return;
            }
            input->setTextValue(QStringLiteral("ui selected stash"));
            stashCloser.stop();
            input->accept();
        });
        // The provider runs the stash asynchronously. Waiting on its own result instead of polling
        // `git stash list` keeps a second git process out of the mutation's window.
        bool stashFinished = false;
        QString stashError;
        const auto stashConnection = QObject::connect(service, &SuVcsService::stashFinished, view,
                                                      [&stashFinished, &stashError](const SuVcsStashResult& result)
        {
            if (result.action != SuVcsStashAction::Push)
            {
                return;
            }
            stashFinished = true;
            if (!result.success)
            {
                stashError = result.error;
            }
        });
        stashCloser.start();
        if (stashSelected)
        {
            stashSelected->trigger();
        }
        stashCloser.stop();
        check(waitUntil(
                  [&stashFinished]()
        {
            return stashFinished;
        }),
              QStringLiteral("Stash Selected reports its result"));
        check(stashError.isEmpty(), QStringLiteral("Stash Selected succeeds: %1").arg(stashError));
        QObject::disconnect(stashConnection);
        check(gitOutput(repository, { QStringLiteral("stash"), QStringLiteral("list"), QStringLiteral("--format=%gs") })
                  .contains(QStringLiteral("ui selected stash")),
              QStringLiteral("the selected stash carries the typed message"));
        check(waitUntil(
                  [&stashFile]()
        {
            return !QFileInfo::exists(stashFile);
        }),
              QStringLiteral("Stash Selected removes only the selected file from the worktree; status: %1")
                  .arg(gitOutput(repository, { QStringLiteral("status"), QStringLiteral("--porcelain") })));
        check(runGit(repository, { QStringLiteral("stash"), QStringLiteral("pop") }),
              QStringLiteral("the selected stash is popped back for the remaining tests"));
        check(QFileInfo::exists(stashFile), QStringLiteral("the popped selected file returns"));
        QFile::remove(stashFile);
        service->requestRefresh(stashFile);
    }

    // --- Revert from the Changes panel -----------------------------------------------------
    check(writeFile(tracked, "revert me\n"), QStringLiteral("the panel revert fixture is written"));
    service->requestRefresh(tracked);
    check(waitUntil(
              [&service, &tracked]()
    {
        SuVcsFileStatus status;
        return service->statusForPath(tracked, &status) && status.hasUnstagedChange();
    }),
          QStringLiteral("the panel revert row reaches the status"));
    QModelIndex panelRevertRow;
    check(waitUntil(
              [changesModel, &panelRevertRow, &tracked]()
    {
        panelRevertRow = sourceIndexForFileInArea(*changesModel, tracked, SuVcsChangesArea::Unstaged);
        return panelRevertRow.isValid();
    }),
          QStringLiteral("the panel shows the file to revert"));
    auto* panelRevert = view->findChild<QAction*>(QStringLiteral("changesRevert"));
    check(panelRevert != nullptr && changesProxy && selection, QStringLiteral("the panel has a Revert action"));
    if (panelRevert && changesProxy && selection && panelRevertRow.isValid())
    {
        selection->select(changesProxy->mapFromSource(panelRevertRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        check(panelRevert->isEnabled(), QStringLiteral("the panel enables Revert for the selected change"));
        QTimer::singleShot(100, []
        {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box)
            {
                return;
            }
            for (QAbstractButton* button : box->buttons())
            {
                if (button->text().contains(QStringLiteral("Revert")))
                {
                    button->click();
                    return;
                }
            }
        });
        panelRevert->trigger();
    }
    check(waitUntil(
              [&service, &tracked]()
    {
        SuVcsFileStatus status;
        return !service->statusForPath(tracked, &status);
    }),
          QStringLiteral("the panel Revert restores the file"));
    check(gitOutput(repository, { QStringLiteral("diff"), QStringLiteral("--"), QFileInfo { tracked }.fileName() })
              .trimmed()
              .isEmpty(),
          QStringLiteral("the panel Revert discards the working-tree change"));

    // --- Revert All from the Changes panel -------------------------------------------------
    check(writeFile(tracked, "revert all 1\n") && writeFile(shapePath, "int value = 3;\n"),
          QStringLiteral("two tracked files are modified for Revert All"));
    service->requestRefreshAll();
    check(waitUntil(
              [&service, &tracked, &shapePath]()
    {
        SuVcsFileStatus trackedStatus;
        SuVcsFileStatus shapeStatus;
        return service->statusForPath(tracked, &trackedStatus) && trackedStatus.hasUnstagedChange() &&
               service->statusForPath(shapePath, &shapeStatus) && shapeStatus.hasUnstagedChange();
    }),
          QStringLiteral("both changes reach the status"));
    check(waitUntil(
              [changesModel, &tracked, &shapePath]()
    {
        return sourceIndexForFileInArea(*changesModel, tracked, SuVcsChangesArea::Unstaged).isValid() &&
               sourceIndexForFileInArea(*changesModel, shapePath, SuVcsChangesArea::Unstaged).isValid();
    }),
          QStringLiteral("both changes reach the panel"));
    auto* panelRevertAll = view->findChild<QAction*>(QStringLiteral("changesRevertAll"));
    check(panelRevertAll != nullptr, QStringLiteral("the panel has a Revert All action"));
    if (panelRevertAll && selection && changesProxy)
    {
        const QModelIndex trackedRevertAllRow =
            sourceIndexForFileInArea(*changesModel, tracked, SuVcsChangesArea::Unstaged);
        selection->select(changesProxy->mapFromSource(trackedRevertAllRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        check(panelRevertAll->isEnabled(), QStringLiteral("selecting a repository enables Revert All"));
        QTimer::singleShot(100, []
        {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box)
            {
                return;
            }
            for (QAbstractButton* button : box->buttons())
            {
                if (button->text().contains(QStringLiteral("Revert")))
                {
                    button->click();
                    return;
                }
            }
        });
        panelRevertAll->trigger();
    }
    check(waitUntil(
              [&service, &tracked, &shapePath]()
    {
        SuVcsFileStatus trackedStatus;
        SuVcsFileStatus shapeStatus;
        return !service->statusForPath(tracked, &trackedStatus) && !service->statusForPath(shapePath, &shapeStatus);
    }),
          QStringLiteral("Revert All restores every tracked file"));
    check(gitOutput(repository, { QStringLiteral("diff"), QStringLiteral("--") }).trimmed().isEmpty(),
          QStringLiteral("Revert All leaves the repository clean"));

    // Stop the services while the temporary repository still exists; otherwise the VCS
    // watchers and any queued Git command keep the process alive during shutdown.
    SuServices::resetForTesting();

    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED" : "PASSED") << ": " << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
