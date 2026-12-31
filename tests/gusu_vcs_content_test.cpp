// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The V2 content and whole-file operation API of SuVcsServiceImpl against real temporary Git
// repositories: HEAD/Index/WorkTree reads, missing sides, CRLF/binary/oversize handling, stage,
// unstage and the first-commit (unborn HEAD) case.

#include "TestTools.h"
#include "SuVcsServiceImpl.h"

#include "SuEditorSettings.h"
#include "SuProjectManager.h"
#include "SuTextEncoding.h"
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
    if (!process.waitForStarted(5000) || !process.waitForFinished(20000))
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

QByteArray readFile(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray {};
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

bool commitFile(const QString& repository, const QString& relative, const QByteArray& text)
{
    if (!writeFile(QDir { repository }.filePath(relative), text))
    {
        return false;
    }
    // Commit only this path: later fixtures stage other files and must keep those stages.
    return runGit(repository, { QStringLiteral("add"), relative }) &&
           runGit(repository, { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), relative,
                                QStringLiteral("--"), relative });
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

bool waitUntil(const std::function<bool()>& predicate, int timeoutMs = 15000)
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
    QHash<quint64, SuVcsFileContent> contents;
    QHash<quint64, SuVcsOperationResult> operations;
    QHash<quint64, SuVcsCommitResult> commits;
    QHash<quint64, SuVcsResolutionResult> resolutions;
    QHash<quint64, SuVcsHunkResult> hunkResults;
    QHash<quint64, SuVcsLogResult> logs;
    QHash<quint64, SuVcsCommitFilesResult> commitFileResults;
    QHash<quint64, SuVcsBlameResult> blames;

    bool start()
    {
        QString error;
        QObject::connect(&service, &SuVcsService::fileContentReady, &service, [this](const SuVcsFileContent& content)
        {
            contents.insert(content.id, content);
        });
        QObject::connect(&service, &SuVcsService::operationFinished, &service,
                         [this](const SuVcsOperationResult& result)
        {
            operations.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::commitFinished, &service, [this](const SuVcsCommitResult& result)
        {
            commits.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::resolutionFinished, &service,
                         [this](const SuVcsResolutionResult& result)
        {
            resolutions.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::hunkFinished, &service, [this](const SuVcsHunkResult& result)
        {
            hunkResults.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::logReady, &service, [this](const SuVcsLogResult& result)
        {
            logs.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::commitFilesReady, &service,
                         [this](const SuVcsCommitFilesResult& result)
        {
            commitFileResults.insert(result.id, result);
        });
        QObject::connect(&service, &SuVcsService::blameReady, &service, [this](const SuVcsBlameResult& result)
        {
            blames.insert(result.id, result);
        });
        return service.start(&error);
    }

    SuVcsFileContent read(const QString& root,
                          const QString& path,
                          SuVcsRevision revision,
                          const QString& revisionId = {})
    {
        const quint64 id = service.requestFileContent({ root, path, revision, revisionId });
        if (!waitUntil([this, id]()
        {
            return contents.contains(id);
        }))
        {
            check(false, QStringLiteral("the content answer for %1 arrives").arg(path));
            return {};
        }
        const SuVcsFileContent content = contents.value(id);
        check(content.id == id, QStringLiteral("the content answer carries the request id"));
        return content;
    }

    SuVcsOperationResult operate(bool unstage, const QString& root, const QStringList& paths)
    {
        const quint64 id = unstage ? service.requestUnstage(root, paths) : service.requestStage(root, paths);
        if (!waitUntil([this, id]()
        {
            return operations.contains(id);
        }))
        {
            check(false, QStringLiteral("the operation answer arrives"));
            return {};
        }
        const SuVcsOperationResult result = operations.value(id);
        check(result.id == id, QStringLiteral("the operation answer carries the request id"));
        return result;
    }

    SuVcsLogResult log(const QString& root, const QString& path, int maxEntries = 200, int offset = 0)
    {
        const quint64 id = service.requestLog({ root, path, maxEntries, offset });
        if (!waitUntil([this, id]()
        {
            return logs.contains(id);
        }))
        {
            check(false, QStringLiteral("the log answer arrives"));
            return {};
        }
        const SuVcsLogResult result = logs.value(id);
        check(result.id == id, QStringLiteral("the log answer carries the request id"));
        return result;
    }

    SuVcsCommitFilesResult commitFiles(const QString& root, const QString& commitId, const QString& baseId)
    {
        const quint64 id = service.requestCommitFiles({ root, commitId, baseId });
        if (!waitUntil([this, id]()
        {
            return commitFileResults.contains(id);
        }))
        {
            check(false, QStringLiteral("the commit-files answer arrives"));
            return {};
        }
        const SuVcsCommitFilesResult result = commitFileResults.value(id);
        check(result.id == id, QStringLiteral("the commit-files answer carries the request id"));
        return result;
    }

    SuVcsBlameResult blame(const QString& root, const QString& path)
    {
        const quint64 id = service.requestBlame({ root, path });
        if (!waitUntil([this, id]()
        {
            return blames.contains(id);
        }))
        {
            check(false, QStringLiteral("the blame answer arrives"));
            return {};
        }
        const SuVcsBlameResult result = blames.value(id);
        check(result.id == id, QStringLiteral("the blame answer carries the request id"));
        return result;
    }

    SuVcsOperationResult revert(const QString& root, const QStringList& paths)
    {
        const quint64 id = service.requestRevert(root, paths);
        if (!waitUntil([this, id]()
        {
            return operations.contains(id);
        }))
        {
            check(false, QStringLiteral("the revert answer arrives"));
            return {};
        }
        const SuVcsOperationResult result = operations.value(id);
        check(result.id == id, QStringLiteral("the revert answer carries the request id"));
        return result;
    }

    SuVcsHunkResult
    applyHunk(const QString& root, const QString& path, const QByteArray& patch, SuVcsHunkOperation operation)
    {
        const quint64 id = service.requestApplyHunk({ root, path, patch, operation });
        if (!waitUntil([this, id]()
        {
            return hunkResults.contains(id);
        }))
        {
            check(false, QStringLiteral("the hunk answer arrives"));
            return {};
        }
        const SuVcsHunkResult result = hunkResults.value(id);
        check(result.id == id, QStringLiteral("the hunk answer carries the request id"));
        return result;
    }

    SuVcsResolutionResult resolve(const QString& root, const QStringList& paths, SuVcsConflictResolution resolution)
    {
        const quint64 id = service.requestResolveConflicts(root, paths, resolution);
        if (!waitUntil([this, id]()
        {
            return resolutions.contains(id);
        }))
        {
            check(false, QStringLiteral("the resolution answer arrives"));
            return {};
        }
        const SuVcsResolutionResult result = resolutions.value(id);
        check(result.id == id, QStringLiteral("the resolution answer carries the request id"));
        return result;
    }

    SuVcsCommitResult commit(const QString& root, const QString& message, bool amend = false)
    {
        const quint64 id = service.requestCommit({ root, message, amend });
        if (!waitUntil([this, id]()
        {
            return commits.contains(id);
        }))
        {
            check(false, QStringLiteral("the commit answer arrives"));
            return {};
        }
        const SuVcsCommitResult result = commits.value(id);
        check(result.id == id, QStringLiteral("the commit answer carries the request id"));
        return result;
    }

    SuVcsRepositoryStatus statusFor(const QString& root) const
    {
        for (const SuVcsRepositoryStatus& status : service.repositoryStatuses())
        {
            if (QDir::cleanPath(status.root) == QDir::cleanPath(root))
            {
                return status;
            }
        }
        return {};
    }

    bool waitStatus(const QString& path, const std::function<bool(const SuVcsFileStatus&)>& predicate)
    {
        return waitUntil([this, &path, &predicate]()
        {
            SuVcsFileStatus status;
            return service.statusForPath(path, &status) && predicate(status);
        });
    }
};

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-content-test"));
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

    const QString workspaceName = QStringLiteral("vcs-content-test-%1").arg(QCoreApplication::applicationPid());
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

    const auto path = [&repository](const QString& relative)
    {
        return QDir { repository }.filePath(relative);
    };

    // A plain unstaged modification.
    if (!commitFile(repository, QStringLiteral("tracked.txt"), "one\n"))
    {
        return 1;
    }
    check(writeFile(path(QStringLiteral("tracked.txt")), "two\n"), QStringLiteral("tracked.txt is modified"));

    // A staged modification.
    if (!commitFile(repository, QStringLiteral("staged.txt"), "base\n"))
    {
        return 1;
    }
    check(writeFile(path(QStringLiteral("staged.txt")), "staged\n"), QStringLiteral("staged.txt is modified"));
    runGit(repository, { QStringLiteral("add"), QStringLiteral("staged.txt") });

    // A working-tree deletion and a staged deletion.
    if (!commitFile(repository, QStringLiteral("deleted.txt"), "delete me\n") ||
        !commitFile(repository, QStringLiteral("stageddeleted.txt"), "gone\n"))
    {
        return 1;
    }
    check(QFile::remove(path(QStringLiteral("deleted.txt"))), QStringLiteral("deleted.txt is removed"));
    runGit(repository, { QStringLiteral("rm"), QStringLiteral("-q"), QStringLiteral("stageddeleted.txt") });

    // CRLF in the working tree must be normalized like the diff model expects.
    if (!commitFile(repository, QStringLiteral("crlf.txt"), "x\ny\n"))
    {
        return 1;
    }
    check(writeFile(path(QStringLiteral("crlf.txt")), "a\r\nb\r\n"), QStringLiteral("crlf.txt has CRLF"));

    // A project path rule applies to working-tree and historical content reads.
    bool gbkEncoded = false;
    const QByteArray gbkBytes =
        SuTextEncoding::encode(QString::fromUtf8("中文\n"), QStringLiteral("GB18030"), false, &gbkEncoded);
    check(gbkEncoded && commitFile(repository, QStringLiteral("gbk.txt"), gbkBytes),
          QStringLiteral("the GB18030 fixture is committed"));
    check(project->setSettingValue(QString(SuEditorSettings::EncodingRulesKey),
                                   QStringLiteral(R"([{"pattern":"gbk.txt","encoding":"GB18030"}])")),
          QStringLiteral("the project path rule is stored"));

    // A binary file (a NUL in the first 8 KiB) and an oversized working-tree file.
    if (!commitFile(repository, QStringLiteral("binary.bin"), QByteArray { "bin\0ary", 7 }))
    {
        return 1;
    }
    check(writeFile(path(QStringLiteral("binary.bin")), QByteArray { "bin2\0ary", 8 }),
          QStringLiteral("binary.bin changes"));
    check(writeFile(path(QStringLiteral("big.txt")), QByteArray(SuVcsContentLimits::MaxBytes + 1024, 'x')),
          QStringLiteral("big.txt is above the content cap"));

    // Untracked file and directory.
    check(writeFile(path(QStringLiteral("untracked.txt")), "new\n"), QStringLiteral("untracked.txt is created"));
    check(QDir { repository }.mkpath(QStringLiteral("newdir")), QStringLiteral("newdir is created"));
    check(writeFile(path(QStringLiteral("newdir/inside.txt")), "inside\n"),
          QStringLiteral("newdir/inside.txt is created"));

    // A second project without a commit: HEAD does not exist yet.
    const QString unbornRepository = QDir { temporary.path() }.filePath(QStringLiteral("unborn"));
    SuProject* unbornProject = creator.create(QStringLiteral("unborn"), unbornRepository, &error);
    check(unbornProject != nullptr, QStringLiteral("the unborn project is created: %1").arg(error));
    if (!unbornProject)
    {
        return 1;
    }
    const auto [unbornAdded, unbornError] = SuProjectManager::instance()->add(unbornProject);
    check(unbornAdded, QStringLiteral("the unborn project is added: %1").arg(unbornError));
    if (!SuProjectManager::instance()->getByName(QStringLiteral("unborn"))->isOpened())
    {
        SuProjectManager::instance()->open(QStringLiteral("unborn"));
    }
    check(runGit(unbornRepository,
                 { QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main") }),
          QStringLiteral("the unborn repository is initialized"));
    runGit(unbornRepository, { QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Gusu Test") });
    runGit(unbornRepository,
           { QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("gusu@example.com") });
    check(writeFile(QDir { unbornRepository }.filePath(QStringLiteral("first.txt")), "first\n"),
          QStringLiteral("first.txt is created"));
    runGit(unbornRepository, { QStringLiteral("add"), QStringLiteral("first.txt") });

    // A third project with a real merge conflict: a content conflict and a modify/delete conflict.
    const QString conflictRepository = QDir { temporary.path() }.filePath(QStringLiteral("conflict"));
    SuProject* conflictProject = creator.create(QStringLiteral("conflict"), conflictRepository, &error);
    check(conflictProject != nullptr, QStringLiteral("the conflict project is created: %1").arg(error));
    if (!conflictProject)
    {
        return 1;
    }
    const auto [conflictAdded, conflictError] = SuProjectManager::instance()->add(conflictProject);
    check(conflictAdded, QStringLiteral("the conflict project is added: %1").arg(conflictError));
    if (!SuProjectManager::instance()->getByName(QStringLiteral("conflict"))->isOpened())
    {
        SuProjectManager::instance()->open(QStringLiteral("conflict"));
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
              writeFile(conflictPath(QStringLiteral("moddel.txt")), "modbase\n") &&
              writeFile(conflictPath(QStringLiteral("ourside.txt")), "base\n") &&
              writeFile(conflictPath(QStringLiteral("marked.txt")), "base\n"),
          QStringLiteral("the conflict base files are written"));
    runGit(conflictRepository, { QStringLiteral("add"), QStringLiteral(".") });
    runGit(conflictRepository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("base") });
    runGit(conflictRepository,
           { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("other") });
    check(writeFile(conflictPath(QStringLiteral("both.txt")), "theirs\n") &&
              writeFile(conflictPath(QStringLiteral("ourside.txt")), "theirs\n") &&
              writeFile(conflictPath(QStringLiteral("marked.txt")), "theirs\n") &&
              QFile::remove(conflictPath(QStringLiteral("moddel.txt"))),
          QStringLiteral("the other branch changes the conflict files"));
    runGit(conflictRepository, { QStringLiteral("add"), QStringLiteral("-A") });
    runGit(conflictRepository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("other") });
    runGit(conflictRepository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    check(writeFile(conflictPath(QStringLiteral("both.txt")), "ours\n") &&
              writeFile(conflictPath(QStringLiteral("moddel.txt")), "ours-mod\n") &&
              writeFile(conflictPath(QStringLiteral("ourside.txt")), "ours\n") &&
              writeFile(conflictPath(QStringLiteral("marked.txt")), "ours\n"),
          QStringLiteral("our branch changes the conflict files"));
    runGit(conflictRepository, { QStringLiteral("add"), QStringLiteral("-A") });
    runGit(conflictRepository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("ours") });
    check(gitExitCode(conflictRepository, { QStringLiteral("merge"), QStringLiteral("other") }) != 0,
          QStringLiteral("the merge leaves unresolved conflicts"));

    Harness harness;
    check(harness.start(), QStringLiteral("the VCS service starts"));
    check(waitUntil(
              [&harness]()
    {
        return harness.service.repositories().size() == 3 && harness.service.repositoryStatuses().size() == 3;
    }),
          QStringLiteral("discovery and the three statuses arrive"));
    if (harness.service.repositories().size() != 3)
    {
        return 1;
    }

    QString root;
    QString unbornRoot;
    QString conflictRoot;
    for (const SuVcsRepository& repositoryInfo : harness.service.repositories())
    {
        if (QFileInfo { repositoryInfo.root }.fileName() == QStringLiteral("project"))
        {
            root = repositoryInfo.root;
        }
        else if (QFileInfo { repositoryInfo.root }.fileName() == QStringLiteral("unborn"))
        {
            unbornRoot = repositoryInfo.root;
        }
        else if (QFileInfo { repositoryInfo.root }.fileName() == QStringLiteral("conflict"))
        {
            conflictRoot = repositoryInfo.root;
        }
    }
    check(!root.isEmpty() && !unbornRoot.isEmpty() && !conflictRoot.isEmpty(),
          QStringLiteral("all three repository roots are known"));
    if (root.isEmpty() || unbornRoot.isEmpty() || conflictRoot.isEmpty())
    {
        return 1;
    }

    // --- HEAD / Index / WorkTree reads ------------------------------------------------------
    const SuVcsFileContent trackedHead = harness.read(root, path(QStringLiteral("tracked.txt")), SuVcsRevision::Head);
    check(trackedHead.exists && trackedHead.text == QStringLiteral("one\n"),
          QStringLiteral("HEAD holds the committed text; got: %1").arg(trackedHead.text));
    const SuVcsFileContent trackedIndex = harness.read(root, path(QStringLiteral("tracked.txt")), SuVcsRevision::Index);
    check(trackedIndex.exists && trackedIndex.text == QStringLiteral("one\n"),
          QStringLiteral("the index still holds the committed text"));
    const SuVcsFileContent trackedWorkTree =
        harness.read(root, path(QStringLiteral("tracked.txt")), SuVcsRevision::WorkTree);
    check(trackedWorkTree.exists && trackedWorkTree.text == QStringLiteral("two\n"),
          QStringLiteral("the working tree holds the modified text"));

    const SuVcsFileContent stagedHead = harness.read(root, path(QStringLiteral("staged.txt")), SuVcsRevision::Head);
    const SuVcsFileContent stagedIndex = harness.read(root, path(QStringLiteral("staged.txt")), SuVcsRevision::Index);
    check(stagedHead.text == QStringLiteral("base\n") && stagedIndex.text == QStringLiteral("staged\n"),
          QStringLiteral("a staged file differs between HEAD and the index"));

    const SuVcsFileContent untrackedIndex =
        harness.read(root, path(QStringLiteral("untracked.txt")), SuVcsRevision::Index);
    check(!untrackedIndex.exists && untrackedIndex.error.isEmpty(),
          QStringLiteral("an untracked file has no index side without an error"));
    const SuVcsFileContent untrackedWorkTree =
        harness.read(root, path(QStringLiteral("untracked.txt")), SuVcsRevision::WorkTree);
    check(untrackedWorkTree.exists && untrackedWorkTree.text == QStringLiteral("new\n"),
          QStringLiteral("an untracked file has a working-tree side"));

    const SuVcsFileContent deletedWorkTree =
        harness.read(root, path(QStringLiteral("deleted.txt")), SuVcsRevision::WorkTree);
    check(!deletedWorkTree.exists && deletedWorkTree.error.isEmpty(),
          QStringLiteral("a deleted file has no working-tree side without an error"));
    const SuVcsFileContent deletedHead = harness.read(root, path(QStringLiteral("deleted.txt")), SuVcsRevision::Head);
    check(deletedHead.exists && deletedHead.text == QStringLiteral("delete me\n"),
          QStringLiteral("a deleted file still has its HEAD side"));

    const SuVcsFileContent stagedDeletedIndex =
        harness.read(root, path(QStringLiteral("stageddeleted.txt")), SuVcsRevision::Index);
    check(!stagedDeletedIndex.exists && stagedDeletedIndex.error.isEmpty(),
          QStringLiteral("a staged deletion has no index side without an error"));

    const SuVcsFileContent crlf = harness.read(root, path(QStringLiteral("crlf.txt")), SuVcsRevision::WorkTree);
    check(crlf.text == QStringLiteral("a\nb\n"), QStringLiteral("CRLF is normalized to LF; got: %1").arg(crlf.text));

    const SuVcsFileContent gbkWorkTree = harness.read(root, path(QStringLiteral("gbk.txt")), SuVcsRevision::WorkTree);
    const SuVcsFileContent gbkHead = harness.read(root, path(QStringLiteral("gbk.txt")), SuVcsRevision::Head);
    check(gbkWorkTree.exists && gbkWorkTree.text == QString::fromUtf8("中文\n") && gbkHead.exists &&
              gbkHead.text == QString::fromUtf8("中文\n"),
          QStringLiteral("a project path rule decodes working-tree and HEAD content"));

    const SuVcsFileContent binary = harness.read(root, path(QStringLiteral("binary.bin")), SuVcsRevision::WorkTree);
    check(binary.binary && !binary.exists && binary.text.isEmpty(),
          QStringLiteral("a NUL byte marks the side as binary"));

    const SuVcsFileContent big = harness.read(root, path(QStringLiteral("big.txt")), SuVcsRevision::WorkTree);
    check(big.tooLarge && !big.exists && big.text.isEmpty(), QStringLiteral("a side above the byte cap is too large"));

    // Errors are reported asynchronously like every other answer.
    const SuVcsFileContent unknownRoot = harness.read(QDir { temporary.path() }.filePath(QStringLiteral("nowhere")),
                                                      path(QStringLiteral("tracked.txt")), SuVcsRevision::Head);
    check(!unknownRoot.error.isEmpty(), QStringLiteral("an unknown repository root is an error"));
    const SuVcsFileContent outside =
        harness.read(root, QDir { temporary.path() }.filePath(QStringLiteral("outside.txt")), SuVcsRevision::Head);
    check(!outside.error.isEmpty(), QStringLiteral("a path outside the repository is an error"));

    const SuVcsFileContent unbornHead =
        harness.read(unbornRoot, QDir { unbornRoot }.filePath(QStringLiteral("first.txt")), SuVcsRevision::Head);
    check(!unbornHead.exists && unbornHead.error.isEmpty(),
          QStringLiteral("an unborn HEAD has no side without an error"));
    const SuVcsFileContent unbornIndex =
        harness.read(unbornRoot, QDir { unbornRoot }.filePath(QStringLiteral("first.txt")), SuVcsRevision::Index);
    check(unbornIndex.exists && unbornIndex.text == QStringLiteral("first\n"),
          QStringLiteral("the index of an unborn repository holds the staged file"));

    // --- Conflict stages --------------------------------------------------------------------
    const QString conflictBoth = conflictPath(QStringLiteral("both.txt"));
    const SuVcsFileContent conflictBase = harness.read(conflictRoot, conflictBoth, SuVcsRevision::Base);
    const SuVcsFileContent conflictOurs = harness.read(conflictRoot, conflictBoth, SuVcsRevision::Ours);
    const SuVcsFileContent conflictTheirs = harness.read(conflictRoot, conflictBoth, SuVcsRevision::Theirs);
    check(conflictBase.text == QStringLiteral("base\n") && conflictOurs.text == QStringLiteral("ours\n") &&
              conflictTheirs.text == QStringLiteral("theirs\n"),
          QStringLiteral("the three conflict stages are readable"));
    const SuVcsFileContent conflictWork = harness.read(conflictRoot, conflictBoth, SuVcsRevision::WorkTree);
    check(conflictWork.exists && conflictWork.text.contains(QStringLiteral("<<<<<<<")) &&
              conflictWork.text.contains(QStringLiteral(">>>>>>>")),
          QStringLiteral("the working-tree side contains the conflict markers"));
    const SuVcsFileContent missingTheirs =
        harness.read(conflictRoot, conflictPath(QStringLiteral("moddel.txt")), SuVcsRevision::Theirs);
    check(!missingTheirs.exists && missingTheirs.error.isEmpty(),
          QStringLiteral("a stage missing from a modify/delete conflict is an empty side"));
    const SuVcsFileContent oursModdel =
        harness.read(conflictRoot, conflictPath(QStringLiteral("moddel.txt")), SuVcsRevision::Ours);
    check(oursModdel.exists && oursModdel.text == QStringLiteral("ours-mod\n"),
          QStringLiteral("the surviving stage of a modify/delete conflict is readable"));
    SuVcsFileStatus conflictStatus;
    check(harness.service.statusForPath(conflictBoth, &conflictStatus) && conflictStatus.conflict,
          QStringLiteral("the status marks both.txt as conflicted"));
    check(harness.statusFor(conflictRoot).operation == SuVcsOperation::Merge,
          QStringLiteral("the status reports the merge in progress"));

    // --- Conflict resolution -----------------------------------------------------------------
    const QString moddelPath = conflictPath(QStringLiteral("moddel.txt"));
    const QString oursidePath = conflictPath(QStringLiteral("ourside.txt"));
    const QString markedPath = conflictPath(QStringLiteral("marked.txt"));

    SuVcsResolutionResult resolution = harness.resolve(conflictRoot, { conflictBoth }, SuVcsConflictResolution::Theirs);
    check(resolution.success && resolution.resolution == SuVcsConflictResolution::Theirs &&
              resolution.paths == QStringList { conflictBoth },
          QStringLiteral("taking their side succeeds; got: %1").arg(resolution.error));
    check(readFile(conflictBoth) == QByteArray { "theirs\n" },
          QStringLiteral("taking their side writes index stage 3 to the working tree"));
    check(gitOutput(conflictRepository, { QStringLiteral("show"), QStringLiteral(":0:both.txt") }) ==
              QStringLiteral("theirs\n"),
          QStringLiteral("the accepted side is staged at stage 0"));
    check(waitUntil(
              [&harness, &conflictBoth]()
    {
        SuVcsFileStatus status;
        return !harness.service.statusForPath(conflictBoth, &status) || !status.conflict;
    }),
          QStringLiteral("the resolved path leaves the conflict state"));

    resolution = harness.resolve(conflictRoot, { oursidePath }, SuVcsConflictResolution::Ours);
    check(resolution.success, QStringLiteral("taking our side succeeds: %1").arg(resolution.error));
    check(readFile(oursidePath) == QByteArray { "ours\n" },
          QStringLiteral("taking our side writes index stage 2 to the working tree"));

    resolution = harness.resolve(conflictRoot, { moddelPath }, SuVcsConflictResolution::Theirs);
    check(resolution.success,
          QStringLiteral("a missing side settles the conflict by deletion: %1").arg(resolution.error));
    check(!QFileInfo::exists(moddelPath), QStringLiteral("accepting the deleted side removes the file"));
    check(waitUntil(
              [&harness, &moddelPath]()
    {
        SuVcsFileStatus status;
        return harness.service.statusForPath(moddelPath, &status) && status.staged == SuVcsChangeKind::Deleted;
    }),
          QStringLiteral("the deletion is staged"));

    check(writeFile(markedPath, "resolved by hand\n"), QStringLiteral("the conflict is edited by hand"));
    resolution = harness.resolve(conflictRoot, { markedPath }, SuVcsConflictResolution::MarkResolved);
    check(resolution.success,
          QStringLiteral("marking a hand-edited conflict resolved succeeds: %1").arg(resolution.error));
    check(gitOutput(conflictRepository, { QStringLiteral("show"), QStringLiteral(":0:marked.txt") }) ==
              QStringLiteral("resolved by hand\n"),
          QStringLiteral("mark resolved stages the edited working-tree content"));

    check(gitOutput(conflictRepository, { QStringLiteral("ls-files"), QStringLiteral("-u") }).trimmed().isEmpty(),
          QStringLiteral("no unmerged entries remain"));

    // A path that is no longer unmerged is refused and left untouched.
    const QByteArray settledContent = readFile(conflictBoth);
    resolution = harness.resolve(conflictRoot, { conflictBoth }, SuVcsConflictResolution::Ours);
    check(!resolution.success && resolution.error.contains(QStringLiteral("unresolved")),
          QStringLiteral("a settled path is refused as having no conflict"));
    check(readFile(conflictBoth) == settledContent, QStringLiteral("a refused resolution leaves the file untouched"));

    resolution = harness.resolve(conflictRoot, { conflictBoth, oursidePath }, SuVcsConflictResolution::Ours);
    check(!resolution.success, QStringLiteral("taking a side refuses a batch of paths"));
    resolution = harness.resolve(QDir { conflictRoot }.filePath(QStringLiteral("missing-repository")), { conflictBoth },
                                 SuVcsConflictResolution::Ours);
    check(!resolution.success, QStringLiteral("an unknown repository is refused"));

    // --- Whole-file stage/unstage -----------------------------------------------------------
    const QString trackedPath = path(QStringLiteral("tracked.txt"));
    const QString untrackedPath = path(QStringLiteral("untracked.txt"));
    SuVcsOperationResult staged = harness.operate(false, root, { trackedPath, untrackedPath });
    check(staged.success && staged.kind == SuVcsOperationKind::Stage && staged.paths.size() == 2,
          QStringLiteral("staging two files succeeds: %1").arg(staged.error));
    check(harness.waitStatus(trackedPath,
                             [](const SuVcsFileStatus& status)
    {
        return status.staged == SuVcsChangeKind::Modified && status.unstaged == SuVcsChangeKind::Untouched;
    }),
          QStringLiteral("the status moves tracked.txt into the staged group"));
    check(harness.waitStatus(untrackedPath,
                             [](const SuVcsFileStatus& status)
    {
        return status.staged == SuVcsChangeKind::Added && status.unstaged == SuVcsChangeKind::Untouched;
    }),
          QStringLiteral("the status moves untracked.txt into the staged group"));
    const SuVcsFileContent trackedIndexAfter = harness.read(root, trackedPath, SuVcsRevision::Index);
    check(trackedIndexAfter.text == QStringLiteral("two\n"), QStringLiteral("the index now holds the new text"));

    staged = harness.operate(true, root, { trackedPath });
    check(staged.success && staged.kind == SuVcsOperationKind::Unstage,
          QStringLiteral("unstaging one file succeeds: %1").arg(staged.error));
    check(harness.waitStatus(trackedPath,
                             [](const SuVcsFileStatus& status)
    {
        return status.staged == SuVcsChangeKind::Untouched && status.unstaged == SuVcsChangeKind::Modified;
    }),
          QStringLiteral("the status moves tracked.txt back into the working-tree group"));
    check(harness.read(root, trackedPath, SuVcsRevision::Index).text == QStringLiteral("one\n"),
          QStringLiteral("the index is back at HEAD after unstage"));

    // A working-tree deletion stages the deletion, and unstaging it restores the index entry.
    const QString deletedPath = path(QStringLiteral("deleted.txt"));
    staged = harness.operate(false, root, { deletedPath });
    check(staged.success, QStringLiteral("staging a deletion succeeds: %1").arg(staged.error));
    check(harness.waitStatus(deletedPath,
                             [](const SuVcsFileStatus& status)
    {
        return status.staged == SuVcsChangeKind::Deleted;
    }),
          QStringLiteral("the deletion becomes a staged change"));
    check(!harness.read(root, deletedPath, SuVcsRevision::Index).exists,
          QStringLiteral("the index no longer holds the deleted file"));
    check(harness.operate(true, root, { deletedPath }).success, QStringLiteral("unstaging a deletion succeeds"));
    check(harness.waitStatus(deletedPath,
                             [](const SuVcsFileStatus& status)
    {
        return status.staged == SuVcsChangeKind::Untouched && status.unstaged == SuVcsChangeKind::Deleted;
    }),
          QStringLiteral("the deletion returns to the working-tree group"));
    check(harness.read(root, deletedPath, SuVcsRevision::Index).exists,
          QStringLiteral("the index holds the deleted file again"));

    // An untracked directory stages as a whole.
    staged = harness.operate(false, root, { path(QStringLiteral("newdir")) });
    check(staged.success, QStringLiteral("staging a directory succeeds: %1").arg(staged.error));
    check(harness.waitStatus(path(QStringLiteral("newdir/inside.txt")),
                             [](const SuVcsFileStatus& status)
    {
        return status.staged == SuVcsChangeKind::Added;
    }),
          QStringLiteral("the directory's file is staged"));
    check(harness.operate(true, root, { path(QStringLiteral("newdir")) }).success,
          QStringLiteral("unstaging a directory succeeds"));

    // Bad requests still answer through operationFinished().
    const SuVcsOperationResult emptyPaths = harness.operate(false, root, {});
    check(!emptyPaths.success && !emptyPaths.error.isEmpty(), QStringLiteral("an empty path list is an error"));
    const SuVcsOperationResult outsideOperation =
        harness.operate(false, root, { QDir { temporary.path() }.filePath(QStringLiteral("outside.txt")) });
    check(!outsideOperation.success && !outsideOperation.error.isEmpty(),
          QStringLiteral("staging a path outside the repository is an error"));
    const SuVcsOperationResult unknownRepository =
        harness.operate(false, QDir { temporary.path() }.filePath(QStringLiteral("nowhere")), { trackedPath });
    check(!unknownRepository.success && !unknownRepository.error.isEmpty(),
          QStringLiteral("staging in an unknown repository is an error"));

    // --- The first-commit repository --------------------------------------------------------
    const QString firstPath = QDir { unbornRoot }.filePath(QStringLiteral("first.txt"));
    const SuVcsOperationResult unbornUnstage = harness.operate(true, unbornRoot, { firstPath });
    check(unbornUnstage.success, QStringLiteral("unstage works before the first commit: %1").arg(unbornUnstage.error));
    check(harness.waitStatus(firstPath,
                             [](const SuVcsFileStatus& status)
    {
        return status.staged == SuVcsChangeKind::Untouched && status.unstaged == SuVcsChangeKind::Untracked;
    }),
          QStringLiteral("the file is untracked after the unborn unstage"));
    check(!harness.read(unbornRoot, firstPath, SuVcsRevision::Index).exists,
          QStringLiteral("first.txt is gone from the index"));
    check(harness.operate(false, unbornRoot, { firstPath }).success,
          QStringLiteral("staging again succeeds before the first commit"));
    check(harness.waitStatus(firstPath,
                             [](const SuVcsFileStatus& status)
    {
        return status.staged == SuVcsChangeKind::Added;
    }),
          QStringLiteral("the file is staged again"));

    // --- Commit ----------------------------------------------------------------------------
    // untracked.txt is still staged from the batch above; the working-tree file is untouched.
    const QString commitMessage = QStringLiteral("content test commit\n\nbody line");
    SuVcsCommitResult committed = harness.commit(root, commitMessage);
    check(committed.success, QStringLiteral("committing the staged changes succeeds: %1").arg(committed.error));
    check(waitUntil(
              [&harness, &root, &untrackedPath]()
    {
        SuVcsFileStatus status;
        return !harness.service.statusForPath(untrackedPath, &status);
    }),
          QStringLiteral("the refreshed status drops the committed file"));
    check(gitOutput(repository, { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--pretty=%s") })
                  .trimmed() == QStringLiteral("content test commit"),
          QStringLiteral("the subject line is the first line of the message"));
    check(gitOutput(repository, { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--pretty=%B") })
                  .trimmed() == commitMessage,
          QStringLiteral("the whole message reaches Git unchanged"));
    check(!harness.statusFor(root).head.isEmpty(), QStringLiteral("the status reports the new HEAD"));

    // Bad requests are answered asynchronously, like every other service call.
    const SuVcsCommitResult emptyMessage = harness.commit(root, QStringLiteral("   \n\t"));
    check(!emptyMessage.success && !emptyMessage.error.isEmpty(),
          QStringLiteral("a whitespace-only message is refused"));
    const SuVcsCommitResult unknownCommitRoot =
        harness.commit(QDir { temporary.path() }.filePath(QStringLiteral("nowhere")), QStringLiteral("message"));
    check(!unknownCommitRoot.success && !unknownCommitRoot.error.isEmpty(),
          QStringLiteral("committing in an unknown repository is an error"));
    const SuVcsCommitResult nothingStaged = harness.commit(root, QStringLiteral("second commit"));
    check(!nothingStaged.success && !nothingStaged.error.isEmpty(),
          QStringLiteral("a repository with nothing staged refuses the commit: %1").arg(nothingStaged.error));

    const QString headBeforeAmend =
        gitOutput(repository, { QStringLiteral("rev-parse"), QStringLiteral("HEAD") }).trimmed();
    const SuVcsCommitResult amended = harness.commit(root, QStringLiteral("amended subject"), true);
    check(amended.success && amended.amend,
          QStringLiteral("amending HEAD succeeds without staged changes: %1").arg(amended.error));
    check(gitOutput(repository, { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--pretty=%s") })
                  .trimmed() == QStringLiteral("amended subject") &&
              gitOutput(repository, { QStringLiteral("rev-parse"), QStringLiteral("HEAD") }).trimmed() !=
                  headBeforeAmend,
          QStringLiteral("amend replaces HEAD and its message"));

    const SuVcsLogResult unbornLog = harness.log(unbornRoot, {}, 10);
    check(unbornLog.success && unbornLog.entries.isEmpty(),
          QStringLiteral("an unborn repository has an empty repository history"));

    // The first commit of a repository without HEAD works too.
    const SuVcsCommitResult firstCommit = harness.commit(unbornRoot, QStringLiteral("first commit ✓"));
    check(firstCommit.success,
          QStringLiteral("the first commit of an unborn repository succeeds: %1").arg(firstCommit.error));
    check(waitUntil(
              [&harness, &unbornRoot]()
    {
        return !harness.statusFor(unbornRoot).unborn;
    }),
          QStringLiteral("the unborn repository reports a HEAD after the commit"));
    check(gitOutput(unbornRepository, { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--pretty=%s") })
                  .trimmed() == QStringLiteral("first commit ✓"),
          QStringLiteral("the first commit keeps a non-ASCII message"));

    // --- Hunk staging ----------------------------------------------------------------------
    const QString hunksRepository = QDir { temporary.path() }.filePath(QStringLiteral("hunks"));
    SuProject* hunksProject = creator.create(QStringLiteral("hunks"), hunksRepository, &error);
    check(hunksProject != nullptr, QStringLiteral("the hunk project is created: %1").arg(error));
    if (!hunksProject)
    {
        return 1;
    }
    const auto [hunksAdded, hunksError] = SuProjectManager::instance()->add(hunksProject);
    check(hunksAdded, QStringLiteral("the hunk project is added: %1").arg(hunksError));
    if (!SuProjectManager::instance()->getByName(QStringLiteral("hunks"))->isOpened())
    {
        SuProjectManager::instance()->open(QStringLiteral("hunks"));
    }
    check(initRepository(hunksRepository), QStringLiteral("the hunk repository is initialized"));
    const QString hunkPath = QDir { hunksRepository }.filePath(QStringLiteral("file.txt"));
    check(writeFile(hunkPath, "line1\nline2\nline3\nline4\nline5\nline6\nline7\nline8\nline9\nline10\n"),
          QStringLiteral("the hunk file is written"));
    runGit(hunksRepository, { QStringLiteral("add"), QStringLiteral("file.txt") });
    runGit(hunksRepository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("file") });
    check(writeFile(hunkPath, "LINE1\nline2\nline3\nline4\nline5\nline6\nline7\nline8\nLINE9\nline10\n"),
          QStringLiteral("two separate lines are edited"));
    check(waitUntil(
              [&harness, &hunksRepository]()
    {
        for (const SuVcsRepository& repositoryInfo : harness.service.repositories())
        {
            if (QDir::cleanPath(repositoryInfo.root) == QDir::cleanPath(hunksRepository))
            {
                return true;
            }
        }
        return false;
    }),
          QStringLiteral("the hunk repository is discovered"));
    check(waitUntil(
              [&harness, &hunkPath]()
    {
        SuVcsFileStatus status;
        return harness.service.statusForPath(hunkPath, &status) && status.unstaged == SuVcsChangeKind::Modified;
    }),
          QStringLiteral("the two edits appear in the status"));

    const QByteArray firstHunk = QByteArrayLiteral("diff --git a/file.txt b/file.txt\n"
                                                   "--- a/file.txt\n"
                                                   "+++ b/file.txt\n"
                                                   "@@ -1,1 +1,1 @@\n"
                                                   "-line1\n"
                                                   "+LINE1\n");
    SuVcsHunkResult hunkResult = harness.applyHunk(hunksRepository, hunkPath, firstHunk, SuVcsHunkOperation::Stage);
    check(hunkResult.success, QStringLiteral("staging a hunk succeeds: %1").arg(hunkResult.error));
    check(gitOutput(hunksRepository, { QStringLiteral("show"), QStringLiteral(":file.txt") })
              .startsWith(QStringLiteral("LINE1\n")),
          QStringLiteral("the index receives the staged hunk"));
    check(gitOutput(hunksRepository, { QStringLiteral("diff"), QStringLiteral("--cached"), QStringLiteral("--"),
                                       QStringLiteral("file.txt") })
                  .contains(QStringLiteral("+LINE1")) &&
              !gitOutput(hunksRepository, { QStringLiteral("diff"), QStringLiteral("--"), QStringLiteral("file.txt") })
                   .contains(QStringLiteral("+LINE1")),
          QStringLiteral("the other working-tree hunk stays unstaged"));

    hunkResult = harness.applyHunk(hunksRepository, hunkPath, firstHunk, SuVcsHunkOperation::Unstage);
    check(hunkResult.success, QStringLiteral("unstaging the hunk succeeds: %1").arg(hunkResult.error));
    check(gitOutput(hunksRepository, { QStringLiteral("diff"), QStringLiteral("--cached"), QStringLiteral("--"),
                                       QStringLiteral("file.txt") })
              .trimmed()
              .isEmpty(),
          QStringLiteral("the reverse patch removes the hunk from the index"));

    const QByteArray wrongHunk = QByteArrayLiteral("diff --git a/file.txt b/file.txt\n"
                                                   "--- a/file.txt\n"
                                                   "+++ b/file.txt\n"
                                                   "@@ -1,1 +1,1 @@\n"
                                                   "-nope\n"
                                                   "+X\n");
    hunkResult = harness.applyHunk(hunksRepository, hunkPath, wrongHunk, SuVcsHunkOperation::Stage);
    check(!hunkResult.success && !hunkResult.error.isEmpty(), QStringLiteral("a patch that does not apply is refused"));
    check(!gitOutput(hunksRepository, { QStringLiteral("diff"), QStringLiteral("--cached"), QStringLiteral("--"),
                                        QStringLiteral("file.txt") })
               .contains(QStringLiteral("+X")),
          QStringLiteral("the refused patch leaves the index untouched"));
    hunkResult = harness.applyHunk(hunksRepository, QDir { temporary.path() }.filePath(QStringLiteral("outside.txt")),
                                   firstHunk, SuVcsHunkOperation::Stage);
    check(!hunkResult.success, QStringLiteral("a hunk for a path outside the repository is refused"));
    hunkResult = harness.applyHunk(hunksRepository, hunkPath, {}, SuVcsHunkOperation::Stage);
    check(!hunkResult.success, QStringLiteral("an empty hunk patch is refused"));

    // --- Revert ---------------------------------------------------------------------------
    const QString hunksHead = QStringLiteral("line1\nline2\nline3\nline4\nline5\nline6\nline7\nline8\nline9\nline10\n");
    SuVcsOperationResult reverted = harness.revert(hunksRepository, { hunkPath });
    check(reverted.success, QStringLiteral("reverting a modified file succeeds: %1").arg(reverted.error));
    check(readFile(hunkPath) == hunksHead.toUtf8(), QStringLiteral("revert restores the working tree from HEAD"));
    check(waitUntil(
              [&harness, &hunkPath]()
    {
        SuVcsFileStatus status;
        return !harness.service.statusForPath(hunkPath, &status);
    }),
          QStringLiteral("the reverted file leaves the status"));

    // A staged change and a further working-tree edit are both discarded.
    check(writeFile(hunkPath, (hunksHead.left(hunksHead.size() - 5) + QStringLiteral("x\n")).toUtf8()),
          QStringLiteral("the file is modified for the staged revert"));
    check(harness.operate(false, hunksRepository, { hunkPath }).success, QStringLiteral("the file is staged"));
    check(writeFile(hunkPath, (hunksHead.left(hunksHead.size() - 5) + QStringLiteral("y\n")).toUtf8()),
          QStringLiteral("the file is modified again"));
    reverted = harness.revert(hunksRepository, { hunkPath });
    check(reverted.success, QStringLiteral("reverting staged and unstaged changes succeeds: %1").arg(reverted.error));
    check(readFile(hunkPath) == hunksHead.toUtf8(), QStringLiteral("both index and working tree return to HEAD"));

    // An untracked file has no HEAD side; Git refuses and the file stays on disk.
    const QString untrackedFile = QDir { hunksRepository }.filePath(QStringLiteral("untracked.txt"));
    check(writeFile(untrackedFile, "keep me\n"), QStringLiteral("an untracked file is written"));
    check(waitUntil(
              [&harness, &untrackedFile]()
    {
        SuVcsFileStatus status;
        return harness.service.statusForPath(untrackedFile, &status) && status.unstaged == SuVcsChangeKind::Untracked;
    }),
          QStringLiteral("the untracked file reaches the status"));
    reverted = harness.revert(hunksRepository, { untrackedFile });
    check(!reverted.success && !reverted.error.isEmpty(), QStringLiteral("reverting an untracked file is refused"));
    check(QFileInfo::exists(untrackedFile), QStringLiteral("the refused revert leaves the file on disk"));

    // --- File history ---------------------------------------------------------------------
    check(writeFile(hunkPath, hunksHead.toUtf8() + "second\n"), QStringLiteral("a second revision is written"));
    runGit(hunksRepository, { QStringLiteral("add"), QStringLiteral("file.txt") });
    runGit(hunksRepository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("second change") });
    check(writeFile(hunkPath, hunksHead.toUtf8() + "third\n"), QStringLiteral("a third revision is written"));
    runGit(hunksRepository, { QStringLiteral("add"), QStringLiteral("file.txt") });
    runGit(hunksRepository,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("third change") });

    const SuVcsLogResult recent = harness.log(hunksRepository, hunkPath, 2);
    check(recent.success, QStringLiteral("reading the file history succeeds: %1").arg(recent.error));
    check(recent.entries.size() == 2 && recent.hasMore, QStringLiteral("the cap returns two commits and reports more"));
    check(recent.entries.size() == 2 && recent.entries.at(0).subject == QStringLiteral("third change") &&
              recent.entries.at(1).subject == QStringLiteral("second change"),
          QStringLiteral("commits are newest first"));
    check(recent.entries.size() == 2 && !recent.entries.at(0).shortId.isEmpty() &&
              recent.entries.at(0).id.startsWith(recent.entries.at(0).shortId) &&
              recent.entries.at(0).author == QStringLiteral("Gusu Test") && recent.entries.at(0).authorDate.isValid(),
          QStringLiteral("the commit carries its hash, author and date"));
    check(recent.entries.size() == 2 && recent.entries.at(0).committer == QStringLiteral("Gusu Test") &&
              recent.entries.at(0).committerEmail == QStringLiteral("gusu@example.com") &&
              recent.entries.at(0).committerDate.isValid() &&
              recent.entries.at(0).parents.size() == 1,
          QStringLiteral("the commit carries its committer, committer date and first parent"));
    check(recent.entries.size() == 2 &&
              (recent.entries.at(0).refs.contains(QStringLiteral("main")) ||
               recent.entries.at(0).refs.contains(QStringLiteral("HEAD"))),
          QStringLiteral("the commit carries the refs that point at it"));

    const SuVcsLogResult complete = harness.log(hunksRepository, hunkPath, 10);
    check(complete.success && complete.entries.size() == 3 && !complete.hasMore,
          QStringLiteral("the full history has three commits"));
    check(!complete.entries.isEmpty() && complete.entries.constLast().subject == QStringLiteral("file"),
          QStringLiteral("the oldest commit is last"));

    const SuVcsLogResult untrackedLog = harness.log(hunksRepository, untrackedFile, 10);
    check(untrackedLog.success && untrackedLog.entries.isEmpty(),
          QStringLiteral("an untracked file has an empty history"));
    const SuVcsLogResult nextPage = harness.log(hunksRepository, hunkPath, 2, 2);
    check(nextPage.success && nextPage.entries.size() == 1 && !nextPage.hasMore,
          QStringLiteral("the offset page returns the remaining commit"));
    check(!nextPage.entries.isEmpty() && nextPage.entries.first().subject == QStringLiteral("file") &&
              nextPage.offset == 2,
          QStringLiteral("the offset page echoes its offset and continues the newest-first order"));

    const SuVcsLogResult repositoryLog = harness.log(hunksRepository, {}, 10);
    check(repositoryLog.success && repositoryLog.path.isEmpty() && !repositoryLog.entries.isEmpty(),
          QStringLiteral("the repository-wide history needs no file path: %1").arg(repositoryLog.error));
    check(!repositoryLog.entries.isEmpty() &&
              repositoryLog.entries.first().subject == QStringLiteral("third change"),
          QStringLiteral("the repository-wide history is newest first too"));

    const SuVcsLogResult unknownLog =
        harness.log(QDir { temporary.path() }.filePath(QStringLiteral("nowhere")), hunkPath, 10);
    check(!unknownLog.success && !unknownLog.error.isEmpty(),
          QStringLiteral("a log request for an unknown repository is refused"));

    // --- Annotate (blame) ------------------------------------------------------------------
    const SuVcsBlameResult blame = harness.blame(hunksRepository, hunkPath);
    check(blame.success, QStringLiteral("annotating the file succeeds: %1").arg(blame.error));
    check(blame.lines.size() == 11, QStringLiteral("every source line is annotated"));
    check(blame.lines.size() == 11 && blame.lines.at(10).summary == QStringLiteral("third change"),
          QStringLiteral("the newest line names its commit"));
    check(!blame.lines.isEmpty() && blame.lines.at(0).summary == QStringLiteral("file"),
          QStringLiteral("the oldest line keeps the first commit"));
    check(!blame.lines.isEmpty() && blame.lines.at(0).author == QStringLiteral("Gusu Test") &&
              blame.lines.at(0).shortId.size() == 7 &&
              blame.lines.at(0).commitId.startsWith(blame.lines.at(0).shortId) &&
              blame.lines.at(0).authorDate.isValid(),
          QStringLiteral("a blamed line carries its commit, author and date"));
    const SuVcsBlameResult untrackedBlame = harness.blame(hunksRepository, untrackedFile);
    check(!untrackedBlame.success && !untrackedBlame.error.isEmpty(),
          QStringLiteral("an untracked file cannot be annotated"));

    // --- Commit change sets and arbitrary revisions ----------------------------------------
    runGit(hunksRepository, { QStringLiteral("mv"), QStringLiteral("file.txt"), QStringLiteral("renamed.txt") });
    runGit(hunksRepository, { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"),
                              QStringLiteral("rename the file"), QStringLiteral("-m"),
                              QStringLiteral("the body of the rename") });
    const QString renamedPath = QDir { hunksRepository }.filePath(QStringLiteral("renamed.txt"));
    const SuVcsLogResult renamedLog = harness.log(hunksRepository, renamedPath, 10);
    check(renamedLog.success && !renamedLog.entries.isEmpty() &&
              renamedLog.entries.at(0).subject == QStringLiteral("rename the file"),
          QStringLiteral("the renamed file keeps its history"));
    check(!renamedLog.entries.isEmpty() && renamedLog.entries.at(0).body.contains(QStringLiteral("body of the rename")),
          QStringLiteral("the commit body is part of the log entry"));

    const SuVcsCommitEntry renameEntry = renamedLog.entries.value(0);
    check(renameEntry.parents.size() == 1, QStringLiteral("the rename commit has one parent"));
    const SuVcsCommitFilesResult renameFiles =
        harness.commitFiles(hunksRepository, renameEntry.id, renameEntry.parents.value(0));
    check(renameFiles.success, QStringLiteral("the rename commit's files are read: %1").arg(renameFiles.error));
    check(renameFiles.baseId == renameEntry.parents.value(0),
          QStringLiteral("the commit-files answer echoes its base"));
    check(renameFiles.files.size() == 1 && renameFiles.files.at(0).kind == SuVcsChangeKind::Renamed &&
              renameFiles.files.at(0).path == QStringLiteral("renamed.txt") &&
              renameFiles.files.at(0).originalPath == QStringLiteral("file.txt"),
          QStringLiteral("the rename is reported with its old and new path"));

    const SuVcsFileContent renamedAtCommit =
        harness.read(hunksRepository, renamedPath, SuVcsRevision::Commit, renameEntry.id);
    check(renamedAtCommit.exists && renamedAtCommit.revisionId == renameEntry.id &&
              renamedAtCommit.text == hunksHead + QStringLiteral("third\n"),
          QStringLiteral("a commit revision reads the file as of that commit"));
    const SuVcsFileContent oldAtParent =
        harness.read(hunksRepository, hunkPath, SuVcsRevision::Commit, renameEntry.parents.value(0));
    check(oldAtParent.exists && oldAtParent.text == renamedAtCommit.text,
          QStringLiteral("the parent revision reads the file at the old path"));
    const SuVcsFileContent oldAtCommit =
        harness.read(hunksRepository, hunkPath, SuVcsRevision::Commit, renameEntry.id);
    check(!oldAtCommit.exists && oldAtCommit.error.isEmpty(),
          QStringLiteral("the old path has no side in the rename commit"));

    const SuVcsCommitEntry rootEntry = renamedLog.entries.constLast();
    const SuVcsCommitFilesResult rootFiles = harness.commitFiles(hunksRepository, rootEntry.id, {});
    check(rootFiles.success && rootFiles.baseId.isEmpty() && rootFiles.files.size() == 1 &&
              rootFiles.files.at(0).kind == SuVcsChangeKind::Added &&
              rootFiles.files.at(0).path == QStringLiteral("file.txt"),
          QStringLiteral("a root commit lists its whole tree as additions"));

    const SuVcsFileContent emptySide = harness.read(hunksRepository, renamedPath, SuVcsRevision::Empty);
    check(!emptySide.exists && emptySide.error.isEmpty(),
          QStringLiteral("the Empty revision is answered locally without an error"));
    const SuVcsFileContent badCommit =
        harness.read(hunksRepository, renamedPath, SuVcsRevision::Commit, QStringLiteral("not-a-commit"));
    check(!badCommit.error.isEmpty(), QStringLiteral("an invalid commit id is refused"));
    const SuVcsCommitFilesResult badFiles =
        harness.commitFiles(hunksRepository, QStringLiteral("deadbeef"), {});
    check(!badFiles.success && !badFiles.error.isEmpty(),
          QStringLiteral("an unknown commit's file list is refused"));

    runGit(hunksRepository, { QStringLiteral("rm"), QStringLiteral("-q"), QStringLiteral("renamed.txt") });
    runGit(hunksRepository, { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"),
                              QStringLiteral("delete the file") });
    const SuVcsLogResult deletedLog = harness.log(hunksRepository, renamedPath, 10);
    const SuVcsCommitEntry deleteEntry = deletedLog.entries.value(0);
    const SuVcsCommitFilesResult deletedFiles =
        harness.commitFiles(hunksRepository, deleteEntry.id, deleteEntry.parents.value(0));
    check(deletedFiles.success && deletedFiles.files.size() == 1 &&
              deletedFiles.files.at(0).kind == SuVcsChangeKind::Deleted,
          QStringLiteral("a deletion commit reports the removed path"));

    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED" : "PASSED") << ": " << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
