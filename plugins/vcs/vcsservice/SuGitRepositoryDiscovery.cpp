// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuGitRepositoryDiscovery.h"

#include "SuGitCommand.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QTimer>

#include <algorithm>
#include <utility>

QT_BEGIN_NAMESPACE

class SuGitRepositoryDiscoveryPrivate
{
public:
    enum class TaskKind
    {
        Version,
        RevParse,
        Submodules
    };

    struct Task
    {
        TaskKind kind { TaskKind::RevParse };
        QString path;
        QStringList projects;
        bool fromSeed { false };
    };

    struct RepositoryData
    {
        QString root;
        QString metadataDir;
        QString commonDir;
        QSet<QString> projects;
    };

    explicit SuGitRepositoryDiscoveryPrivate(SuGitRepositoryDiscovery* owner);

    void enqueue(Task task);
    void runNext();
    void handleFinished(const Task& task, const SuGitCommand::Result& result);
    void handleVersion(const SuGitCommand::Result& result);
    void handleRevParse(const Task& task, const SuGitCommand::Result& result);
    void handleSubmodules(const Task& task, const SuGitCommand::Result& result);
    void scanNested(const QString& seed, const QStringList& projects);
    void requestSubmodules(const QString& root, const QStringList& projects);
    void addRepository(const QString& root,
                       const QString& metadataDir,
                       const QString& commonDir,
                       const QStringList& projects);
    void noteError(const QString& message);
    void fail(const QString& message);
    void finish();
    QString errorText(const SuGitCommand::Result& result) const;

    SuGitRepositoryDiscovery* owner;
    QString gitExecutable;
    QList<Task> tasks;
    QHash<QString, RepositoryData> repositories; // canonical root -> data
    QSet<QString> submoduleScanned;              // cleaned root
    SuGitCommand* command { nullptr };
    QString error;
    quint64 generation { 0 };
    bool running { false };
    bool finished { false };
    bool canceled { false };
};

SuGitRepositoryDiscoveryPrivate::SuGitRepositoryDiscoveryPrivate(SuGitRepositoryDiscovery* owner) :
    owner { owner }
{
}

void SuGitRepositoryDiscoveryPrivate::enqueue(Task task)
{
    tasks.append(std::move(task));
}

void SuGitRepositoryDiscoveryPrivate::runNext()
{
    if (finished)
    {
        return;
    }
    if (canceled)
    {
        finish();
        return;
    }
    if (tasks.isEmpty())
    {
        finish();
        return;
    }

    const Task task = tasks.takeFirst();
    auto* git = new SuGitCommand { owner };
    command = git;

    QObject::connect(git, &SuGitCommand::finished, owner, [this, task, git](const SuGitCommand::Result& result)
    {
        git->deleteLater();
        if (command == git)
        {
            command = nullptr;
        }
        if (finished)
        {
            return;
        }
        if (canceled)
        {
            finish();
            return;
        }

        handleFinished(task, result);
        if (!finished)
        {
            runNext();
        }
    });

    SuGitCommand::Request request;
    request.executable = gitExecutable;
    if (!task.path.isEmpty())
    {
        request.workingDirectory = task.path;
    }
    request.timeoutMs = 10000;
    if (task.kind == TaskKind::Version)
    {
        request.arguments = { QStringLiteral("--version") };
    }
    else if (task.kind == TaskKind::RevParse)
    {
        request.arguments = { QStringLiteral("rev-parse"), QStringLiteral("--show-toplevel"),
                              QStringLiteral("--absolute-git-dir"), QStringLiteral("--git-common-dir") };
    }
    else
    {
        request.arguments = { QStringLiteral("submodule"), QStringLiteral("status"), QStringLiteral("--recursive") };
    }

    if (!git->start(request))
    {
        command = nullptr;
        git->deleteLater();
        fail(QStringLiteral("The Git command could not be started."));
    }
}

void SuGitRepositoryDiscoveryPrivate::handleFinished(const Task& task, const SuGitCommand::Result& result)
{
    if (result.timedOut)
    {
        fail(QStringLiteral("Git timed out while discovering repositories."));
        return;
    }
    if (result.status == SuProcessRunner::Status::FailedToStart)
    {
        fail(result.error.isEmpty() ? QStringLiteral("Git could not be started.") : result.error);
        return;
    }
    if (result.status == SuProcessRunner::Status::Crash)
    {
        fail(errorText(result));
        return;
    }

    if (task.kind == TaskKind::Version)
    {
        handleVersion(result);
    }
    else if (task.kind == TaskKind::RevParse)
    {
        handleRevParse(task, result);
    }
    else
    {
        handleSubmodules(task, result);
    }
}

void SuGitRepositoryDiscoveryPrivate::handleVersion(const SuGitCommand::Result& result)
{
    if (result.exitCode != 0)
    {
        fail(errorText(result));
        return;
    }
    if (result.standardOutput.trimmed().isEmpty())
    {
        // Git always prints its version. An exit-0/empty answer means the executable is a
        // wrapper or launcher that returned before (or instead of) running Git, so every later
        // command would also look like an empty success.
        fail(QStringLiteral("The Git executable '%1' did not report a version. It may be a wrapper "
                            "that returns success without running Git; check the Git executable in "
                            "the version control settings.")
                 .arg(gitExecutable));
        return;
    }
}

void SuGitRepositoryDiscoveryPrivate::handleRevParse(const Task& task, const SuGitCommand::Result& result)
{
    if (result.exitCode != 0)
    {
        // 128 is Git's ordinary "not a git repository" answer for a directory that is not
        // inside a worktree. Other failures are recorded but do not discard the repositories
        // already found.
        if (result.exitCode != 128)
        {
            noteError(errorText(result));
        }
        return;
    }

    QStringList values;
    const QList<QByteArray> lines = result.standardOutput.split('\n');
    for (const QByteArray& line : lines)
    {
        QString value = QString::fromUtf8(line).trimmed();
        if (!value.isEmpty())
        {
            values.append(value);
        }
    }

    // The three requested values are paths. A launcher that drops Git's exit status and merges
    // its diagnostics into stdout can return 0 with "not a git repository" text as output; that
    // must not become a repository whose root is an error sentence.
    const auto usableDirectory = [](const QString& value)
    {
        if (value.isEmpty() || !QDir::isAbsolutePath(value))
        {
            return false;
        }
        const QFileInfo info { value };
        return info.exists() && info.isDir();
    };
    if (values.size() < 2 || !usableDirectory(values.at(0)) || !usableDirectory(values.at(1)))
    {
        const QString output = QString::fromUtf8(result.standardOutput + '\n' + result.standardError);
        if (output.contains(QStringLiteral("not a git repository"), Qt::CaseInsensitive))
        {
            // The normal answer for a directory outside a worktree. Git exits 128 for it, but
            // some wrappers return 0 and leave the text on stdout.
            return;
        }
        noteError(QStringLiteral("git rev-parse did not return usable repository paths."));
        return;
    }

    const QString root = QDir::cleanPath(values.at(0));
    const QString metadataDir = QDir::cleanPath(values.at(1));
    QString commonDir = values.size() >= 3 ? values.at(2) : QString();
    if (!commonDir.isEmpty() && QFileInfo { commonDir }.isRelative())
    {
        commonDir = QDir { task.path }.absoluteFilePath(commonDir);
    }
    commonDir = QDir::cleanPath(commonDir);
    addRepository(root, metadataDir, commonDir, task.projects);
    if (task.fromSeed)
    {
        scanNested(task.path, task.projects);
    }
    requestSubmodules(root, task.projects);
}

void SuGitRepositoryDiscoveryPrivate::handleSubmodules(const Task& task, const SuGitCommand::Result& result)
{
    if (result.exitCode != 0)
    {
        if (result.exitCode != 128)
        {
            noteError(errorText(result));
        }
        return;
    }

    const QList<QByteArray> lines = result.standardOutput.split('\n');
    for (const QByteArray& rawLine : lines)
    {
        QString line = QString::fromUtf8(rawLine);
        if (line.endsWith(QLatin1Char('\r')))
        {
            line.chop(1);
        }
        if (line.isEmpty())
        {
            continue;
        }

        const QChar status = line.at(0);
        if (status == QLatin1Char('-'))
        {
            // The submodule is not initialized, so there is no repository to inspect.
            continue;
        }

        const qsizetype firstSpace = line.indexOf(QLatin1Char(' '), 1);
        if (firstSpace < 0)
        {
            continue;
        }

        QString path = line.mid(firstSpace + 1);
        const qsizetype describe = path.lastIndexOf(QLatin1String(" ("));
        if (describe > 0 && path.endsWith(QLatin1Char(')')))
        {
            path.truncate(describe);
        }
        path = path.trimmed();
        if (path.isEmpty())
        {
            continue;
        }

        const QString absolute = QDir::cleanPath(QDir { task.path }.absoluteFilePath(path));
        Task candidate;
        candidate.kind = TaskKind::RevParse;
        candidate.path = absolute;
        candidate.projects = task.projects;
        candidate.fromSeed = false;
        enqueue(candidate);
    }
}

void SuGitRepositoryDiscoveryPrivate::scanNested(const QString& seed, const QStringList& projects)
{
    struct Node
    {
        QString path;
        int depth { 0 };
    };

    constexpr int MaxDepth = 4;
    constexpr int MaxDirectories = 500;

    QList<Node> pending;
    pending.append({ seed, 0 });
    int visited = 0;

    while (!pending.isEmpty() && visited < MaxDirectories && !canceled)
    {
        const Node node = pending.takeFirst();
        ++visited;

        const QDir directory { node.path };
        if (!directory.exists())
        {
            continue;
        }

        const QFileInfoList entries =
            directory.entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo& entry : entries)
        {
            if (entry.isSymLink())
            {
                continue;
            }

            const QString name = entry.fileName();
            if (name == QStringLiteral(".git") || name == QStringLiteral(".hg") || name == QStringLiteral(".svn"))
            {
                continue;
            }

            const QString childPath = entry.absoluteFilePath();
            if (QFileInfo { directory.filePath(entry.fileName() + QStringLiteral("/.git")) }.exists())
            {
                Task candidate;
                candidate.kind = TaskKind::RevParse;
                candidate.path = childPath;
                candidate.projects = projects;
                candidate.fromSeed = false;
                enqueue(candidate);
                // A repository boundary is not crossed: repositories nested inside this one
                // are outside the V1 scan.
                continue;
            }

            if (node.depth + 1 <= MaxDepth)
            {
                pending.append({ childPath, node.depth + 1 });
            }
        }
    }
}

void SuGitRepositoryDiscoveryPrivate::requestSubmodules(const QString& root, const QStringList& projects)
{
    const QString key = QDir::cleanPath(root);
    if (submoduleScanned.contains(key))
    {
        return;
    }
    submoduleScanned.insert(key);

    Task task;
    task.kind = TaskKind::Submodules;
    task.path = key;
    task.projects = projects;
    enqueue(task);
}

void SuGitRepositoryDiscoveryPrivate::addRepository(const QString& root,
                                                    const QString& metadataDir,
                                                    const QString& commonDir,
                                                    const QStringList& projects)
{
    const QString cleanRoot = QDir::cleanPath(root);
    QString key = QFileInfo { cleanRoot }.canonicalFilePath();
    if (key.isEmpty())
    {
        key = cleanRoot;
    }

    RepositoryData& data = repositories[key];
    if (data.root.isEmpty())
    {
        data.root = cleanRoot;
        data.metadataDir = QDir::cleanPath(metadataDir);
        data.commonDir = commonDir;
    }
    for (const QString& project : projects)
    {
        if (!project.isEmpty())
        {
            data.projects.insert(project);
        }
    }
}

void SuGitRepositoryDiscoveryPrivate::noteError(const QString& message)
{
    if (error.isEmpty() && !message.isEmpty())
    {
        error = message;
    }
}

void SuGitRepositoryDiscoveryPrivate::fail(const QString& message)
{
    noteError(message);
    tasks.clear();
    finish();
}

void SuGitRepositoryDiscoveryPrivate::finish()
{
    if (finished)
    {
        return;
    }

    finished = true;
    running = false;
    command = nullptr;

    SuGitRepositoryDiscovery::Result result;
    result.error = error;
    result.canceled = canceled;

    QList<QString> keys = repositories.keys();
    std::sort(keys.begin(), keys.end(), [this](const QString& left, const QString& right)
    {
        return repositories.value(left).root < repositories.value(right).root;
    });

    for (const QString& key : keys)
    {
        const RepositoryData& data = repositories[key];
        SuVcsRepository repository;
        repository.root = data.root;
        repository.metadataDir = data.metadataDir;
        repository.name = QFileInfo { data.root }.fileName();
        if (repository.name.isEmpty())
        {
            repository.name = data.root;
        }

        QStringList projects = data.projects.values();
        std::sort(projects.begin(), projects.end());
        repository.projects = projects;
        result.repositories.append(repository);
        if (!data.commonDir.isEmpty())
        {
            result.commonDirectories.insert(data.root, data.commonDir);
        }
    }

    // Emit through the event loop: a finished slot may delete this discovery object, and the
    // caller of finish() still has state to unwind. The generation check also keeps a delayed
    // emission from a previous run out of a new one.
    const quint64 token = generation;
    QTimer::singleShot(0, owner, [this, result, token]()
    {
        if (token == generation && finished)
        {
            emit owner->finished(result);
        }
    });
}

QString SuGitRepositoryDiscoveryPrivate::errorText(const SuGitCommand::Result& result) const
{
    const QString stderrText = QString::fromUtf8(result.standardError).trimmed();
    if (!stderrText.isEmpty())
    {
        return stderrText;
    }
    if (!result.error.isEmpty())
    {
        return result.error;
    }
    if (!result.standardOutput.isEmpty())
    {
        return QString::fromUtf8(result.standardOutput).trimmed();
    }
    return QStringLiteral("The Git command failed.");
}

SuGitRepositoryDiscovery::SuGitRepositoryDiscovery(QObject* parent) :
    QObject { parent }, impl { new SuGitRepositoryDiscoveryPrivate { this } }
{
    qRegisterMetaType<SuGitRepositoryDiscovery::Result>("SuGitRepositoryDiscovery::Result");
}

SuGitRepositoryDiscovery::~SuGitRepositoryDiscovery()
{
    if (impl->command)
    {
        SuGitCommand* command = impl->command;
        impl->command = nullptr;
        // The finished lambda captures the private state; disconnect it before the private
        // object goes away. Deleting the command also stops its process in the runner.
        QObject::disconnect(command, nullptr, this, nullptr);
        delete command;
    }
    delete impl;
}

bool SuGitRepositoryDiscovery::start(const QList<Seed>& seeds, const QString& gitExecutable)
{
    if (impl->running)
    {
        return false;
    }

    ++impl->generation;
    impl->running = true;
    impl->finished = false;
    impl->canceled = false;
    impl->error.clear();
    impl->tasks.clear();
    impl->repositories.clear();
    impl->submoduleScanned.clear();
    impl->gitExecutable = gitExecutable.isEmpty() ? QStringLiteral("git") : gitExecutable;

    for (const Seed& seed : seeds)
    {
        const QString location = seed.location.trimmed();
        if (location.isEmpty())
        {
            continue;
        }

        SuGitRepositoryDiscoveryPrivate::Task task;
        task.kind = SuGitRepositoryDiscoveryPrivate::TaskKind::RevParse;
        task.path = QDir::cleanPath(QFileInfo { location }.absoluteFilePath());
        task.projects = { seed.projectName };
        task.fromSeed = true;
        impl->tasks.append(task);
    }

    if (impl->tasks.isEmpty())
    {
        QTimer::singleShot(0, this, [this]()
        {
            impl->finish();
        });
        return true;
    }

    // Every Git command below depends on the configured executable actually running Git. The
    // version probe catches a missing/inert launcher before it can be mistaken for "not inside
    // a repository", which is otherwise indistinguishable from an empty, successful command.
    SuGitRepositoryDiscoveryPrivate::Task version;
    version.kind = SuGitRepositoryDiscoveryPrivate::TaskKind::Version;
    impl->tasks.prepend(version);

    impl->runNext();
    return true;
}

void SuGitRepositoryDiscovery::cancel()
{
    if (!impl->running || impl->finished)
    {
        return;
    }

    impl->canceled = true;
    impl->tasks.clear();
    if (impl->command)
    {
        impl->command->cancel();
    }
    else
    {
        impl->finish();
    }
}

bool SuGitRepositoryDiscovery::isRunning() const
{
    return impl->running && !impl->finished;
}

QT_END_NAMESPACE
