// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// V5 repository operations against real temporary Git repositories: branch listing, fetch/pull/
// push through a local bare remote, merge, rebase with continue/skip/abort and the stash stack.

#include "TestTools.h"
#include "SuVcsServiceImpl.h"

#include "SuProjectManager.h"
#include "SuVcsService.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"
#include "TestGitProcess.h"

#include <QApplication>
#include <QCoreApplication>
#include <QcwPluginManager.h>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QcwSettings.h>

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
    if (!process.waitForStarted(5000) || !process.waitForFinished(30000))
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
    if (!process.waitForStarted(5000) || !process.waitForFinished(30000))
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
    if (!process.waitForStarted(5000) || !process.waitForFinished(30000))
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
    file.close();
    return true;
}

QByteArray readFile(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray {};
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
    return writeFile(QDir { path }.filePath(QStringLiteral("README.md")), "initial\n") &&
           runGit(path, { QStringLiteral("add"), QStringLiteral("README.md") }) &&
           runGit(path, { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("initial") });
}

bool commitFile(const QString& repository, const QString& relative, const QByteArray& text, const QString& message)
{
    if (!writeFile(QDir { repository }.filePath(relative), text))
    {
        return false;
    }
    return runGit(repository, { QStringLiteral("add"), relative }) &&
           runGit(repository,
                  { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), message,
                    QStringLiteral("--"), relative });
}

bool waitUntil(const std::function<bool()>& predicate, int timeoutMs = 20000)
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

struct Harness
{
    SuVcsServiceImpl service;
    QHash<quint64, SuVcsRemoteResult> remotes;
    QHash<quint64, SuVcsBranchListResult> branchLists;
    QHash<quint64, SuVcsBranchSwitchResult> branchSwitches;
    QHash<quint64, SuVcsPickResult> picks;
    QHash<quint64, SuVcsTagResult> tags;
    QHash<quint64, SuVcsTagListResult> tagLists;
    QHash<quint64, SuVcsTagDeleteResult> tagDeletes;
    QHash<quint64, SuVcsTagPushResult> tagPushes;
    QHash<quint64, SuVcsTagFetchResult> tagFetches;
    QHash<quint64, SuVcsIntegrationResult> integrations;
    QHash<quint64, SuVcsMultiStepResult> multiSteps;
    QHash<quint64, SuVcsStashResult> stashes;
    QHash<quint64, SuVcsStashListResult> stashLists;
    QHash<quint64, SuVcsStashFilesResult> stashFileLists;

    bool start()
    {
        QString error;
        QObject::connect(&service, &SuVcsService::remoteFinished, &service,
                         [this](const SuVcsRemoteResult& result)
        {
            remotes.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::branchesReady, &service,
                         [this](const SuVcsBranchListResult& result)
        {
            branchLists.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::branchSwitchFinished, &service,
                         [this](const SuVcsBranchSwitchResult& result)
        {
            branchSwitches.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::pickFinished, &service,
                         [this](const SuVcsPickResult& result)
        {
            picks.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::tagFinished, &service,
                         [this](const SuVcsTagResult& result)
        {
            tags.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::tagListReady, &service,
                         [this](const SuVcsTagListResult& result)
        {
            tagLists.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::tagDeleteFinished, &service,
                         [this](const SuVcsTagDeleteResult& result)
        {
            tagDeletes.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::tagPushFinished, &service,
                         [this](const SuVcsTagPushResult& result)
        {
            tagPushes.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::tagFetchFinished, &service,
                         [this](const SuVcsTagFetchResult& result)
        {
            tagFetches.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::integrationFinished, &service,
                         [this](const SuVcsIntegrationResult& result)
        {
            integrations.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::multiStepFinished, &service,
                         [this](const SuVcsMultiStepResult& result)
        {
            multiSteps.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::stashFinished, &service,
                         [this](const SuVcsStashResult& result)
        {
            stashes.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::stashListReady, &service,
                         [this](const SuVcsStashListResult& result)
        {
            stashLists.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::stashFilesReady, &service,
                         [this](const SuVcsStashFilesResult& result)
        {
            stashFileLists.insert(result.id, result);
        });
        return service.start(&error);
    }

    SuVcsRemoteResult remote(const QString& root, SuVcsRemoteOperation operation)
    {
        const quint64 id = service.requestRemote({ root, operation });
        if (!waitUntil([this, id]()
        {
            return remotes.contains(id);
        }))
        {
            check(false, QStringLiteral("the remote answer arrives"));
            return {};
        }
        const SuVcsRemoteResult result = remotes.value(id);
        check(result.id == id, QStringLiteral("the remote answer carries the request id"));
        return result;
    }

    SuVcsBranchListResult branches(const QString& root)
    {
        const quint64 id = service.requestBranches({ root });
        if (!waitUntil([this, id]()
        {
            return branchLists.contains(id);
        }))
        {
            check(false, QStringLiteral("the branch list answer arrives"));
            return {};
        }
        const SuVcsBranchListResult result = branchLists.value(id);
        check(result.id == id, QStringLiteral("the branch list answer carries the request id"));
        return result;
    }

    SuVcsBranchSwitchResult switchBranch(const QString& root, const QString& branch, bool create = false)
    {
        const quint64 id = service.requestBranchSwitch({ root, branch, create });
        if (!waitUntil([this, id]()
        {
            return branchSwitches.contains(id);
        }))
        {
            check(false, QStringLiteral("the branch switch answer arrives"));
            return {};
        }
        const SuVcsBranchSwitchResult result = branchSwitches.value(id);
        check(result.id == id, QStringLiteral("the branch switch answer carries the request id"));
        return result;
    }

    SuVcsTagPushResult pushTag(const QString& root, const QString& name)
    {
        const quint64 id = service.requestPushTag({ root, name });
        if (!waitUntil([this, id]()
        {
            return tagPushes.contains(id);
        }))
        {
            check(false, QStringLiteral("the tag push answer arrives"));
            return {};
        }
        return tagPushes.value(id);
    }

    SuVcsTagFetchResult fetchTags(const QString& root)
    {
        const quint64 id = service.requestFetchTags({ root });
        if (!waitUntil([this, id]()
        {
            return tagFetches.contains(id);
        }))
        {
            check(false, QStringLiteral("the tag fetch answer arrives"));
            return {};
        }
        return tagFetches.value(id);
    }

    SuVcsTagListResult tagsFor(const QString& root)
    {
        const quint64 id = service.requestTags({ root });
        if (!waitUntil([this, id]()
        {
            return tagLists.contains(id);
        }))
        {
            check(false, QStringLiteral("the tag list answer arrives"));
            return {};
        }
        return tagLists.value(id);
    }

    SuVcsTagDeleteResult deleteTag(const QString& root, const QString& name)
    {
        const quint64 id = service.requestDeleteTag({ root, name });
        if (!waitUntil([this, id]()
        {
            return tagDeletes.contains(id);
        }))
        {
            check(false, QStringLiteral("the tag delete answer arrives"));
            return {};
        }
        return tagDeletes.value(id);
    }

    SuVcsPickResult pick(const QString& root, const QString& commitId, SuVcsCommitAction action)
    {
        const quint64 id = service.requestPick({ root, commitId, action });
        if (!waitUntil([this, id]()
        {
            return picks.contains(id);
        }))
        {
            check(false, QStringLiteral("the pick answer arrives"));
            return {};
        }
        const SuVcsPickResult result = picks.value(id);
        check(result.id == id, QStringLiteral("the pick answer carries the request id"));
        return result;
    }

    SuVcsTagResult createTag(const QString& root, const QString& name, const QString& commitId = {})
    {
        const quint64 id = service.requestCreateTag({ root, name, commitId });
        if (!waitUntil([this, id]()
        {
            return tags.contains(id);
        }))
        {
            check(false, QStringLiteral("the tag answer arrives"));
            return {};
        }
        const SuVcsTagResult result = tags.value(id);
        check(result.id == id, QStringLiteral("the tag answer carries the request id"));
        return result;
    }

    SuVcsIntegrationResult integrate(const QString& root, const QString& revision, SuVcsIntegrationKind kind)
    {
        const quint64 id = service.requestIntegration({ root, revision, kind });
        if (!waitUntil([this, id]()
        {
            return integrations.contains(id);
        }))
        {
            check(false, QStringLiteral("the integration answer arrives"));
            return {};
        }
        const SuVcsIntegrationResult result = integrations.value(id);
        check(result.id == id, QStringLiteral("the integration answer carries the request id"));
        return result;
    }

    SuVcsMultiStepResult
    multiStep(const QString& root, SuVcsOperation operation, SuVcsMultiStepAction action)
    {
        const quint64 id = service.requestMultiStep({ root, operation, action });
        if (!waitUntil([this, id]()
        {
            return multiSteps.contains(id);
        }))
        {
            check(false, QStringLiteral("the multi-step answer arrives"));
            return {};
        }
        const SuVcsMultiStepResult result = multiSteps.value(id);
        check(result.id == id, QStringLiteral("the multi-step answer carries the request id"));
        return result;
    }

    SuVcsStashResult stash(const SuVcsStashRequest& request)
    {
        const quint64 id = service.requestStash(request);
        if (!waitUntil([this, id]()
        {
            return stashes.contains(id);
        }))
        {
            check(false, QStringLiteral("the stash answer arrives"));
            return {};
        }
        const SuVcsStashResult result = stashes.value(id);
        check(result.id == id, QStringLiteral("the stash answer carries the request id"));
        return result;
    }

    SuVcsStashFilesResult stashFiles(const QString& root, int index)
    {
        const quint64 id = service.requestStashFiles({ root, index });
        if (!waitUntil([this, id]()
        {
            return stashFileLists.contains(id);
        }))
        {
            check(false, QStringLiteral("the stash files answer arrives"));
            return {};
        }
        const SuVcsStashFilesResult result = stashFileLists.value(id);
        check(result.id == id, QStringLiteral("the stash files answer carries the request id"));
        return result;
    }

    SuVcsStashListResult stashList(const QString& root)
    {
        const quint64 id = service.requestStashList({ root });
        if (!waitUntil([this, id]()
        {
            return stashLists.contains(id);
        }))
        {
            check(false, QStringLiteral("the stash list answer arrives"));
            return {};
        }
        const SuVcsStashListResult result = stashLists.value(id);
        check(result.id == id, QStringLiteral("the stash list answer carries the request id"));
        return result;
    }
};

bool hasBranch(const SuVcsBranchListResult& result, const QString& name)
{
    for (const SuVcsBranch& branch : result.branches)
    {
        if (branch.name == name)
        {
            return true;
        }
    }
    return false;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-operations-test"));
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

    const QString workspaceName = QStringLiteral("vcs-operations-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    check(QcwPluginManager::instance()->registerPlugin(&creator),
          QStringLiteral("the test project creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    if (!temporary.isValid())
    {
        QTextStream { stderr } << "FAIL: no temporary directory\n";
        return 1;
    }

    const auto addProject = [&creator](const QString& name, const QString& path)
    {
        QString projectError;
        SuProject* project = creator.create(name, path, &projectError);
        check(project != nullptr, QStringLiteral("the %1 project is created: %2").arg(name, projectError));
        if (!project)
        {
            return false;
        }
        const auto [added, addError] = SuProjectManager::instance()->add(project);
        check(added, QStringLiteral("the %1 project is added: %2").arg(name, addError));
        if (added && !SuProjectManager::instance()->getByName(name)->isOpened())
        {
            SuProjectManager::instance()->open(name);
        }
        return added;
    };

    // --- Merge / rebase / stash fixture ------------------------------------------------
    const QString repository = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    if (!addProject(QStringLiteral("project"), repository) || !initRepository(repository))
    {
        return 1;
    }
    const auto path = [&repository](const QString& relative)
    {
        return QDir { repository }.filePath(relative);
    };

    // A clean merge: feature-merge adds one file, main adds another.
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"),
                         QStringLiteral("feature-merge") });
    commitFile(repository, QStringLiteral("feature.txt"), "feature\n", QStringLiteral("feature"));
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    commitFile(repository, QStringLiteral("main.txt"), "main\n", QStringLiteral("main"));
    // A clean rebase: rebase-topic rewrites its commit onto the advanced main.
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"),
                         QStringLiteral("rebase-topic") });
    commitFile(repository, QStringLiteral("rebase-topic.txt"), "topic\n", QStringLiteral("topic"));
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    commitFile(repository, QStringLiteral("main-2.txt"), "main2\n", QStringLiteral("main2"));
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("rebase-topic") });
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });

    // A merge that conflicts on shared.txt.
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"),
                         QStringLiteral("conflict-branch") });
    commitFile(repository, QStringLiteral("shared.txt"), "theirs\n", QStringLiteral("theirs"));
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    commitFile(repository, QStringLiteral("shared.txt"), "ours\n", QStringLiteral("ours"));

    // A rebase that conflicts, to be continued after resolving.
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"),
                         QStringLiteral("rebase-continue") });
    commitFile(repository, QStringLiteral("rebase-shared.txt"), "topic\n", QStringLiteral("rebase topic"));
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    commitFile(repository, QStringLiteral("rebase-shared.txt"), "main\n", QStringLiteral("rebase main"));
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("rebase-continue") });

    // A rebase that conflicts and is aborted.
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"),
                         QStringLiteral("rebase-abort") });
    commitFile(repository, QStringLiteral("abort-shared.txt"), "topic\n", QStringLiteral("abort topic"));
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    commitFile(repository, QStringLiteral("abort-shared.txt"), "main\n", QStringLiteral("abort main"));
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("rebase-abort") });
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });

    // --- Remote fixture: a bare remote and a clone that gets ahead ---------------------
    const QString remoteRepository = QDir { temporary.path() }.filePath(QStringLiteral("remote-project"));
    const QString bareRemote = QDir { temporary.path() }.filePath(QStringLiteral("remote.git"));
    if (!addProject(QStringLiteral("remote-project"), remoteRepository) || !initRepository(remoteRepository))
    {
        return 1;
    }
    check(runGit(temporary.path(),
                 { QStringLiteral("init"), QStringLiteral("--bare"), QStringLiteral("-q"),
                   QStringLiteral("-b"), QStringLiteral("main"), bareRemote }),
          QStringLiteral("the bare remote is created"));
    runGit(remoteRepository, { QStringLiteral("remote"), QStringLiteral("add"), QStringLiteral("origin"), bareRemote });
    check(runGit(remoteRepository,
                 { QStringLiteral("push"), QStringLiteral("-q"), QStringLiteral("-u"),
                   QStringLiteral("origin"), QStringLiteral("main") }),
          QStringLiteral("the initial commit is pushed"));

    const QString otherClone = QDir { temporary.path() }.filePath(QStringLiteral("other-clone"));
    check(runGit(temporary.path(), { QStringLiteral("clone"), QStringLiteral("-q"), bareRemote, otherClone }),
          QStringLiteral("the other clone is created"));
    runGit(otherClone, { QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Gusu Test") });
    runGit(otherClone, { QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("gusu@example.com") });
    runGit(otherClone, { QStringLiteral("config"), QStringLiteral("commit.gpgsign"), QStringLiteral("false") });
    check(commitFile(otherClone, QStringLiteral("remote.txt"), "from other\n", QStringLiteral("from other")) &&
              runGit(otherClone, { QStringLiteral("push"), QStringLiteral("-q"), QStringLiteral("origin"),
                                   QStringLiteral("main") }),
          QStringLiteral("the other clone pushes a commit"));

    Harness harness;
    check(harness.start(), QStringLiteral("the VCS service starts"));
    check(waitUntil(
              [&harness]()
    {
        return harness.service.repositories().size() == 2 &&
               harness.service.repositoryStatuses().size() == 2;
    }),
          QStringLiteral("discovery and both repository statuses arrive"));
    if (harness.service.repositories().size() != 2)
    {
        return 1;
    }

    QString root;
    QString remoteRoot;
    for (const SuVcsRepository& repositoryInfo : harness.service.repositories())
    {
        if (QFileInfo { repositoryInfo.root }.fileName() == QStringLiteral("project"))
        {
            root = repositoryInfo.root;
        }
        else if (QFileInfo { repositoryInfo.root }.fileName() == QStringLiteral("remote-project"))
        {
            remoteRoot = repositoryInfo.root;
        }
    }
    check(!root.isEmpty() && !remoteRoot.isEmpty(), QStringLiteral("both repository roots are known"));
    if (root.isEmpty() || remoteRoot.isEmpty())
    {
        return 1;
    }

    // --- Branch list ------------------------------------------------------------------
    {
        const SuVcsBranchListResult result = harness.branches(root);
        check(result.success, QStringLiteral("the branch list succeeds: %1").arg(result.error));
        check(hasBranch(result, QStringLiteral("main")), QStringLiteral("the branch list has main"));
        check(hasBranch(result, QStringLiteral("feature-merge")),
              QStringLiteral("the branch list has a feature branch"));
        for (const SuVcsBranch& branch : result.branches)
        {
            if (branch.name == QStringLiteral("main"))
            {
                check(branch.current && !branch.remote, QStringLiteral("main is the current local branch"));
            }
        }
    }

    // --- Branch switch / create -------------------------------------------------------
    {
        const SuVcsBranchSwitchResult switched =
            harness.switchBranch(root, QStringLiteral("feature-merge"));
        check(switched.success, QStringLiteral("switching to an existing branch succeeds: %1").arg(switched.error));
        check(gitOutput(root, { QStringLiteral("branch"), QStringLiteral("--show-current") }).trimmed() ==
                  QStringLiteral("feature-merge"),
              QStringLiteral("the working tree is on the switched branch"));
        const SuVcsBranchSwitchResult back = harness.switchBranch(root, QStringLiteral("main"));
        check(back.success, QStringLiteral("switching back to main succeeds: %1").arg(back.error));

        const SuVcsBranchSwitchResult created =
            harness.switchBranch(root, QStringLiteral("created-by-test"), true);
        check(created.success, QStringLiteral("creating a branch from HEAD succeeds: %1").arg(created.error));
        check(gitOutput(root, { QStringLiteral("branch"), QStringLiteral("--show-current") }).trimmed() ==
                  QStringLiteral("created-by-test") &&
                  !gitOutput(root, { QStringLiteral("rev-parse"), QStringLiteral("--verify"),
                                     QStringLiteral("refs/heads/created-by-test") })
                       .trimmed()
                       .isEmpty(),
              QStringLiteral("the created branch exists and is checked out"));
        harness.switchBranch(root, QStringLiteral("main"));

        const SuVcsBranchSwitchResult missing =
            harness.switchBranch(root, QStringLiteral("does-not-exist"));
        check(!missing.success && !missing.error.isEmpty(),
              QStringLiteral("switching to a missing branch reports Git's error"));
        const SuVcsBranchSwitchResult invalid =
            harness.switchBranch(root, QStringLiteral("--orphan"));
        check(!invalid.success && !invalid.error.isEmpty(),
              QStringLiteral("an option-like branch name is refused"));
        const SuVcsBranchSwitchResult unknown = harness.switchBranch(
            QDir { temporary.path() }.filePath(QStringLiteral("nowhere")), QStringLiteral("main"));
        check(!unknown.success && !unknown.error.isEmpty(),
              QStringLiteral("an unknown repository is refused for a branch switch"));
    }

    // --- Cherry-pick / revert / tag ----------------------------------------------------
    {
        runGit(root, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"),
                       QStringLiteral("pick-topic") });
        commitFile(root, QStringLiteral("pick.txt"), "picked\n", QStringLiteral("pick topic"));
        const QString pickedCommit =
            gitOutput(root, { QStringLiteral("rev-parse"), QStringLiteral("HEAD") }).trimmed();
        runGit(root, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });

        const SuVcsPickResult cherry = harness.pick(root, pickedCommit, SuVcsCommitAction::CherryPick);
        check(cherry.success && !cherry.conflicts,
              QStringLiteral("cherry-picking a clean commit succeeds: %1").arg(cherry.error));
        check(readFile(QDir { root }.filePath(QStringLiteral("pick.txt"))) == QByteArray { "picked\n" },
              QStringLiteral("the cherry-pick applies the commit content"));
        const QString cherryCommit =
            gitOutput(root, { QStringLiteral("rev-parse"), QStringLiteral("HEAD") }).trimmed();

        const SuVcsPickResult revert = harness.pick(root, cherryCommit, SuVcsCommitAction::Revert);
        check(revert.success && !revert.conflicts,
              QStringLiteral("reverting a clean commit succeeds: %1").arg(revert.error));
        check(!QFileInfo::exists(QDir { root }.filePath(QStringLiteral("pick.txt"))),
              QStringLiteral("the revert undoes the cherry-pick"));

        runGit(root, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"),
                       QStringLiteral("pick-conflict") });
        commitFile(root, QStringLiteral("shared.txt"), "pick side\n", QStringLiteral("pick conflict"));
        const QString conflictPick =
            gitOutput(root, { QStringLiteral("rev-parse"), QStringLiteral("HEAD") }).trimmed();
        runGit(root, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
        commitFile(root, QStringLiteral("shared.txt"), "main side\n", QStringLiteral("main side"));
        const QString statusBeforePick =
            gitOutput(root, { QStringLiteral("status"), QStringLiteral("--porcelain") });
        const SuVcsPickResult conflicted =
            harness.pick(root, conflictPick, SuVcsCommitAction::CherryPick);
        check(conflicted.success && conflicted.conflicts,
              QStringLiteral("a conflicting cherry-pick reports the in-progress state: %1").arg(conflicted.error));
        const SuVcsMultiStepResult aborted =
            harness.multiStep(root, SuVcsOperation::CherryPick, SuVcsMultiStepAction::Abort);
        check(aborted.success, QStringLiteral("aborting the cherry-pick succeeds: %1").arg(aborted.error));
        check(gitOutput(root, { QStringLiteral("status"), QStringLiteral("--porcelain") }) == statusBeforePick,
              QStringLiteral("the aborted cherry-pick restores the previous worktree state"));

        const SuVcsTagResult tag = harness.createTag(root, QStringLiteral("v-test"), pickedCommit);
        check(tag.success, QStringLiteral("creating a lightweight tag succeeds: %1").arg(tag.error));
        check(gitOutput(root, { QStringLiteral("tag"), QStringLiteral("--list"), QStringLiteral("v-test") })
                      .trimmed() == QStringLiteral("v-test"),
              QStringLiteral("the tag points at the requested commit"));
        check(!harness.createTag(root, QStringLiteral("v-test"), pickedCommit).success,
              QStringLiteral("a duplicate tag is refused"));
        const SuVcsTagListResult tagList = harness.tagsFor(root);
        check(tagList.success && tagList.tags.size() == 1 && tagList.tags.first().name == QStringLiteral("v-test") &&
                  tagList.tags.first().commitId == pickedCommit,
              QStringLiteral("the tag list names the tag and its target commit"));
        check(harness.deleteTag(root, QStringLiteral("v-test")).success,
              QStringLiteral("deleting the tag succeeds"));
        check(harness.tagsFor(root).tags.isEmpty(), QStringLiteral("the deleted tag is gone"));
        check(!harness.deleteTag(root, QStringLiteral("v-test")).success,
              QStringLiteral("deleting a missing tag is refused"));
        check(!harness.tagsFor(QDir { temporary.path() }.filePath(QStringLiteral("nowhere"))).success,
              QStringLiteral("an unknown repository is refused for the tag list"));
        check(!harness.createTag(root, QStringLiteral("bad name"), pickedCommit).success,
              QStringLiteral("a tag name with whitespace is refused"));
        check(!harness.createTag(QDir { temporary.path() }.filePath(QStringLiteral("nowhere")),
                                 QStringLiteral("v-x"))
                   .success,
              QStringLiteral("an unknown repository is refused for a tag"));
    }

    // --- Clean merge ------------------------------------------------------------------
    {
        const SuVcsIntegrationResult result =
            harness.integrate(root, QStringLiteral("feature-merge"), SuVcsIntegrationKind::Merge);
        check(result.success && !result.conflicts,
              QStringLiteral("merging feature-merge succeeds: %1").arg(result.error));
        check(QFileInfo::exists(path(QStringLiteral("feature.txt"))),
              QStringLiteral("the merged file is in the working tree"));
        check(!QFileInfo { QDir { root }.filePath(QStringLiteral(".git/MERGE_HEAD")) }.exists(),
              QStringLiteral("the merge is not left in progress"));
    }

    // --- Merge conflict + abort -------------------------------------------------------
    {
        const SuVcsIntegrationResult result =
            harness.integrate(root, QStringLiteral("conflict-branch"), SuVcsIntegrationKind::Merge);
        check(result.success && result.conflicts,
              QStringLiteral("a conflicting merge is reported as an in-progress conflict: %1").arg(result.error));
        check(QFileInfo::exists(QDir { root }.filePath(QStringLiteral(".git/MERGE_HEAD"))),
              QStringLiteral("MERGE_HEAD exists after the conflict"));
        check(waitUntil(
                  [&harness, &root]()
        {
            for (const SuVcsRepositoryStatus& status : harness.service.repositoryStatuses())
            {
                if (QDir::cleanPath(status.root) == QDir::cleanPath(root))
                {
                    return status.operation == SuVcsOperation::Merge;
                }
            }
            return false;
        }),
              QStringLiteral("the status refresh reports the merge in progress"));

        const SuVcsMultiStepResult abort =
            harness.multiStep(root, SuVcsOperation::Merge, SuVcsMultiStepAction::Abort);
        check(abort.success, QStringLiteral("aborting the merge succeeds: %1").arg(abort.error));
        check(!QFileInfo::exists(QDir { root }.filePath(QStringLiteral(".git/MERGE_HEAD"))),
              QStringLiteral("aborting the merge removes MERGE_HEAD"));
    }

    // --- Clean rebase -----------------------------------------------------------------
    {
        runGit(root, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("rebase-topic") });
        const SuVcsIntegrationResult result =
            harness.integrate(root, QStringLiteral("main"), SuVcsIntegrationKind::Rebase);
        check(result.success && !result.conflicts,
              QStringLiteral("rebasing rebase-topic onto main succeeds: %1").arg(result.error));
        check(gitOutput(root, { QStringLiteral("branch"), QStringLiteral("--show-current") }).trimmed() ==
                  QStringLiteral("rebase-topic") &&
                  QFileInfo::exists(path(QStringLiteral("rebase-topic.txt"))),
              QStringLiteral("the rebased branch keeps its commit"));
        runGit(root, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    }

    // --- Rebase conflict, resolve, continue -------------------------------------------
    {
        runGit(root, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("rebase-continue") });
        const SuVcsIntegrationResult result =
            harness.integrate(root, QStringLiteral("main"), SuVcsIntegrationKind::Rebase);
        check(result.success && result.conflicts,
              QStringLiteral("a conflicting rebase is reported as an in-progress conflict: %1").arg(result.error));

        const SuVcsMultiStepResult stillConflicted =
            harness.multiStep(root, SuVcsOperation::Rebase, SuVcsMultiStepAction::Continue);
        check(stillConflicted.success && stillConflicted.conflicts,
              QStringLiteral("continuing with unresolved conflicts reports them again"));

        check(writeFile(path(QStringLiteral("rebase-shared.txt")), "resolved\n") &&
                  runGit(root, { QStringLiteral("add"), QStringLiteral("rebase-shared.txt") }),
              QStringLiteral("the rebase conflict is resolved and staged"));
        const SuVcsMultiStepResult continued =
            harness.multiStep(root, SuVcsOperation::Rebase, SuVcsMultiStepAction::Continue);
        check(continued.success && !continued.conflicts,
              QStringLiteral("continuing the resolved rebase succeeds: %1").arg(continued.error));
        check(!QFileInfo { QDir { root }.filePath(QStringLiteral(".git/rebase-merge")) }.exists() &&
                  !QFileInfo { QDir { root }.filePath(QStringLiteral(".git/rebase-apply")) }.exists(),
              QStringLiteral("the rebase left no state behind"));
        check(readFile(path(QStringLiteral("rebase-shared.txt"))) == QByteArray { "resolved\n" },
              QStringLiteral("the resolved content is in the working tree"));
        runGit(root, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    }

    // --- Rebase conflict + abort ------------------------------------------------------
    {
        runGit(root, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("rebase-abort") });
        const SuVcsIntegrationResult result =
            harness.integrate(root, QStringLiteral("main"), SuVcsIntegrationKind::Rebase);
        check(result.success && result.conflicts,
              QStringLiteral("the second conflicting rebase stops with conflicts"));
        const SuVcsMultiStepResult aborted =
            harness.multiStep(root, SuVcsOperation::Rebase, SuVcsMultiStepAction::Abort);
        check(aborted.success, QStringLiteral("aborting the rebase succeeds: %1").arg(aborted.error));
        check(gitOutput(root, { QStringLiteral("branch"), QStringLiteral("--show-current") }).trimmed() ==
                  QStringLiteral("rebase-abort"),
              QStringLiteral("aborting the rebase restores the original branch"));
        runGit(root, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    }

    // --- Multi-step requests validate the operation -----------------------------------
    {
        SuVcsMultiStepResult invalid;
        const quint64 id = harness.service.requestMultiStep(
            { root, SuVcsOperation::Rebase, SuVcsMultiStepAction::Continue });
        check(waitUntil(
                  [&harness, id]()
        {
            return harness.multiSteps.contains(id);
        }),
              QStringLiteral("an invalid multi-step request is still answered"));
        invalid = harness.multiSteps.value(id);
        check(!invalid.success && !invalid.error.isEmpty(),
              QStringLiteral("continuing without an operation is refused: %1").arg(invalid.error));
    }

    // --- Stash push/list/pop ----------------------------------------------------------
    {
        check(writeFile(path(QStringLiteral("README.md")), "stashed change\n") &&
                  writeFile(path(QStringLiteral("untracked-stash.txt")), "untracked\n") &&
                  writeFile(path(QStringLiteral("staged-stash.txt")), "staged\n") &&
                  runGit(root, { QStringLiteral("add"), QStringLiteral("staged-stash.txt") }),
              QStringLiteral("the stash fixture changes the tree"));

        SuVcsStashRequest request;
        request.root = root;
        request.action = SuVcsStashAction::Push;
        request.message = QStringLiteral("work in progress");
        request.includeUntracked = true;
        const SuVcsStashResult pushed = harness.stash(request);
        check(pushed.success, QStringLiteral("stashing the changes succeeds: %1").arg(pushed.error));
        check(readFile(path(QStringLiteral("README.md"))).isEmpty() == false &&
                  !QFileInfo::exists(path(QStringLiteral("untracked-stash.txt"))) &&
                  !QFileInfo::exists(path(QStringLiteral("staged-stash.txt"))),
              QStringLiteral("the stash restores a clean working tree including untracked files"));

        const SuVcsStashListResult list = harness.stashList(root);
        check(list.success && list.entries.size() == 1,
              QStringLiteral("the stash list has one entry: %1").arg(list.error));
        if (list.entries.size() == 1)
        {
            check(list.entries.first().index == 0 &&
                      list.entries.first().message.contains(QStringLiteral("work in progress")),
                  QStringLiteral("the stash entry keeps its message: %1").arg(list.entries.first().message));
        }

        const SuVcsStashFilesResult stashedFiles = harness.stashFiles(root, 0);
        check(stashedFiles.success, QStringLiteral("reading the stash's files succeeds: %1").arg(stashedFiles.error));
        QStringList stashedPaths;
        for (const SuVcsCommitFile& file : stashedFiles.files)
        {
            stashedPaths.append(file.path);
        }
        check(stashedPaths.contains(QStringLiteral("README.md")) &&
                  stashedPaths.contains(QStringLiteral("staged-stash.txt")),
              QStringLiteral("the stash file list names the tracked changes: %1")
                  .arg(stashedPaths.join(QStringLiteral(", "))));

        SuVcsStashRequest pop;
        pop.root = root;
        pop.action = SuVcsStashAction::Pop;
        pop.index = 0;
        const SuVcsStashResult popped = harness.stash(pop);
        check(popped.success, QStringLiteral("popping the stash succeeds: %1").arg(popped.error));
        check(readFile(path(QStringLiteral("README.md"))) == QByteArray { "stashed change\n" } &&
                  QFileInfo::exists(path(QStringLiteral("untracked-stash.txt"))),
              QStringLiteral("popping the stash restores the changes"));
        check(harness.stashList(root).entries.isEmpty(), QStringLiteral("the popped stash is removed"));

        // Drop: stash again, then remove the entry without applying it.
        check(writeFile(path(QStringLiteral("README.md")), "dropped change\n"),
              QStringLiteral("the drop fixture changes the tree"));
        SuVcsStashRequest pushAgain;
        pushAgain.root = root;
        pushAgain.action = SuVcsStashAction::Push;
        pushAgain.includeUntracked = false;
        check(harness.stash(pushAgain).success, QStringLiteral("the second stash succeeds"));
        SuVcsStashRequest drop;
        drop.root = root;
        drop.action = SuVcsStashAction::Drop;
        drop.index = 0;
        check(harness.stash(drop).success, QStringLiteral("dropping the stash succeeds"));
        check(harness.stashList(root).entries.isEmpty(), QStringLiteral("the dropped stash is removed"));
        check(readFile(path(QStringLiteral("README.md"))) != QByteArray { "dropped change\n" },
              QStringLiteral("dropping a stash does not reapply its changes"));

        // Partial stash: only the selected untracked file leaves the worktree.
        check(writeFile(path(QStringLiteral("partial-a.txt")), "partial a\n") &&
                  writeFile(path(QStringLiteral("partial-b.txt")), "partial b\n"),
              QStringLiteral("the partial-stash fixture creates two untracked files"));
        SuVcsStashRequest partial;
        partial.root = root;
        partial.action = SuVcsStashAction::Push;
        partial.message = QStringLiteral("partial");
        partial.includeUntracked = true;
        partial.paths = { path(QStringLiteral("partial-a.txt")) };
        const SuVcsStashResult partialResult = harness.stash(partial);
        check(partialResult.success,
              QStringLiteral("stashing one selected file succeeds: %1").arg(partialResult.error));
        check(!QFileInfo::exists(path(QStringLiteral("partial-a.txt"))) &&
                  QFileInfo::exists(path(QStringLiteral("partial-b.txt"))),
              QStringLiteral("only the selected file leaves the worktree"));
        const SuVcsStashFilesResult partialFiles = harness.stashFiles(root, 0);
        check(partialFiles.success && partialFiles.files.size() == 1 &&
                  partialFiles.files.first().path == QStringLiteral("partial-a.txt"),
              QStringLiteral("the partial stash's file list is exactly the selected file"));
        SuVcsStashRequest dropPartial;
        dropPartial.root = root;
        dropPartial.action = SuVcsStashAction::Drop;
        dropPartial.index = 0;
        check(harness.stash(dropPartial).success, QStringLiteral("the partial stash can be dropped"));
        QFile::remove(path(QStringLiteral("partial-b.txt")));
    }

    // --- Fetch / pull / push through a local bare remote ------------------------------
    {
        const SuVcsRemoteResult fetched =
            harness.remote(remoteRoot, SuVcsRemoteOperation::Fetch);
        check(fetched.success, QStringLiteral("fetch succeeds: %1").arg(fetched.error));
        const SuVcsBranchListResult branches = harness.branches(remoteRoot);
        check(branches.success && hasBranch(branches, QStringLiteral("origin/main")),
              QStringLiteral("fetch creates the origin/main remote-tracking branch"));

        const SuVcsRemoteResult pulled = harness.remote(remoteRoot, SuVcsRemoteOperation::Pull);
        check(pulled.success, QStringLiteral("fast-forward pull succeeds: %1").arg(pulled.error));
        check(readFile(QDir { remoteRoot }.filePath(QStringLiteral("remote.txt"))) == QByteArray { "from other\n" },
              QStringLiteral("pull brings the remote commit into the working tree"));

        check(commitFile(remoteRoot, QStringLiteral("local.txt"), "local\n", QStringLiteral("local")) &&
                  harness.remote(remoteRoot, SuVcsRemoteOperation::Push).success,
              QStringLiteral("push publishes the local commit"));
        check(gitOutput(temporary.path(),
                        { QStringLiteral("--git-dir"), bareRemote, QStringLiteral("log"),
                          QStringLiteral("-1"), QStringLiteral("--format=%s") })
                      .trimmed() == QStringLiteral("local"),
              QStringLiteral("the remote received the pushed commit"));

        check(harness.createTag(remoteRoot, QStringLiteral("push-tag")).success,
              QStringLiteral("the push-tag fixture is created"));
        const SuVcsTagPushResult pushedTag = harness.pushTag(remoteRoot, QStringLiteral("push-tag"));
        check(pushedTag.success, QStringLiteral("pushing a tag succeeds: %1").arg(pushedTag.error));
        check(gitOutput(temporary.path(), { QStringLiteral("--git-dir"), bareRemote,
                                            QStringLiteral("tag"), QStringLiteral("--list"),
                                            QStringLiteral("push-tag") })
                      .trimmed() == QStringLiteral("push-tag"),
              QStringLiteral("the remote received the pushed tag"));
        check(harness.deleteTag(remoteRoot, QStringLiteral("push-tag")).success,
              QStringLiteral("the local tag is deleted before the fetch"));
        check(harness.tagsFor(remoteRoot).tags.isEmpty(),
              QStringLiteral("the local tag list is empty after deletion"));
        const SuVcsTagFetchResult fetchedTags = harness.fetchTags(remoteRoot);
        check(fetchedTags.success, QStringLiteral("fetching tags succeeds: %1").arg(fetchedTags.error));
        check(harness.tagsFor(remoteRoot).tags.size() == 1,
              QStringLiteral("fetching tags restores the remote tag"));
    }

    // --- Publishing a branch that has no upstream yet ----------------------------------
    {
        check(harness.switchBranch(remoteRoot, QStringLiteral("publish-me"), true).success,
              QStringLiteral("a new local branch is created and checked out"));
        check(commitFile(remoteRoot, QStringLiteral("publish.txt"), "publish\n",
                         QStringLiteral("publish me")),
              QStringLiteral("the new branch gets a commit"));

        const SuVcsRemoteResult published = harness.remote(remoteRoot, SuVcsRemoteOperation::Push);
        check(published.success,
              QStringLiteral("push publishes a branch that has no upstream: %1").arg(published.error));
        check(gitOutput(temporary.path(), { QStringLiteral("--git-dir"), bareRemote,
                                            QStringLiteral("rev-parse"), QStringLiteral("--verify"),
                                            QStringLiteral("refs/heads/publish-me") })
                      .trimmed()
                      .size() == 40,
              QStringLiteral("the remote received the new branch"));
        check(gitOutput(remoteRoot, { QStringLiteral("rev-parse"), QStringLiteral("--abbrev-ref"),
                                      QStringLiteral("publish-me@{upstream}") })
                      .trimmed() == QStringLiteral("origin/publish-me"),
              QStringLiteral("publishing a branch records its upstream"));
        check(harness.remote(remoteRoot, SuVcsRemoteOperation::Push).success,
              QStringLiteral("the published branch keeps pushing through its upstream"));

        check(harness.switchBranch(remoteRoot, QStringLiteral("main")).success,
              QStringLiteral("the test switches back to main"));
    }

    // --- Merge pull (configured strategy) ---------------------------------------------
    {
        check(runGit(otherClone, { QStringLiteral("pull"), QStringLiteral("-q"), QStringLiteral("--ff-only") }) &&
                  commitFile(otherClone, QStringLiteral("remote2.txt"), "remote 2\n",
                             QStringLiteral("remote two")) &&
                  runGit(otherClone, { QStringLiteral("push"), QStringLiteral("-q"), QStringLiteral("origin"),
                                       QStringLiteral("main") }),
              QStringLiteral("the other clone advances the remote again"));
        check(commitFile(remoteRoot, QStringLiteral("local2.txt"), "local 2\n", QStringLiteral("local two")),
              QStringLiteral("the local clone creates a divergent commit"));

        QSettings settings = QcwSettings::get();
        settings.setValue(QStringLiteral("gusu/vcs/pullMode"), QStringLiteral("merge"));
        const SuVcsRemoteResult pulled = harness.remote(remoteRoot, SuVcsRemoteOperation::Pull);
        check(pulled.success, QStringLiteral("a merge pull succeeds on diverged branches: %1").arg(pulled.error));
        check(gitOutput(remoteRoot, { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--pretty=%P") })
                      .trimmed()
                      .split(QLatin1Char { ' ' }, Qt::SkipEmptyParts)
                      .size() == 2,
              QStringLiteral("the merge pull created a merge commit"));
        settings.setValue(QStringLiteral("gusu/vcs/pullMode"), QStringLiteral("ff-only"));
    }

    // --- Rebase pull (configured strategy) --------------------------------------------
    {
        // Publish the merge so the other clone can start from the same history, then make a
        // fresh divergence: a remote commit and a local commit on top of it.
        check(harness.remote(remoteRoot, SuVcsRemoteOperation::Push).success,
              QStringLiteral("the merge commit is published before the rebase test"));
        check(runGit(otherClone, { QStringLiteral("pull"), QStringLiteral("-q"), QStringLiteral("--ff-only") }) &&
                  commitFile(otherClone, QStringLiteral("remote3.txt"), "remote 3\n",
                             QStringLiteral("remote three")) &&
                  runGit(otherClone, { QStringLiteral("push"), QStringLiteral("-q"), QStringLiteral("origin"),
                                       QStringLiteral("main") }),
              QStringLiteral("the other clone advances the remote for the rebase test"));
        check(commitFile(remoteRoot, QStringLiteral("local3.txt"), "local 3\n",
                         QStringLiteral("local three")),
              QStringLiteral("the local clone creates a commit to replay"));

        QSettings settings = QcwSettings::get();
        settings.setValue(QStringLiteral("gusu/vcs/pullMode"), QStringLiteral("rebase"));
        const SuVcsRemoteResult pulled = harness.remote(remoteRoot, SuVcsRemoteOperation::Pull);
        check(pulled.success, QStringLiteral("a rebase pull succeeds on diverged branches: %1").arg(pulled.error));
        check(gitOutput(remoteRoot, { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--pretty=%P") })
                      .trimmed()
                      .split(QLatin1Char { ' ' }, Qt::SkipEmptyParts)
                      .size() == 1,
              QStringLiteral("the rebase pull does not create a merge commit"));
        const QStringList subjects =
            gitOutput(remoteRoot, { QStringLiteral("log"), QStringLiteral("-2"), QStringLiteral("--pretty=%s") })
                .split(QLatin1Char { '\n' }, Qt::SkipEmptyParts);
        check(subjects.size() == 2 && subjects.at(0) == QStringLiteral("local three") &&
                  subjects.at(1) == QStringLiteral("remote three"),
              QStringLiteral("the local commit is replayed on top of the upstream"));
        settings.setValue(QStringLiteral("gusu/vcs/pullMode"), QStringLiteral("ff-only"));
    }

    // --- Project-level pull strategy --------------------------------------------------
    // The strategy belongs to the project that owns the repository, so one project's merge
    // policy must not change how another repository in the same workspace pulls.
    {
        SuProject* owner = SuProjectManager::instance()->getByName(QStringLiteral("remote-project"));
        check(owner != nullptr, QStringLiteral("the repository's project is reachable"));

        QSettings settings = QcwSettings::get();
        settings.setValue(QStringLiteral("gusu/vcs/pullMode"), QStringLiteral("ff-only"));

        const SuVcsPullModeState inherited = harness.service.pullMode(remoteRoot);
        check(inherited.hasRepository && !inherited.projectOverride &&
                  inherited.mode == SuVcsPullMode::FastForwardOnly && inherited.projectName.isEmpty(),
              QStringLiteral("a project without an override reports the workspace default"));

        QString modeError;
        check(harness.service.setPullMode(remoteRoot, SuVcsPullMode::Merge, false, &modeError),
              QStringLiteral("the project pull mode is stored: %1").arg(modeError));
        check(owner && owner->settingValue(QStringLiteral("vcs/pullMode")).toString() == QStringLiteral("merge"),
              QStringLiteral("the project settings file carries the mode"));

        const SuVcsPullModeState overridden = harness.service.pullMode(remoteRoot);
        check(overridden.hasRepository && overridden.projectOverride &&
                  overridden.mode == SuVcsPullMode::Merge &&
                  overridden.projectName == QStringLiteral("remote-project"),
              QStringLiteral("the project override wins over the workspace default"));

        const SuVcsPullModeState untouched = harness.service.pullMode(root);
        check(untouched.hasRepository && !untouched.projectOverride &&
                  untouched.mode == SuVcsPullMode::FastForwardOnly,
              QStringLiteral("another repository in the workspace keeps the workspace default"));
        check(harness.service.pullMode(QDir { temporary.path() }.filePath(QStringLiteral("nowhere"))).hasRepository ==
                  false,
              QStringLiteral("a path outside every repository has no pull mode"));

        // The stored value is what a real pull uses: publish, diverge, then merge.
        check(harness.remote(remoteRoot, SuVcsRemoteOperation::Push).success,
              QStringLiteral("the replayed state is published before the project-mode pull"));
        check(runGit(otherClone, { QStringLiteral("pull"), QStringLiteral("-q"), QStringLiteral("--ff-only") }) &&
                  commitFile(otherClone, QStringLiteral("remote4.txt"), "remote 4\n",
                             QStringLiteral("remote four")) &&
                  runGit(otherClone, { QStringLiteral("push"), QStringLiteral("-q"), QStringLiteral("origin"),
                                       QStringLiteral("main") }),
              QStringLiteral("the other clone advances the remote for the project-mode pull"));
        check(commitFile(remoteRoot, QStringLiteral("local4.txt"), "local 4\n",
                         QStringLiteral("local four")),
              QStringLiteral("the local clone diverges for the project-mode pull"));

        const SuVcsRemoteResult pulled = harness.remote(remoteRoot, SuVcsRemoteOperation::Pull);
        check(pulled.success, QStringLiteral("the project-mode pull succeeds: %1").arg(pulled.error));
        check(gitOutput(remoteRoot, { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--pretty=%P") })
                      .trimmed()
                      .split(QLatin1Char { ' ' }, Qt::SkipEmptyParts)
                      .size() == 2,
              QStringLiteral("the project's merge mode created a merge commit"));

        QString clearError;
        check(harness.service.setPullMode(remoteRoot, SuVcsPullMode::FastForwardOnly, true, &clearError),
              QStringLiteral("the project override is cleared: %1").arg(clearError));
        check(owner && !owner->hasSettingValue(QStringLiteral("vcs/pullMode")),
              QStringLiteral("clearing removes the project value"));
        const SuVcsPullModeState cleared = harness.service.pullMode(remoteRoot);
        check(!cleared.projectOverride && cleared.mode == SuVcsPullMode::FastForwardOnly,
              QStringLiteral("the workspace default applies again after the clear"));
    }

    // --- Unknown repositories ---------------------------------------------------------
    {
        const QString missing = QDir { temporary.path() }.filePath(QStringLiteral("not-a-repository"));
        QDir {}.mkpath(missing);
        const SuVcsBranchListResult branches = harness.branches(missing);
        check(!branches.success && !branches.error.isEmpty(),
              QStringLiteral("an unknown repository is refused for the branch list"));
        const SuVcsRemoteResult fetched = harness.remote(missing, SuVcsRemoteOperation::Fetch);
        check(!fetched.success && !fetched.error.isEmpty(),
              QStringLiteral("an unknown repository is refused for fetch"));
        const SuVcsIntegrationResult merged =
            harness.integrate(missing, QStringLiteral("main"), SuVcsIntegrationKind::Merge);
        check(!merged.success && !merged.error.isEmpty(),
              QStringLiteral("an unknown repository is refused for merge"));
        const SuVcsIntegrationResult injected =
            harness.integrate(root, QStringLiteral("--upload-pack=bad"), SuVcsIntegrationKind::Merge);
        check(!injected.success && !injected.error.isEmpty(),
              QStringLiteral("an option-like revision is refused: %1").arg(injected.error));
        check(harness.stashList(missing).error.isEmpty() == false,
              QStringLiteral("an unknown repository is refused for the stash list"));
    }

    harness.service.stop();
    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED: " : "passed: ") << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
