// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// VCS V1 end to end: two projects, a nested repository, the real service, project decoration,
// Changes panel and editor decoration, plus save and explicit-Refresh updates.

#include "TestTools.h"
#include "TestPluginPaths.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuProjectModel.h"
#include "SuProjectModelTypes.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuVcsChangesModel.h"
#include "SuVcsProjectDecoration.h"
#include "SuVcsService.h"
#include "SuVcsStatusColors.h"
#include "SuVcsViewTypes.h"
#include "SuWindow.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"
#include "TestGitProcess.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QLabel>
#include <QcwTreeView.h>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>
#include <QThread>
#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwViewCreator.h>

#include <functional>
#include <utility>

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
    return loadGusuTestPlugin(QDir { QStringLiteral(GUSU_PLUGIN_DIR) }.filePath(fileName));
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

bool writeFile(const QString& path, const QByteArray& text)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        check(false, QStringLiteral("the fixture file is writable: %1").arg(path));
        return false;
    }
    return file.write(text) == text.size();
}

bool commitFile(const QString& repository, const QString& relative, const QByteArray& text)
{
    if (!writeFile(QDir { repository }.filePath(relative), text))
    {
        return false;
    }
    return runGit(repository, { QStringLiteral("add"), relative }) &&
           runGit(repository, { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), relative });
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
    return commitFile(path, QStringLiteral("README.md"), "initial\n");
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

void settle(int milliseconds = 500)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (elapsed.elapsed() < milliseconds)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QThread::msleep(5);
    }
}

SuVcsSummaryStatus statusOf(const SuProjectModel& model, const QString& path)
{
    const QModelIndex index = model.indexForPath(path);
    return index.isValid() ? static_cast<SuVcsSummaryStatus>(index.data(SuProjectItemRoles::VcsStatusRole).toInt()) :
                             SuVcsSummaryStatus::Untouched;
}

QModelIndex findRow(const SuVcsChangesModel& model, const QString& absolutePath, const QModelIndex& parent = {})
{
    for (int row = 0; row < model.rowCount(parent); ++row)
    {
        const QModelIndex index = model.index(row, 0, parent);
        if (QDir::cleanPath(index.data(SuVcsChangesRoles::PathRole).toString()) == QDir::cleanPath(absolutePath))
        {
            return index;
        }
        if (const QModelIndex child = findRow(model, absolutePath, index); child.isValid())
        {
            return child;
        }
    }
    return {};
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-e2e-test"));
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

    const QString workspaceName = QStringLiteral("vcs-e2e-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator projectCreator;
    check(QcwPluginManager::instance()->registerPlugin(&projectCreator),
          QStringLiteral("the test project creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString rootA = QDir { temporary.path() }.filePath(QStringLiteral("projectA"));
    const QString nestedRoot = QDir { rootA }.filePath(QStringLiteral("nested"));
    const QString rootB = QDir { temporary.path() }.filePath(QStringLiteral("projectB"));

    for (const auto& [name, root] :
         { std::pair { QStringLiteral("projectA"), rootA }, std::pair { QStringLiteral("projectB"), rootB } })
    {
        SuProject* project = projectCreator.create(name, root, &error);
        check(project != nullptr, QStringLiteral("%1 is created: %2").arg(name, error));
        if (!project)
        {
            return 1;
        }
        const auto [added, addError] = SuProjectManager::instance()->add(project);
        check(added, QStringLiteral("%1 is added: %2").arg(name, addError));
        if (!SuProjectManager::instance()->getByName(name)->isOpened())
        {
            SuProjectManager::instance()->open(name);
        }
    }

    // projectA: a modified tracked file, clean files for save/activation, an untracked file and
    // directory, plus a nested repository. projectB: one modified file.
    if (!initRepository(rootA) || !initRepository(rootB))
    {
        return 1;
    }
    const QString trackedA = QDir { rootA }.filePath(QStringLiteral("tracked-a.txt"));
    const QString cleanA = QDir { rootA }.filePath(QStringLiteral("clean-a.txt"));
    const QString externalA = QDir { rootA }.filePath(QStringLiteral("external-a.txt"));
    const QString untrackedA = QDir { rootA }.filePath(QStringLiteral("untracked-a.txt"));
    const QString bFile = QDir { rootB }.filePath(QStringLiteral("b.txt"));
    const QString innerFile = QDir { nestedRoot }.filePath(QStringLiteral("inner.txt"));

    check(commitFile(rootA, QStringLiteral("tracked-a.txt"), "one\n") &&
              commitFile(rootA, QStringLiteral("clean-a.txt"), "clean\n") &&
              commitFile(rootA, QStringLiteral("external-a.txt"), "external\n"),
          QStringLiteral("the projectA fixtures are committed"));
    check(commitFile(rootB, QStringLiteral("b.txt"), "one\n"), QStringLiteral("the projectB fixture is committed"));
    check(writeFile(trackedA, "two\n"), QStringLiteral("tracked-a.txt is modified"));
    check(writeFile(bFile, "two\n"), QStringLiteral("b.txt is modified"));
    check(writeFile(untrackedA, "new\n"), QStringLiteral("untracked-a.txt is created"));
    check(QDir { rootA }.mkpath(QStringLiteral("untracked-dir")), QStringLiteral("the untracked directory is created"));
    check(writeFile(QDir { rootA }.filePath(QStringLiteral("untracked-dir/file.txt")), "inside\n"),
          QStringLiteral("the untracked directory has a file"));

    check(QDir {}.mkpath(nestedRoot), QStringLiteral("the nested repository directory is created"));
    if (!initRepository(nestedRoot))
    {
        return 1;
    }
    check(commitFile(nestedRoot, QStringLiteral("inner.txt"), "one\n"),
          QStringLiteral("the nested fixture is committed"));
    check(writeFile(innerFile, "two\n"), QStringLiteral("the nested file is modified"));

    // --- Plugins and service ---------------------------------------------------------------
    check(load(QStringLiteral("gsvcsservice")), QStringLiteral("the VCS service plugin loads"));
    check(load(QStringLiteral("gsvcschangesview")), QStringLiteral("the Changes view plugin loads"));
    check(load(QStringLiteral("gseditorservice")), QStringLiteral("the editor service plugin loads"));
    check(load(QStringLiteral("gsgenericeditor")), QStringLiteral("the generic editor plugin loads"));

    check(SuServices::startEager(&error), QStringLiteral("the eager services start: %1").arg(error));
    auto* service = SuServices::get<SuVcsService>();
    if (service)
    {
        service->requestDiscovery();
    }
    check(service != nullptr, QStringLiteral("the VCS service is reachable"));
    if (!service)
    {
        return 1;
    }

    check(waitUntil(
              [service]()
    {
        return service->repositories().size() == 3 && service->repositoryStatuses().size() == 3;
    }),
          QStringLiteral("two repositories and the nested repository are discovered"));
    const QList<SuVcsRepository> repositories = service->repositories();
    check(repositories.size() == 3, QStringLiteral("three repository snapshots are available"));

    // The outer repository must not also report the nested repository as an untracked directory.
    bool nestedReportedByOuter = false;
    for (const SuVcsRepositoryStatus& status : service->repositoryStatuses())
    {
        if (QFileInfo { status.root }.canonicalFilePath() != QFileInfo { rootA }.canonicalFilePath())
        {
            continue;
        }
        for (const SuVcsFileStatus& file : status.files)
        {
            nestedReportedByOuter = nestedReportedByOuter || file.path == QStringLiteral("nested") ||
                                    file.path.startsWith(QStringLiteral("nested/"));
        }
    }
    check(!nestedReportedByOuter, QStringLiteral("the nested repository is not repeated as an outer untracked entry"));

    // --- Project decoration ---------------------------------------------------------------
    SuProjectModel projectModel;
    QModelIndex rootAIndex = projectModel.indexForPath(rootA);
    if (rootAIndex.isValid() && projectModel.canFetchMore(rootAIndex))
    {
        projectModel.fetchMore(rootAIndex);
    }
    QModelIndex rootBIndex = projectModel.indexForPath(rootB);
    if (rootBIndex.isValid() && projectModel.canFetchMore(rootBIndex))
    {
        projectModel.fetchMore(rootBIndex);
    }
    QModelIndex nestedIndex = projectModel.indexForPath(nestedRoot);
    if (nestedIndex.isValid() && projectModel.canFetchMore(nestedIndex))
    {
        projectModel.fetchMore(nestedIndex);
    }

    SuVcsProjectDecoration projectDecoration { &projectModel, service };
    check(waitUntil(
              [&projectModel, &trackedA]()
    {
        return statusOf(projectModel, trackedA) == SuVcsSummaryStatus::Modified;
    }),
          QStringLiteral("the project tree decorates the modified outer file"));
    check(statusOf(projectModel, bFile) == SuVcsSummaryStatus::Modified,
          QStringLiteral("the second project is decorated through the same model"));
    check(statusOf(projectModel, innerFile) == SuVcsSummaryStatus::Modified,
          QStringLiteral("the nested repository decorates its file in the project tree"));
    check(statusOf(projectModel, rootA) == SuVcsSummaryStatus::Modified,
          QStringLiteral("the project row aggregates the changed leaves"));

    // --- Changes panel --------------------------------------------------------------------
    SuWindow window;
    window.setId(QStringLiteral("vcs-e2e-test"));
    window.setupUi();
    check(window.sharedFolder() != nullptr, QStringLiteral("the window has a shared folder"));

    auto* changesCreator = pluginManager->getPluginT<QcwViewCreator>(QString(SuVcsViewTypes::Changes));
    check(changesCreator != nullptr, QStringLiteral("the Changes creator is registered"));
    auto* changesView = changesCreator ? changesCreator->create(&window, true) : nullptr;
    auto* changesTree = changesView ? changesView->findChild<QcwTreeView*>() : nullptr;
    SuVcsChangesModel* changesModel = changesTree ? qobject_cast<SuVcsChangesModel*>(changesTree->sourceModel()) : nullptr;
    check(changesView != nullptr && changesModel != nullptr, QStringLiteral("the Changes panel is created"));
    if (!changesView || !changesModel)
    {
        return 1;
    }
    check(changesModel && waitUntil(
                              [changesModel]()
    {
        return changesModel->repositoryCount() == 3;
    }),
          QStringLiteral("the Changes panel shows all three repositories"));

    check(waitUntil(
              [changesModel, &trackedA]()
    {
        return findRow(*changesModel, trackedA).isValid();
    }),
          QStringLiteral("the outer modified file is a Changes row"));
    check(findRow(*changesModel, innerFile).isValid(), QStringLiteral("the nested file is a Changes row"));
    check(findRow(*changesModel, bFile).isValid(), QStringLiteral("the second repository file is a Changes row"));
    check(findRow(*changesModel, trackedA).data(Qt::ForegroundRole).value<QColor>() ==
              SuVcsStatusColors::accent(SuVcsSummaryStatus::Modified),
          QStringLiteral("the Changes row uses the shared modified accent"));

    // --- Editor save updates the tab, the Changes rows and the service -------------------
    auto* editors = SuServices::get<SuEditorService>();
    check(editors != nullptr, QStringLiteral("the editor service is reachable"));
    SuEditor* editor = editors ? editors->openFile(&window, cleanA) : nullptr;
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("the clean file opens in a text editor"));
    QcwTabFolder* folder = window.sharedFolder();
    const int tabIndex = editor && folder ? folder->indexOf(editor) : -1;
    check(tabIndex >= 0, QStringLiteral("the editor tab is in the shared folder"));

    if (textEditor)
    {
        QTextCursor cursor { textEditor->document() };
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("// saved through the e2e test\n"));
        QString saveError;
        check(textEditor->saveDocument(&saveError), QStringLiteral("the editor saves: %1").arg(saveError));
    }

    check(waitUntil(
              [service, &cleanA]()
    {
        SuVcsFileStatus value;
        return service->statusForPath(cleanA, &value) && value.unstaged == SuVcsChangeKind::Modified;
    }),
          QStringLiteral("the save reaches the VCS service"));
    check(waitUntil(
              [changesModel, &cleanA]()
    {
        return findRow(*changesModel, cleanA).isValid();
    }),
          QStringLiteral("the saved file appears in the Changes panel"));
    check(waitUntil(
              [folder, tabIndex]()
    {
        return tabIndex >= 0 && folder->tabText(tabIndex).contains(QStringLiteral("[M]"));
    }),
          QStringLiteral("the saved editor tab shows the [M] badge"));
    check(tabIndex >= 0 && folder->tabTextColor(tabIndex) == SuVcsStatusColors::accent(SuVcsSummaryStatus::Modified),
          QStringLiteral("the saved editor tab uses the shared modified accent"));

    // --- Explicit Refresh picks up a content-only external edit --------------------------
    check(writeFile(externalA, "external edit\n"), QStringLiteral("the external file is edited on disk"));
    settle(300);
    SuVcsFileStatus beforeRefresh;
    check(!service->statusForPath(externalA, &beforeRefresh) || beforeRefresh.unstaged != SuVcsChangeKind::Modified,
          QStringLiteral("a content-only external edit is not seen by the directory watcher"));
    auto* refresh = changesView->findChild<QAction*>(QStringLiteral("changesRefresh"));
    check(refresh != nullptr, QStringLiteral("the Changes panel has a Refresh action"));
    if (refresh)
    {
        refresh->trigger();
    }
    check(waitUntil(
              [service, &externalA]()
    {
        SuVcsFileStatus value;
        return service->statusForPath(externalA, &value) && value.unstaged == SuVcsChangeKind::Modified;
    }),
          QStringLiteral("Refresh picks up the external content edit"));
    check(waitUntil(
              [changesModel, &externalA]()
    {
        return findRow(*changesModel, externalA).isValid();
    }),
          QStringLiteral("the external edit appears in the Changes panel after Refresh"));

    // --- Capped/truncated rendering and the status line ----------------------------------
    auto* changesStatus = changesView->findChild<QLabel*>(QStringLiteral("changesStatus"));
    check(changesStatus && changesStatus->text().contains(QStringLiteral("repositories")),
          QStringLiteral("the status line summarizes the repositories"));

    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED" : "PASSED") << ": " << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
