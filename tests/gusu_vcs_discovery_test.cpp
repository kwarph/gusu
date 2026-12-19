// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Repository discovery against temporary local Git repositories.

#include "SuGitCommand.h"
#include "SuGitRepositoryDiscovery.h"
#include "TestGitProcess.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QString>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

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

bool runGit(const QString& directory, const QStringList& arguments, QByteArray* output = nullptr)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.setProcessEnvironment(gitTestEnvironment());
    process.setProgram(QStringLiteral("git"));
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted(5000))
    {
        QTextStream { stderr } << "FAIL: git could not start in " << directory << '\n';
        ++failures;
        return false;
    }
    if (!process.waitForFinished(15000))
    {
        process.kill();
        process.waitForFinished(1000);
        QTextStream { stderr } << "FAIL: git timed out in " << directory << '\n';
        ++failures;
        return false;
    }

    if (output)
    {
        *output = process.readAllStandardOutput();
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
    {
        QTextStream { stderr } << "FAIL: git " << arguments.join(QLatin1Char(' ')) << " in " << directory << " exited "
                               << process.exitCode() << '\n'
                               << QString::fromUtf8(process.readAllStandardError()) << '\n';
        ++failures;
        return false;
    }
    return true;
}

bool initRepository(const QString& path)
{
    if (!QDir {}.mkpath(path))
    {
        check(false, QStringLiteral("the repository directory exists"));
        return false;
    }
    if (!runGit(path, { QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main") }))
    {
        return false;
    }
    runGit(path, { QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Gusu Test") });
    runGit(path, { QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("gusu@example.com") });
    runGit(path, { QStringLiteral("config"), QStringLiteral("commit.gpgsign"), QStringLiteral("false") });

    QFile file { QDir { path }.filePath(QStringLiteral("README.md")) };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        check(false, QStringLiteral("the repository seed file is writable"));
        return false;
    }
    file.write("initial\n");
    file.close();

    runGit(path, { QStringLiteral("add"), QStringLiteral("README.md") });
    runGit(path, { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("initial") });
    return true;
}

const SuVcsRepository* findRepository(const SuGitRepositoryDiscovery::Result& result, const QString& root)
{
    const QString canonical = QFileInfo { root }.canonicalFilePath();
    for (const SuVcsRepository& repository : result.repositories)
    {
        if (QFileInfo { repository.root }.canonicalFilePath() == canonical)
        {
            return &repository;
        }
    }
    return nullptr;
}

SuGitRepositoryDiscovery::Result discover(const QList<SuGitRepositoryDiscovery::Seed>& seeds,
                                          const QString& executable = QStringLiteral("git"))
{
    SuGitRepositoryDiscovery discovery;
    SuGitRepositoryDiscovery::Result result;
    bool finished = false;
    QEventLoop loop;

    QObject::connect(&discovery, &SuGitRepositoryDiscovery::finished, &loop,
                     [&result, &finished, &loop](const SuGitRepositoryDiscovery::Result& value)
    {
        result = value;
        finished = true;
        loop.quit();
    });
    QTimer::singleShot(20000, &loop, &QEventLoop::quit);

    check(discovery.start(seeds, executable), QStringLiteral("the discovery run starts"));
    loop.exec();
    check(finished, QStringLiteral("the discovery run finishes"));
    return result;
}

QString makeDirectory(const QString& parent, const QString& name)
{
    const QString path = QDir { parent }.filePath(name);
    QDir {}.mkpath(path);
    return path;
}

void projectRootIsRepository()
{
    QTemporaryDir temp;
    check(temp.isValid(), QStringLiteral("a temporary directory is available"));
    const QString repository = QDir { temp.path() }.filePath(QStringLiteral("repo"));
    if (!initRepository(repository))
    {
        return;
    }

    const auto result = discover({ { QStringLiteral("proj"), repository } });
    check(result.error.isEmpty(), QStringLiteral("a normal discovery has no error"));
    check(result.repositories.size() == 1, QStringLiteral("one repository is discovered"));
    const SuVcsRepository* found = findRepository(result, repository);
    check(found != nullptr, QStringLiteral("the repository root is reported"));
    if (found)
    {
        check(found->name == QStringLiteral("repo"), QStringLiteral("the repository name is the root basename"));
        check(found->projects == QStringList { QStringLiteral("proj") },
              QStringLiteral("the project is mapped to the repository"));
        check(found->metadataDir.endsWith(QStringLiteral("/.git")),
              QStringLiteral("the metadata directory is reported"));
    }
}

void projectBelowRepository()
{
    QTemporaryDir temp;
    const QString repository = QDir { temp.path() }.filePath(QStringLiteral("repo"));
    if (!initRepository(repository))
    {
        return;
    }
    const QString project = makeDirectory(repository, QStringLiteral("src/app"));

    const auto result = discover({ { QStringLiteral("app"), project } });
    check(result.error.isEmpty(), QStringLiteral("a nested project discovery has no error"));
    check(result.repositories.size() == 1, QStringLiteral("only the enclosing repository is reported"));
    const SuVcsRepository* found = findRepository(result, repository);
    check(found != nullptr, QStringLiteral("the enclosing repository root is reported"));
    if (found)
    {
        check(found->projects == QStringList { QStringLiteral("app") },
              QStringLiteral("the nested project is mapped to the enclosing repository"));
    }
}

void twoProjectsOneRepository()
{
    QTemporaryDir temp;
    const QString repository = QDir { temp.path() }.filePath(QStringLiteral("repo"));
    if (!initRepository(repository))
    {
        return;
    }
    const QString alpha = makeDirectory(repository, QStringLiteral("alpha"));
    const QString beta = makeDirectory(repository, QStringLiteral("beta"));

    const auto result = discover({ { QStringLiteral("alpha"), alpha }, { QStringLiteral("beta"), beta } });
    check(result.repositories.size() == 1, QStringLiteral("two projects in one repository produce one entry"));
    const SuVcsRepository* found = findRepository(result, repository);
    check(found != nullptr, QStringLiteral("the shared repository is reported"));
    if (found)
    {
        check(found->projects.size() == 2 && found->projects.contains(QStringLiteral("alpha")) &&
                  found->projects.contains(QStringLiteral("beta")),
              QStringLiteral("both projects are mapped to the shared repository"));
    }
}

void twoRepositories()
{
    QTemporaryDir temp;
    const QString first = QDir { temp.path() }.filePath(QStringLiteral("first"));
    const QString second = QDir { temp.path() }.filePath(QStringLiteral("second"));
    if (!initRepository(first) || !initRepository(second))
    {
        return;
    }

    const auto result = discover({ { QStringLiteral("first"), first }, { QStringLiteral("second"), second } });
    check(result.repositories.size() == 2, QStringLiteral("two repositories are discovered"));
    check(findRepository(result, first) != nullptr, QStringLiteral("the first repository is present"));
    check(findRepository(result, second) != nullptr, QStringLiteral("the second repository is present"));
}

void nestedRepository()
{
    QTemporaryDir temp;
    const QString outer = QDir { temp.path() }.filePath(QStringLiteral("outer"));
    if (!initRepository(outer))
    {
        return;
    }
    const QString nested = makeDirectory(outer, QStringLiteral("nested"));
    if (!initRepository(nested))
    {
        return;
    }

    const auto result = discover({ { QStringLiteral("outer"), outer } });
    check(result.repositories.size() == 2, QStringLiteral("the outer and nested repositories are discovered"));
    check(findRepository(result, outer) != nullptr, QStringLiteral("the outer repository is present"));
    const SuVcsRepository* found = findRepository(result, nested);
    check(found != nullptr, QStringLiteral("the nested repository is present"));
    if (found)
    {
        check(found->projects == QStringList { QStringLiteral("outer") },
              QStringLiteral("the nested repository keeps the containing project"));
    }
}

void submodule()
{
    QTemporaryDir temp;
    const QString source = QDir { temp.path() }.filePath(QStringLiteral("source"));
    const QString parent = QDir { temp.path() }.filePath(QStringLiteral("parent"));
    if (!initRepository(source) || !initRepository(parent))
    {
        return;
    }

    if (!runGit(parent, { QStringLiteral("-c"), QStringLiteral("protocol.file.allow=always"),
                          QStringLiteral("submodule"), QStringLiteral("add"), source, QStringLiteral("sub") }))
    {
        return;
    }
    runGit(parent,
           { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("add submodule") });

    const auto result = discover({ { QStringLiteral("parent"), parent } });
    check(result.repositories.size() == 2, QStringLiteral("the parent and submodule repositories are discovered"));
    check(findRepository(result, parent) != nullptr, QStringLiteral("the parent repository is present"));
    const QString submodule = QDir { parent }.filePath(QStringLiteral("sub"));
    const SuVcsRepository* found = findRepository(result, submodule);
    check(found != nullptr, QStringLiteral("the initialized submodule is present"));
    if (found)
    {
        check(found->metadataDir.contains(QStringLiteral("modules")),
              QStringLiteral("the submodule metadata directory is resolved"));
        const QString commonDir = result.commonDirectories.value(found->root);
        check(commonDir.contains(QStringLiteral("modules")),
              QStringLiteral("the submodule common directory is resolved"));
    }
}

void notARepository()
{
    QTemporaryDir temp;
    const QString plain = makeDirectory(temp.path(), QStringLiteral("plain"));

    const auto result = discover({ { QStringLiteral("plain"), plain } });
    check(result.repositories.isEmpty(), QStringLiteral("a plain directory yields no repository"));
    check(result.error.isEmpty(), QStringLiteral("not-a-repository is not an error"));
}

void missingGit()
{
    QTemporaryDir temp;
    const QString plain = makeDirectory(temp.path(), QStringLiteral("plain"));

    const auto result = discover({ { QStringLiteral("plain"), plain } }, QStringLiteral("/definitely/not/a/git"));
    check(result.repositories.isEmpty(), QStringLiteral("a missing Git yields no repositories"));
    check(!result.error.isEmpty(), QStringLiteral("a missing Git is reported as an error"));
}

void duplicateSeeds()
{
    QTemporaryDir temp;
    const QString repository = QDir { temp.path() }.filePath(QStringLiteral("repo"));
    if (!initRepository(repository))
    {
        return;
    }
    const QString nestedProject = makeDirectory(repository, QStringLiteral("src/app"));

    const auto result = discover({ { QStringLiteral("root"), repository }, { QStringLiteral("sub"), nestedProject } });
    check(result.repositories.size() == 1, QStringLiteral("duplicate seeds deduplicate to one repository"));
    const SuVcsRepository* found = findRepository(result, repository);
    check(found != nullptr, QStringLiteral("the deduplicated repository is present"));
    if (found)
    {
        check(found->projects.size() == 2, QStringLiteral("both seed projects are kept"));
    }
}

void cancelledDiscovery()
{
    QTemporaryDir temp;
    const QString seed = makeDirectory(temp.path(), QStringLiteral("seed"));
    const QString script = QDir { temp.path() }.filePath(QStringLiteral("fake-git"));
    QFile file { script };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        check(false, QStringLiteral("the fake git script is writable"));
        return;
    }
    file.write("#!/bin/sh\nsleep 5\n");
    file.close();
    check(file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                              QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther |
                              QFileDevice::ExeOther),
          QStringLiteral("the fake git script is executable"));

    SuGitRepositoryDiscovery discovery;
    SuGitRepositoryDiscovery::Result result;
    bool finished = false;
    QEventLoop loop;
    QObject::connect(&discovery, &SuGitRepositoryDiscovery::finished, &loop,
                     [&result, &finished, &loop](const SuGitRepositoryDiscovery::Result& value)
    {
        result = value;
        finished = true;
        loop.quit();
    });
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);

    QElapsedTimer elapsed;
    elapsed.start();
    check(discovery.start({ { QStringLiteral("seed"), seed } }, script),
          QStringLiteral("the discovery run starts with the fake git"));
    QTimer::singleShot(100, &discovery, &SuGitRepositoryDiscovery::cancel);
    loop.exec();

    check(finished, QStringLiteral("a canceled discovery still finishes"));
    check(result.canceled, QStringLiteral("a canceled discovery is marked canceled"));
    check(elapsed.elapsed() < 3000, QStringLiteral("a canceled discovery stops promptly"));
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-discovery-test"));
    Q_UNUSED(app)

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
    qputenv("GIT_CONFIG_SYSTEM", "/dev/null");
    qputenv("GIT_AUTHOR_NAME", "Gusu Test");
    qputenv("GIT_AUTHOR_EMAIL", "gusu@example.com");
    qputenv("GIT_COMMITTER_NAME", "Gusu Test");
    qputenv("GIT_COMMITTER_EMAIL", "gusu@example.com");

    projectRootIsRepository();
    projectBelowRepository();
    twoProjectsOneRepository();
    twoRepositories();
    nestedRepository();
    submodule();
    notARepository();
    missingGit();
    duplicateSeeds();
    cancelledDiscovery();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
