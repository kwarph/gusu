// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuVcsServiceImpl against a real workspace and temporary Git repository.

#include "SuVcsServiceImpl.h"
#include "SuEditorTopics.h"
#include "SuVcsService.h"
#include "SuProjectManager.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"
#include "TestGitProcess.h"
#include "TestTools.h"

#include <QApplication>
#include <QcwPluginManager.h>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QcwTopicService.h>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QTimer>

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
        check(false, QStringLiteral("the test file is writable: %1").arg(path));
        return false;
    }
    file.write(text);
    file.close();
    return true;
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
    if (!writeFile(QDir { path }.filePath(QStringLiteral("README.md")), "initial\n"))
    {
        return false;
    }
    runGit(path, { QStringLiteral("add"), QStringLiteral("README.md") });
    runGit(path, { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("initial") });
    return true;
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

void settle(int milliseconds = 700)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (elapsed.elapsed() < milliseconds)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QThread::msleep(5);
    }
}

bool hasFileStatus(SuVcsServiceImpl* service, const QString& path, SuVcsFileStatus* status = nullptr)
{
    SuVcsFileStatus value;
    if (!service->statusForPath(path, &value))
    {
        return false;
    }
    if (status)
    {
        *status = value;
    }
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-service-test"));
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

    const QString workspaceName = QStringLiteral("vcs-service-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    check(QcwPluginManager::instance()->registerPlugin(&creator),
          QStringLiteral("the test project creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString repository = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    SuProject* project = creator.create(QStringLiteral("project"), repository, &error);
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
    const QString tracked = QDir { repository }.filePath(QStringLiteral("tracked.txt"));
    const QString untracked = QDir { repository }.filePath(QStringLiteral("untracked.txt"));
    check(writeFile(tracked, "one\n"), QStringLiteral("the tracked file is created"));
    runGit(repository, { QStringLiteral("add"), QStringLiteral("tracked.txt") });
    runGit(repository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("tracked") });
    check(writeFile(tracked, "two\n"), QStringLiteral("the tracked file is modified"));
    check(writeFile(untracked, "new\n"), QStringLiteral("the untracked file is created"));

    SuVcsServiceImpl service;
    int statusSignals = 0;
    int removedSignals = 0;
    int errorSignals = 0;
    QObject::connect(&service, &SuVcsService::repositoryStatusChanged, &app, [&statusSignals](const auto&)
    {
        ++statusSignals;
    });
    QObject::connect(&service, &SuVcsService::repositoryRemoved, &app, [&removedSignals](const QString&)
    {
        ++removedSignals;
    });
    QObject::connect(&service, &SuVcsService::lastErrorChanged, &app, [&errorSignals](const QString&)
    {
        ++errorSignals;
    });

    const QString realGit = QStandardPaths::findExecutable(QStringLiteral("git"));
    const QString deferredGit = gusuTestInstallTool(configDirectory.path(), QStringLiteral("deferred-git"));
    const QString deferredLog = QDir { configDirectory.path() }.filePath(QStringLiteral("deferred-git.log"));
    check(!deferredGit.isEmpty(), QStringLiteral("the discovery-recording git wrapper is available"));
    qputenv("GUSU_TEST_TOOL_LOG", deferredLog.toUtf8());
    qputenv("GUSU_TEST_TOOL_EXEC_PROGRAM", realGit.toUtf8());
    service.setGitExecutableForTesting(deferredGit);

    check(service.start(&error), QStringLiteral("the VCS service starts: %1").arg(error));
    check(!QFileInfo::exists(deferredLog),
          QStringLiteral("start() defers discovery until the event loop runs"));
    check(waitUntil(
              [&service]()
    {
        return service.repositories().size() == 1 && service.repositoryStatuses().size() == 1;
    }),
          QStringLiteral("discovery and the first status arrive"));
    QFile deferredLogFile { deferredLog };
    check(deferredLogFile.open(QIODevice::ReadOnly) &&
              deferredLogFile.readAll().contains("rev-parse --show-toplevel"),
          QStringLiteral("deferred discovery runs once the event loop turns"));
    service.setGitExecutableForTesting(QStringLiteral("git"));
    qunsetenv("GUSU_TEST_TOOL_LOG");
    qunsetenv("GUSU_TEST_TOOL_EXEC_PROGRAM");

    const QList<SuVcsRepository> repositories = service.repositories();
    check(repositories.size() == 1, QStringLiteral("one repository is registered"));
    if (!repositories.isEmpty())
    {
        check(repositories.first().projects == QStringList { QStringLiteral("project") },
              QStringLiteral("the project maps to the repository"));
    }

    const QList<SuVcsRepositoryStatus> statuses = service.repositoryStatuses();
    check(statuses.size() == 1, QStringLiteral("one status snapshot is available"));
    if (!statuses.isEmpty())
    {
        check(statuses.first().branch == QStringLiteral("main"), QStringLiteral("the branch is main"));
        check(statuses.first().revision > 0, QStringLiteral("the first snapshot has a revision"));
        check(statuses.first().files.size() >= 2, QStringLiteral("both changed files are reported"));
        check(statuses.first().error.isEmpty(), QStringLiteral("the first snapshot has no error"));
    }

    SuVcsFileStatus trackedStatus;
    check(hasFileStatus(&service, tracked, &trackedStatus), QStringLiteral("tracked.txt has a status"));
    check(trackedStatus.unstaged == SuVcsChangeKind::Modified ||
              trackedStatus.summary() == SuVcsSummaryStatus::Modified,
          QStringLiteral("tracked.txt is modified"));
    SuVcsFileStatus untrackedStatus;
    check(hasFileStatus(&service, untracked, &untrackedStatus), QStringLiteral("untracked.txt has a status"));
    check(untrackedStatus.summary() == SuVcsSummaryStatus::New, QStringLiteral("untracked.txt is New"));

    // A directory change is picked up by the provider watcher without an explicit request.
    const QString watched = QDir { repository }.filePath(QStringLiteral("watched.txt"));
    check(writeFile(watched, "watched\n"), QStringLiteral("the watched file is created"));
    check(waitUntil(
              [&service, &watched]()
    {
        SuVcsFileStatus value;
        return service.statusForPath(watched, &value);
    }),
          QStringLiteral("the metadata watcher refreshes the repository"));
    check(hasFileStatus(&service, watched, &untrackedStatus) && untrackedStatus.summary() == SuVcsSummaryStatus::New,
          QStringLiteral("the watched file is New"));

    // The editor save topic requests a refresh for its path.
    check(writeFile(tracked, "topic\n"), QStringLiteral("the tracked file is changed for the topic test"));
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->publish(QString { SuEditorTopics::Saved }, { { QString { SuEditorTopics::PathKey }, tracked } });
    }
    check(waitUntil(
              [&service, &tracked]()
    {
        SuVcsFileStatus value;
        return service.statusForPath(tracked, &value) && value.unstaged == SuVcsChangeKind::Modified;
    }),
          QStringLiteral("the editor Saved topic refreshes the path"));

    // Stage the tracked file and request a refresh explicitly.
    settle();
    runGit(repository, { QStringLiteral("add"), QStringLiteral("tracked.txt") });
    service.requestRefresh(tracked);
    check(waitUntil(
              [&service, &tracked]()
    {
        SuVcsFileStatus value;
        return service.statusForPath(tracked, &value) && value.hasStagedChange();
    }),
          QStringLiteral("a staged change arrives after requestRefresh"));
    check(hasFileStatus(&service, tracked, &trackedStatus) && trackedStatus.staged != SuVcsChangeKind::Untouched,
          QStringLiteral("the staged side is populated"));

    // Coalesce ten requests into one status job.
    settle();
    service.resetStatusRunCountForTesting();
    check(writeFile(tracked, "three\n"), QStringLiteral("the tracked file is modified again"));
    for (int index = 0; index < 10; ++index)
    {
        service.requestRefresh(tracked);
    }
    check(waitUntil(
              [&service, &tracked]()
    {
        SuVcsFileStatus value;
        return service.statusForPath(tracked, &value) && value.unstaged == SuVcsChangeKind::Modified;
    }),
          QStringLiteral("the coalesced refresh arrives"));
    check(service.statusRunCountForTesting() == 1, QStringLiteral("ten requests coalesce into one status job"));

    // A repeated refresh with no repository change is suppressed.
    settle();
    const int statusSignalsBefore = statusSignals;
    SuVcsRepositoryStatus before;
    if (!service.repositoryStatuses().isEmpty())
    {
        before = service.repositoryStatuses().first();
    }
    service.requestRefresh(tracked);
    settle(800);
    check(statusSignals == statusSignalsBefore, QStringLiteral("an identical refresh does not emit"));
    if (!service.repositoryStatuses().isEmpty())
    {
        check(service.repositoryStatuses().first().revision == before.revision,
              QStringLiteral("an identical refresh keeps the revision"));
    }

    // A failed status keeps the last good file list and records the error.
    const QString fakeGit = gusuTestInstallTool(configDirectory.path(), QStringLiteral("fake-git"));
    check(!fakeGit.isEmpty(), QStringLiteral("the failing fake git is available"));
    if (!fakeGit.isEmpty())
    {
        qputenv("GUSU_TEST_TOOL_EXIT", "1");
        service.setGitExecutableForTesting(fakeGit);
        service.requestRefresh(tracked);
        check(waitUntil(
                  [&service]()
        {
            const auto values = service.repositoryStatuses();
            return !values.isEmpty() && !values.first().error.isEmpty();
        }),
              QStringLiteral("a failed status is reported"));
        check(!service.lastError().isEmpty(), QStringLiteral("the service records the status error"));
        check(errorSignals > 0, QStringLiteral("the service announces its error change"));
        check(hasFileStatus(&service, tracked), QStringLiteral("the last good status is retained"));

        qunsetenv("GUSU_TEST_TOOL_EXIT");
        service.setGitExecutableForTesting(QStringLiteral("git"));
        service.requestRefresh(tracked);
        check(waitUntil(
                  [&service]()
        {
            const auto values = service.repositoryStatuses();
            return !values.isEmpty() && values.first().error.isEmpty();
        }),
              QStringLiteral("a later successful status clears the error"));
    }

    // A nested repository is discovered and wins the path lookup.
    const QString nestedRoot = QDir { repository }.filePath(QStringLiteral("nested"));
    QDir {}.mkpath(nestedRoot);
    if (initRepository(nestedRoot))
    {
        const QString nestedFile = QDir { nestedRoot }.filePath(QStringLiteral("nested.txt"));
        writeFile(nestedFile, "nested\n");
        service.requestDiscovery();
        check(waitUntil(
                  [&service]()
        {
            return service.repositories().size() == 2;
        }),
              QStringLiteral("the nested repository is discovered"));
        service.requestRefresh(nestedFile);
        check(waitUntil(
                  [&service, &nestedFile]()
        {
            SuVcsFileStatus value;
            return service.statusForPath(nestedFile, &value);
        }),
              QStringLiteral("the nested repository status arrives"));
        SuVcsFileStatus value;
        QString root;
        check(service.statusForPath(nestedFile, &value, &root), QStringLiteral("the nested file has a status"));
        check(QFileInfo { root }.canonicalFilePath() == QFileInfo { nestedRoot }.canonicalFilePath(),
              QStringLiteral("statusForPath picks the innermost repository"));
    }

    // Application activation refreshes known repositories, with the 5 s throttle.
    const QString activationFile = QDir { repository }.filePath(QStringLiteral("activation.txt"));
    if (commitFile(repository, QStringLiteral("activation.txt"), "clean\n"))
    {
        settle();
        check(!hasFileStatus(&service, activationFile), QStringLiteral("a clean file has no status before activation"));
        check(writeFile(activationFile, "changed outside the IDE\n"),
              QStringLiteral("the activation fixture is edited on disk"));
        settle(300);
        // A directory watcher may report a content-only edit on some platforms (for example
        // macOS FSEvents) and not on others. Do not assert which path refreshes the file:
        // activation must start its own status job either way.

        service.resetActivationThrottleForTesting();
        service.resetStatusRunCountForTesting();
        qApp->applicationStateChanged(Qt::ApplicationActive);
        check(waitUntil(
                  [&service]()
        {
            return service.statusRunCountForTesting() >= 1;
        }),
              QStringLiteral("activation starts a status job"));
        check(waitUntil(
                  [&service, &activationFile]()
        {
            SuVcsFileStatus value;
            return service.statusForPath(activationFile, &value) && value.unstaged == SuVcsChangeKind::Modified;
        }),
              QStringLiteral("application activation refreshes the repository"));
        // Let any watcher-triggered refresh or duplicate notification finish so it cannot be
        // mistaken for the first activation's status job.
        settle(800);

        service.resetStatusRunCountForTesting();
        qApp->applicationStateChanged(Qt::ApplicationActive);
        settle(600);
        check(service.statusRunCountForTesting() == 0, QStringLiteral("a second activation inside 5 s is throttled"));
    }

    // Closing the project removes its repositories.
    SuProjectManager::instance()->close(QStringLiteral("project"));
    check(waitUntil(
              [&service]()
    {
        return service.repositories().isEmpty();
    }, 5000),
          QStringLiteral("closing the project removes the repositories"));
    check(removedSignals >= 1, QStringLiteral("repositoryRemoved is emitted"));

    service.stop();
    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
