// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsServiceImpl.h"

#include "SuEditorTopics.h"
#include "SuGitCommand.h"
#include "SuGitRepositoryDiscovery.h"
#include "SuGitStatusParser.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuTextEncoding.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QHash>
#include <QSet>
#include <QTemporaryFile>
#include <QTimer>
#include <QcwSettings.h>
#include <QcwTopicService.h>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{
QString translate(const char* text)
{
    return QCoreApplication::translate("SuVcsServiceImpl", text);
}

QString remoteOperationName(SuVcsRemoteOperation operation)
{
    switch (operation)
    {
    case SuVcsRemoteOperation::Fetch:
        return translate("Fetch");
    case SuVcsRemoteOperation::Pull:
        return translate("Pull");
    case SuVcsRemoteOperation::Push:
        return translate("Push");
    }
    return translate("Fetch");
}

QString cleanAbsolutePath(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }
    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

/// The repository-relative form of @p absolute under @p root, or an empty string when the path
/// is outside the repository or names the root itself.
QString relativeInside(const QString& root, const QString& absolute)
{
    const QString cleanedRoot = QDir::cleanPath(root);
    const QString cleaned = cleanAbsolutePath(absolute);
    if (cleanedRoot.isEmpty() || cleaned.isEmpty() || cleaned == cleanedRoot)
    {
        return {};
    }
    const QString prefix = cleanedRoot + QLatin1Char { '/' };
    if (!cleaned.startsWith(prefix))
    {
        return {};
    }
    return cleaned.mid(prefix.size());
}

bool looksBinary(const QByteArray& bytes)
{
    return bytes.left(8192).contains('\0');
}

/// Git's text for a repository that needs interactive credentials, which the IDE deliberately
/// never prompts for.
bool looksLikeAuthFailure(const QString& error)
{
    const QString text = error.toLower();
    return text.contains(QStringLiteral("authentication failed")) ||
           text.contains(QStringLiteral("permission denied")) ||
           text.contains(QStringLiteral("could not read username")) ||
           text.contains(QStringLiteral("could not read password")) ||
           text.contains(QStringLiteral("terminal prompts disabled")) ||
           text.contains(QStringLiteral("no such identity")) ||
           text.contains(QStringLiteral("host key verification failed"));
}

/// True when a failing `git show <revision>:<path>` only says the object is not there.
/// Parses `git ls-files -u -z` output into relative path -> unmerged stages.
QHash<QString, QSet<int>> parseUnmergedStages(const QByteArray& output)
{
    QHash<QString, QSet<int>> stages;
    const QList<QByteArray> records = output.split('\0');
    for (const QByteArray& record : records)
    {
        if (record.isEmpty())
        {
            continue;
        }
        const int tab = record.indexOf('\t');
        if (tab < 0)
        {
            continue;
        }
        const QList<QByteArray> fields = record.left(tab).split(' ');
        if (fields.size() < 3)
        {
            continue;
        }
        bool ok = false;
        const int stage = fields.at(2).toInt(&ok);
        if (!ok)
        {
            continue;
        }
        stages[QString::fromUtf8(record.mid(tab + 1))].insert(stage);
    }
    return stages;
}

bool missingRevisionObject(const QByteArray& standardError)
{
    const QString text = QString::fromUtf8(standardError);
    return text.contains(QLatin1String("does not exist")) ||
           text.contains(QLatin1String("exists on disk, but not in")) ||
           text.contains(QLatin1String("but not at stage")) || text.contains(QLatin1String("invalid object name")) ||
           text.contains(QLatin1String("unknown revision or path not in the working tree"));
}

/// True for the object ids the history API accepts. The id is passed as one argv element, so
/// this is a shape check rather than a shell-escape guard: it keeps a request from asking Git
/// for a range or an option by accident.
bool isObjectId(const QString& id)
{
    if (id.size() < 4 || id.size() > 64)
    {
        return false;
    }
    for (const QChar character : id)
    {
        if (!character.isDigit() && !(character >= QLatin1Char { 'a' } && character <= QLatin1Char { 'f' }) &&
            !(character >= QLatin1Char { 'A' } && character <= QLatin1Char { 'F' }))
        {
            return false;
        }
    }
    return true;
}

/// Turns Git's `%D` decoration list into the labels the history list shows: no "HEAD -> "
/// arrow, no "tag: " prefix, no duplicates, and HEAD last (the order the reference IDE's History view
/// uses). "origin/HEAD -> origin/main" keeps both names.
QStringList parseRefs(const QString& decorations)
{
    QStringList refs;
    const auto add = [&refs](const QString& raw)
    {
        const QString name = raw.trimmed();
        if (!name.isEmpty() && !refs.contains(name))
        {
            refs.append(name);
        }
    };

    const QStringList parts = decorations.split(QStringLiteral(", "), Qt::SkipEmptyParts);
    for (QString part : parts)
    {
        part = part.trimmed();
        if (part.isEmpty())
        {
            continue;
        }
        if (part.startsWith(QLatin1String("tag: ")))
        {
            part = part.mid(5);
        }
        if (part.contains(QLatin1String(" -> ")))
        {
            const QStringList sides = part.split(QLatin1String(" -> "));
            for (const QString& side : sides)
            {
                add(side);
            }
        }
        else
        {
            add(part);
        }
    }

    if (refs.removeAll(QStringLiteral("HEAD")) > 0)
    {
        refs.append(QStringLiteral("HEAD"));
    }
    return refs;
}

SuVcsChangeKind changeKindForStatus(const QChar letter)
{
    switch (letter.toUpper().unicode())
    {
    case 'A':
        return SuVcsChangeKind::Added;
    case 'D':
        return SuVcsChangeKind::Deleted;
    case 'R':
        return SuVcsChangeKind::Renamed;
    case 'C':
        return SuVcsChangeKind::Copied;
    case 'T':
        return SuVcsChangeKind::TypeChanged;
    case 'M':
    default:
        return SuVcsChangeKind::Modified;
    }
}

/// Parses `git diff-tree --name-status -z` output: a status token, then one path, or for a
/// rename/copy the old and the new path. Under -z every token ends with NUL, including the last.
QList<SuVcsCommitFile> parseCommitFileList(const QByteArray& output)
{
    QList<SuVcsCommitFile> files;
    const QList<QByteArray> tokens = output.split('\0');

    int index = 0;
    while (index < tokens.size())
    {
        const QByteArray status = tokens.at(index++);
        if (status.isEmpty())
        {
            continue;
        }
        const QChar letter = QChar::fromLatin1(status.at(0));

        SuVcsCommitFile file;
        if (letter == QLatin1Char { 'R' } || letter == QLatin1Char { 'C' })
        {
            if (index + 1 >= tokens.size())
            {
                break;
            }
            file.originalPath = QString::fromUtf8(tokens.at(index++));
            file.path = QString::fromUtf8(tokens.at(index++));
        }
        else
        {
            if (index >= tokens.size())
            {
                break;
            }
            file.path = QString::fromUtf8(tokens.at(index++));
        }
        file.kind = changeKindForStatus(letter);
        if (!file.path.isEmpty())
        {
            files.append(file);
        }
    }
    return files;
}

/// Parses `git for-each-ref --format=%(refname)%1f%(refname:short)%1f%(objectname:short)%1f
/// %(upstream:short)%1f%(HEAD)` output. Local branches come first (the current one on top),
/// then remote-tracking branches; `origin/HEAD` is aliases, not a target, so it is dropped.
QList<SuVcsBranch> parseBranchList(const QByteArray& output)
{
    QList<SuVcsBranch> branches;
    const QStringList lines = QString::fromUtf8(output).split(QLatin1Char { '\n' }, Qt::SkipEmptyParts);
    for (const QString& line : lines)
    {
        const QStringList fields = line.split(QChar { 0x1f });
        if (fields.size() < 5)
        {
            continue;
        }

        SuVcsBranch branch;
        branch.fullRef = fields.at(0);
        branch.name = fields.at(1);
        branch.id = fields.at(2);
        branch.upstream = fields.at(3);
        branch.current = fields.at(4).trimmed() == QLatin1String { "*" };
        branch.remote = branch.fullRef.startsWith(QLatin1String { "refs/remotes/" });
        if (branch.name.isEmpty() || branch.name.endsWith(QLatin1String { "/HEAD" }))
        {
            continue;
        }
        branches.append(branch);
    }

    std::sort(branches.begin(), branches.end(),
              [](const SuVcsBranch& left, const SuVcsBranch& right)
    {
        if (left.remote != right.remote)
        {
            return !left.remote;
        }
        if (left.current != right.current)
        {
            return left.current;
        }
        return left.name.compare(right.name, Qt::CaseInsensitive) < 0;
    });
    return branches;
}

/// Parses `git stash list --format=%gd%x1f%H%x1f%gs%x1f%cI%x00` records.
QList<SuVcsStashEntry> parseStashList(const QByteArray& output)
{
    QList<SuVcsStashEntry> entries;
    for (QString record : QString::fromUtf8(output).split(QChar { 0 }))
    {
        while (record.startsWith(QLatin1Char { '\n' }))
        {
            record.remove(0, 1);
        }
        if (record.trimmed().isEmpty())
        {
            continue;
        }
        const QStringList fields = record.split(QChar { 0x1f });
        if (fields.size() < 4)
        {
            continue;
        }

        const int open = fields.at(0).indexOf(QLatin1Char { '{' });
        const int close = fields.at(0).indexOf(QLatin1Char { '}' });
        bool ok = false;
        const int index = open >= 0 && close > open ? fields.at(0).mid(open + 1, close - open - 1).toInt(&ok) : -1;
        if (!ok || index < 0)
        {
            continue;
        }

        SuVcsStashEntry entry;
        entry.index = index;
        entry.id = fields.at(1);
        entry.message = fields.at(2);
        entry.date = QDateTime::fromString(fields.at(3), Qt::ISODate);
        entries.append(entry);
    }
    std::sort(entries.begin(), entries.end(), [](const SuVcsStashEntry& left, const SuVcsStashEntry& right)
    {
        return left.index < right.index;
    });
    return entries;
}

/// Parses `git for-each-ref refs/tags --format=%(refname:short)%1f%(objectname)%1f%(objecttype)`.
QList<SuVcsTagEntry> parseTagList(const QByteArray& output)
{
    QList<SuVcsTagEntry> tags;
    const QStringList lines = QString::fromUtf8(output).split(QLatin1Char { '\n' }, Qt::SkipEmptyParts);
    for (const QString& line : lines)
    {
        const QStringList fields = line.split(QChar { 0x1f });
        if (fields.size() < 3 || fields.at(0).isEmpty())
        {
            continue;
        }
        SuVcsTagEntry tag;
        tag.name = fields.at(0);
        tag.commitId = fields.at(1);
        tag.objectType = fields.at(2);
        tags.append(tag);
    }
    return tags;
}
} // namespace

class SuVcsServiceImplPrivate
{
public:
    struct RepoState
    {
        SuVcsRepository repository;
        QString commonDir;
        SuVcsRepositoryStatus status;
        QHash<QString, SuVcsFileStatus> filesByPath;
        bool hasStatus { false };
        bool dirty { false };
        bool running { false };
        quint64 generation { 0 };
        qint64 lastStartedMs { 0 };
        SuGitCommand* command { nullptr };
    };

    /// One in-flight content read. WorkTree reads have no command and are answered from disk.
    struct ReadJob
    {
        quint64 id { 0 };
        QString key;
        SuVcsContentRequest request;
        SuGitCommand* command { nullptr };
    };

    /// One in-flight stage/unstage command.
    struct OperationJob
    {
        quint64 id { 0 };
        SuVcsOperationKind kind { SuVcsOperationKind::Stage };
        QString key;
        QString root;
        QStringList paths;
        SuGitCommand* command { nullptr };
    };

    /// One in-flight file-history command.
    struct LogJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        QString path;
        int maxEntries { 200 };
        int offset { 0 };
        SuGitCommand* command { nullptr };
    };

    /// One in-flight "paths changed by this commit" command.
    struct CommitFilesJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        QString commitId;
        QString baseId;
        SuGitCommand* command { nullptr };
    };

    /// One in-flight annotate command.
    struct BlameJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        QString path;
        SuGitCommand* command { nullptr };
    };

    /// One in-flight commit command.
    struct CommitJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        QString message;
        bool amend { false };
        SuGitCommand* command { nullptr };
    };

    /// One in-flight hunk patch; the patch itself lives in a temporary file.
    struct HunkJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        QString path;
        QString patchFile;
        SuVcsHunkOperation operation { SuVcsHunkOperation::Stage };
        SuGitCommand* command { nullptr };
    };

    /// One in-flight conflict resolution: inspect the unmerged stages, then checkout/add/rm.
    struct ResolveJob
    {
        enum class Step
        {
            Inspect,
            Checkout,
            Add,
            Remove
        };

        quint64 id { 0 };
        QString key;
        QString root;
        QStringList paths;
        QStringList relatives;
        SuVcsConflictResolution resolution { SuVcsConflictResolution::MarkResolved };
        Step step { Step::Inspect };
        SuGitCommand* command { nullptr };
    };

    /// One in-flight repository-level command: remote, branches, integration, multi-step or a
    /// stash operation. The kind selects which result signal the handler emits.
    struct RepositoryJob
    {
        enum class Kind
        {
            Remote,
            Branches,
            Integration,
            MultiStep,
            Stash,
            StashList
        };

        quint64 id { 0 };
        Kind kind { Kind::Remote };
        QString key;
        QString root;
        SuVcsRemoteOperation remote { SuVcsRemoteOperation::Fetch };
        SuVcsIntegrationKind integration { SuVcsIntegrationKind::Merge };
        QString revision;
        SuVcsMultiStepRequest multiStep;
        SuVcsStashRequest stash;
        SuGitCommand* command { nullptr };
    };

    /// One in-flight branch switch (or branch creation at HEAD).
    struct BranchSwitchJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        QString branch;
        bool create { false };
        SuGitCommand* command { nullptr };
    };

    /// One in-flight single-commit cherry-pick/revert.
    struct PickJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        QString commitId;
        SuVcsCommitAction action { SuVcsCommitAction::CherryPick };
        SuGitCommand* command { nullptr };
    };

    struct TagListJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        SuGitCommand* command { nullptr };
    };

    struct TagDeleteJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        QString name;
        SuGitCommand* command { nullptr };
    };

    struct TagPushJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        QString name;
        SuGitCommand* command { nullptr };
    };

    struct TagFetchJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        SuGitCommand* command { nullptr };
    };

    struct StashFilesJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        int index { 0 };
        SuGitCommand* command { nullptr };
    };

    /// One in-flight lightweight tag creation.
    struct TagJob
    {
        quint64 id { 0 };
        QString key;
        QString root;
        QString name;
        QString commitId;
        SuGitCommand* command { nullptr };
    };

    explicit SuVcsServiceImplPrivate(SuVcsServiceImpl* owner);

    void scheduleDiscovery();
    void beginDiscovery();
    void handleDiscoveryFinished(const SuGitRepositoryDiscovery::Result& result);
    void applyDiscovery(const SuGitRepositoryDiscovery::Result& result);

    void refreshPath(const QString& path);
    void scheduleRefresh(int delayMs);
    void startPendingRefreshes();
    void startRefresh(const QString& key);
    void handleStatusFinished(const QString& key, quint64 generation, const SuGitCommand::Result& result);

    quint64 startContentRead(const SuVcsContentRequest& request);
    void handleContentFinished(quint64 id, const SuGitCommand::Result& result);
    SuVcsFileContent
    decodeContent(const SuVcsContentRequest& request, quint64 id, const QByteArray& bytes, bool truncated) const;
    SuVcsFileContent readWorkTree(const SuVcsContentRequest& request, quint64 id) const;
    void deliverContent(SuVcsFileContent content);

    quint64 startOperation(SuVcsOperationKind kind, const QString& root, const QStringList& absolutePaths);
    void handleOperationFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverOperation(SuVcsOperationResult result);

    quint64 startCommit(const SuVcsCommitRequest& request);
    void handleCommitFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverCommit(SuVcsCommitResult result);

    quint64 startLog(const SuVcsLogRequest& request);
    void handleLogFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverLog(SuVcsLogResult result);

    quint64 startCommitFiles(const SuVcsCommitFilesRequest& request);
    void handleCommitFilesFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverCommitFiles(SuVcsCommitFilesResult result);

    quint64 startBlame(const SuVcsBlameRequest& request);
    void handleBlameFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverBlame(SuVcsBlameResult result);

    quint64 startRemote(const SuVcsRemoteRequest& request);
    quint64 startBranches(const SuVcsBranchListRequest& request);
    quint64 startBranchSwitch(const SuVcsBranchSwitchRequest& request);
    quint64 startPick(const SuVcsPickRequest& request);
    void handlePickFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverPick(SuVcsPickResult result);
    quint64 startCreateTag(const SuVcsTagRequest& request);
    void handleTagFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverTag(SuVcsTagResult result);
    quint64 startTagList(const SuVcsTagListRequest& request);
    void handleTagListFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverTagList(SuVcsTagListResult result);
    quint64 startTagDelete(const SuVcsTagDeleteRequest& request);
    void handleTagDeleteFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverTagDelete(SuVcsTagDeleteResult result);
    quint64 startTagPush(const SuVcsTagPushRequest& request);
    void handleTagPushFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverTagPush(SuVcsTagPushResult result);
    quint64 startTagFetch(const SuVcsTagFetchRequest& request);
    void handleTagFetchFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverTagFetch(SuVcsTagFetchResult result);
    void handleBranchSwitchFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverBranchSwitch(SuVcsBranchSwitchResult result);
    quint64 startIntegration(const SuVcsIntegrationRequest& request);
    quint64 startMultiStep(const SuVcsMultiStepRequest& request);
    quint64 startStash(const SuVcsStashRequest& request);
    quint64 startStashList(const SuVcsStashListRequest& request);
    quint64 startStashFiles(const SuVcsStashFilesRequest& request);
    void handleStashFilesFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverStashFiles(SuVcsStashFilesResult result);
    quint64 startRepositoryCommand(const RepositoryJob& job,
                                   const QStringList& arguments,
                                   int timeoutMs,
                                   const QMap<QString, QString>& environment = {});
    void handleRepositoryFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverRepositoryFailure(const RepositoryJob& job, const QString& error, bool canceled = false);
    QString commandOutput(const SuGitCommand::Result& result) const;
    void markRepositoryDirty(const QString& key);

    quint64 startApplyHunk(const SuVcsHunkRequest& request);
    void handleHunkFinished(quint64 id, const SuGitCommand::Result& result);
    void deliverHunk(SuVcsHunkResult result);

    quint64 startResolve(const QString& root, const QStringList& absolutePaths, SuVcsConflictResolution resolution);
    void startResolveStep(quint64 id);
    void handleResolveFinished(quint64 id, const SuGitCommand::Result& result);
    void finishResolve(quint64 id, bool success, const QString& error, bool canceled = false);
    void deliverResolution(SuVcsResolutionResult result);
    void cancelAdditionalRequests();

    void setStatus(const QString& key, SuVcsRepositoryStatus status);
    bool sameStatus(const SuVcsRepositoryStatus& left, const SuVcsRepositoryStatus& right) const;
    void setLastError(const QString& error);
    QString errorText(const SuGitCommand::Result& result) const;
    SuVcsOperation operationFor(const QString& metadataDir) const;

    QString repoKeyForPath(const QString& path) const;
    QString canonicalKey(const QString& root) const;
    QList<QString> sortedKeys() const;
    QList<SuGitRepositoryDiscovery::Seed> seeds() const;

    /// The open project that owns @p root: the one whose location is the root, else the
    /// innermost project inside it. Null when the root belongs to no opened project.
    SuProject* projectForRoot(const QString& root) const;

    /// The pull strategy in effect for @p root, and where it comes from.
    SuVcsPullModeState pullModeForRoot(const QString& root) const;

    void rebuildWatcher();
    void cancelCommand(RepoState& state);
    void handleActivation();

    SuVcsServiceImpl* owner;
    QHash<QString, RepoState> repositories;
    QHash<quint64, ReadJob> reads;
    QHash<quint64, OperationJob> operations;
    QHash<quint64, CommitJob> commits;
    QHash<quint64, ResolveJob> resolutions;
    QHash<quint64, HunkJob> hunks;
    QHash<quint64, LogJob> logs;
    QHash<quint64, CommitFilesJob> commitFiles;
    QHash<quint64, BlameJob> blames;
    QHash<quint64, RepositoryJob> repositoryJobs;
    QHash<quint64, BranchSwitchJob> branchSwitches;
    QHash<quint64, PickJob> picks;
    QHash<quint64, TagJob> tags;
    QHash<quint64, TagListJob> tagLists;
    QHash<quint64, StashFilesJob> stashFiles;
    QHash<quint64, TagDeleteJob> tagDeletes;
    QHash<quint64, TagPushJob> tagPushes;
    QHash<quint64, TagFetchJob> tagFetches;
    SuGitRepositoryDiscovery* discovery { nullptr };
    QTimer* discoveryTimer { nullptr };
    QTimer* refreshTimer { nullptr };
    QFileSystemWatcher* watcher { nullptr };
    QHash<QString, QSet<QString>> watchRepos; // watched path -> repository keys

    QString gitExecutable { QStringLiteral("git") };
    bool gitExecutableOverridden { false };
    QString lastError;
    qint64 lastDiscoveryMs { 0 };
    qint64 lastActivationRefreshMs { 0 };
    quint64 revisionCounter { 0 };
    quint64 generationCounter { 0 };
    quint64 requestCounter { 0 };
    quint64 statusRuns { 0 };
    bool started { false };
    bool stopping { false };
    bool discoveryRunning { false };
    bool discoveryNeeded { false };

    static constexpr int RefreshDebounceMs = 250;
    static constexpr int DiscoveryDebounceMs = 500;
    static constexpr int MinRefreshIntervalMs = 500;
    static constexpr int MaxConcurrentRefreshes = 4;
    static constexpr int StatusTimeoutMs = 30000;
    static constexpr int ReadTimeoutMs = 15000;
    static constexpr int OperationTimeoutMs = 60000;
    static constexpr int CommitTimeoutMs = 60000;
    // Network operations may wait on a slow server; the runner still reports a timeout so a
    // dead connection cannot hang the job forever.
    static constexpr int RemoteTimeoutMs = 300000;
    static constexpr int IntegrationTimeoutMs = 300000;
    static constexpr int RepositoryQueryTimeoutMs = 30000;
    static constexpr int StashTimeoutMs = 60000;
};

SuVcsServiceImplPrivate::SuVcsServiceImplPrivate(SuVcsServiceImpl* owner) :
    owner { owner }
{
}

QString SuVcsServiceImplPrivate::canonicalKey(const QString& root) const
{
    const QString cleaned = QDir::cleanPath(root);
    const QString canonical = QFileInfo { cleaned }.canonicalFilePath();
    return canonical.isEmpty() ? cleaned : canonical;
}

QList<QString> SuVcsServiceImplPrivate::sortedKeys() const
{
    QList<QString> keys = repositories.keys();
    std::sort(keys.begin(), keys.end(), [this](const QString& left, const QString& right)
    {
        return repositories.value(left).repository.root < repositories.value(right).repository.root;
    });
    return keys;
}

QList<SuGitRepositoryDiscovery::Seed> SuVcsServiceImplPrivate::seeds() const
{
    QList<SuGitRepositoryDiscovery::Seed> result;
    for (SuProject* project : projectManager->allProjects())
    {
        if (!project || !project->isOpened() || project->location().isEmpty())
        {
            continue;
        }
        SuGitRepositoryDiscovery::Seed seed;
        seed.projectName = project->name();
        seed.location = project->location();
        result.append(seed);
    }
    return result;
}

SuProject* SuVcsServiceImplPrivate::projectForRoot(const QString& root) const
{
    const QString cleanedRoot = QDir::cleanPath(root);
    if (cleanedRoot.isEmpty())
    {
        return nullptr;
    }

    SuProject* deepest = nullptr;
    qsizetype deepestLength = -1;
    for (SuProject* project : projectManager->allProjects())
    {
        if (!project || !project->isOpened())
        {
            continue;
        }

        const QString location = QDir::cleanPath(project->location());
        if (location.isEmpty())
        {
            continue;
        }

        if (location == cleanedRoot)
        {
            // The project that *is* the repository owns the value, even when a nested project
            // exists: that is the one the reader opened to work on the repository.
            return project;
        }

        if (location.startsWith(cleanedRoot + QLatin1Char { '/' }) && location.size() > deepestLength)
        {
            deepest = project;
            deepestLength = location.size();
        }
    }

    return deepest;
}

SuVcsPullModeState SuVcsServiceImplPrivate::pullModeForRoot(const QString& root) const
{
    SuVcsPullModeState state;

    const QString key = repoKeyForPath(root);
    if (key.isEmpty())
    {
        return state;
    }
    state.hasRepository = true;

    const QString settingsKey = QString(suVcsProjectPullModeKey());
    SuProject* project = projectForRoot(repositories.value(key).repository.root);
    if (project && project->hasSettingValue(settingsKey))
    {
        state.projectOverride = true;
        state.projectName = project->name();
        state.mode = suVcsPullModeFromValue(project->settingValue(settingsKey).toString());
        return state;
    }

    state.mode = suVcsPullModeFromValue(
        QcwSettings::get().value(QString(suVcsWorkspacePullModeKey()), QStringLiteral("ff-only")).toString());
    return state;
}

QString SuVcsServiceImplPrivate::repoKeyForPath(const QString& path) const
{
    const QString cleaned = QDir::cleanPath(path);
    QString best;
    qsizetype bestLength = -1;
    for (auto it = repositories.cbegin(); it != repositories.cend(); ++it)
    {
        const QString& root = it->repository.root;
        if (root.isEmpty())
        {
            continue;
        }
        if (cleaned == root || cleaned.startsWith(root + QLatin1Char('/')))
        {
            if (root.size() > bestLength)
            {
                best = it.key();
                bestLength = root.size();
            }
        }
    }
    return best;
}

void SuVcsServiceImplPrivate::setLastError(const QString& error)
{
    if (lastError == error)
    {
        return;
    }
    lastError = error;
    emit owner->lastErrorChanged(lastError);
}

void SuVcsServiceImplPrivate::scheduleDiscovery()
{
    if (!started || stopping)
    {
        return;
    }
    discoveryNeeded = true;
    if (!discoveryRunning)
    {
        discoveryTimer->start(DiscoveryDebounceMs);
    }
}

void SuVcsServiceImplPrivate::beginDiscovery()
{
    if (!started || stopping || discoveryRunning)
    {
        return;
    }

    discoveryTimer->stop();
    discoveryNeeded = false;
    discoveryRunning = true;
    lastDiscoveryMs = QDateTime::currentMSecsSinceEpoch();

    const QList<SuGitRepositoryDiscovery::Seed> projectSeeds = seeds();
    if (projectSeeds.isEmpty())
    {
        discoveryRunning = false;
        SuGitRepositoryDiscovery::Result empty;
        applyDiscovery(empty);
        return;
    }

    if (!discovery->start(projectSeeds, gitExecutable))
    {
        discoveryRunning = false;
        setLastError(QStringLiteral("The repository discovery could not be started."));
        return;
    }
}

void SuVcsServiceImplPrivate::handleDiscoveryFinished(const SuGitRepositoryDiscovery::Result& result)
{
    discoveryRunning = false;
    if (stopping || !started)
    {
        return;
    }

    if (!result.error.isEmpty())
    {
        setLastError(result.error);
    }
    else
    {
        setLastError({});
    }

    // A transient Git failure must not erase the last known repositories. A successful empty
    // answer (no projects, or no repository) does remove them.
    if (!result.error.isEmpty() && result.repositories.isEmpty() && !repositories.isEmpty())
    {
        return;
    }

    applyDiscovery(result);

    if (discoveryNeeded)
    {
        discoveryTimer->start(DiscoveryDebounceMs);
    }
}

void SuVcsServiceImplPrivate::applyDiscovery(const SuGitRepositoryDiscovery::Result& result)
{
    QHash<QString, SuVcsRepository> found;
    QHash<QString, QString> common;
    for (const SuVcsRepository& repository : result.repositories)
    {
        const QString key = canonicalKey(repository.root);
        if (key.isEmpty())
        {
            continue;
        }
        found.insert(key, repository);
        common.insert(key, result.commonDirectories.value(repository.root));
    }

    bool changed = false;

    // Remove repositories that are no longer discovered, canceling their status job first.
    const QList<QString> oldKeys = repositories.keys();
    for (const QString& key : oldKeys)
    {
        if (found.contains(key))
        {
            continue;
        }

        RepoState& state = repositories[key];
        cancelCommand(state);
        emit owner->repositoryRemoved(state.repository.root);
        repositories.remove(key);
        changed = true;
    }

    QSet<QString> added;
    for (auto it = found.cbegin(); it != found.cend(); ++it)
    {
        const QString& key = it.key();
        const SuVcsRepository& repository = it.value();
        const QString commonDir = common.value(key);

        auto existing = repositories.find(key);
        if (existing != repositories.end())
        {
            RepoState& state = *existing;
            const bool repositoryChanged =
                state.repository.root != repository.root || state.repository.metadataDir != repository.metadataDir ||
                state.repository.name != repository.name || state.repository.projects != repository.projects;
            state.repository = repository;
            state.commonDir = commonDir;
            if (repositoryChanged)
            {
                changed = true;
            }
            continue;
        }

        RepoState state;
        state.repository = repository;
        state.commonDir = commonDir;
        state.generation = ++generationCounter;
        state.dirty = true;
        repositories.insert(key, state);
        added.insert(key);
        changed = true;
    }

    rebuildWatcher();

    if (!added.isEmpty())
    {
        scheduleRefresh(RefreshDebounceMs);
    }

    if (changed)
    {
        emit owner->repositoriesChanged();
    }
}

void SuVcsServiceImplPrivate::refreshPath(const QString& path)
{
    if (!started || stopping || path.isEmpty())
    {
        return;
    }

    const QString cleaned = QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
    const QString key = repoKeyForPath(cleaned);
    if (key.isEmpty())
    {
        return;
    }

    auto it = repositories.find(key);
    if (it == repositories.end())
    {
        return;
    }
    it->dirty = true;
    scheduleRefresh(RefreshDebounceMs);
}

void SuVcsServiceImplPrivate::scheduleRefresh(int delayMs)
{
    if (!started || stopping)
    {
        return;
    }
    if (!refreshTimer->isActive())
    {
        refreshTimer->start(delayMs);
    }
}

void SuVcsServiceImplPrivate::startPendingRefreshes()
{
    if (!started || stopping)
    {
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    int running = 0;
    for (const RepoState& state : repositories)
    {
        if (state.running)
        {
            ++running;
        }
    }

    bool dirtyLeft = false;
    qint64 nextWait = -1;

    for (const QString& key : sortedKeys())
    {
        auto it = repositories.find(key);
        if (it == repositories.end() || !it->dirty || it->running)
        {
            continue;
        }

        dirtyLeft = true;
        if (running >= MaxConcurrentRefreshes)
        {
            nextWait = qMax(nextWait, qint64 { RefreshDebounceMs });
            continue;
        }

        if (it->lastStartedMs > 0)
        {
            const qint64 elapsed = now - it->lastStartedMs;
            if (elapsed < MinRefreshIntervalMs)
            {
                nextWait = qMax(nextWait, MinRefreshIntervalMs - elapsed);
                continue;
            }
        }

        startRefresh(key);
        ++running;
    }

    // Recompute after starting: a started repository is no longer dirty.
    dirtyLeft = false;
    for (auto it = repositories.cbegin(); it != repositories.cend(); ++it)
    {
        if (it->dirty && !it->running)
        {
            dirtyLeft = true;
            break;
        }
    }

    if (dirtyLeft)
    {
        refreshTimer->start(nextWait > 0 ? static_cast<int>(nextWait) : RefreshDebounceMs);
    }
}

void SuVcsServiceImplPrivate::startRefresh(const QString& key)
{
    auto it = repositories.find(key);
    if (it == repositories.end() || it->running)
    {
        return;
    }

    RepoState& state = *it;
    state.dirty = false;
    state.running = true;
    state.lastStartedMs = QDateTime::currentMSecsSinceEpoch();
    ++statusRuns;

    auto* command = new SuGitCommand { owner };
    state.command = command;
    const quint64 generation = state.generation;

    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, key, generation, command](const SuGitCommand::Result& result)
    {
        command->deleteLater();
        auto stateIt = repositories.find(key);
        if (stateIt != repositories.end() && stateIt->command == command)
        {
            stateIt->command = nullptr;
            stateIt->running = false;
        }
        if (stopping || !started)
        {
            return;
        }

        handleStatusFinished(key, generation, result);
        scheduleRefresh(RefreshDebounceMs);
    });

    SuGitCommand::Request request;
    request.executable = gitExecutable;
    request.workingDirectory = state.repository.root;
    request.timeoutMs = StatusTimeoutMs;
    request.maxOutputBytes = 16 * 1024 * 1024;
    request.arguments = { QStringLiteral("-c"),
                          QStringLiteral("core.fsmonitor=false"),
                          QStringLiteral("-c"),
                          QStringLiteral("color.status=false"),
                          QStringLiteral("status"),
                          QStringLiteral("--porcelain=v2"),
                          QStringLiteral("--branch"),
                          QStringLiteral("-z"),
                          QStringLiteral("--untracked-files=normal"),
                          QStringLiteral("--ignore-submodules=none") };

    if (!command->start(request))
    {
        state.command = nullptr;
        state.running = false;
        state.dirty = true;
        command->deleteLater();
        setLastError(QStringLiteral("The Git status command could not be started."));
        scheduleRefresh(RefreshDebounceMs);
    }
}

void SuVcsServiceImplPrivate::handleStatusFinished(const QString& key,
                                                   quint64 generation,
                                                   const SuGitCommand::Result& result)
{
    auto it = repositories.find(key);
    if (it == repositories.end())
    {
        return;
    }

    RepoState& state = *it;
    if (state.generation != generation)
    {
        if (state.dirty)
        {
            scheduleRefresh(RefreshDebounceMs);
        }
        return;
    }

    if (result.timedOut || result.status != SuProcessRunner::Status::Normal || result.exitCode != 0)
    {
        const QString error = errorText(result);
        SuVcsRepositoryStatus next = state.hasStatus ? state.status : SuVcsRepositoryStatus {};
        next.root = state.repository.root;
        next.metadataDir = state.repository.metadataDir;
        next.name = state.repository.name;
        next.error = error;
        setStatus(key, next);
        setLastError(error);

        if (result.exitCode == 128)
        {
            // The directory stopped being a repository; let discovery remove it.
            scheduleDiscovery();
        }
        return;
    }

    SuVcsRepositoryStatus next = SuGitStatusParser::parse(result.standardOutput, state.repository.root);
    next.root = state.repository.root;
    next.metadataDir = state.repository.metadataDir;
    next.name = state.repository.name;
    next.operation = operationFor(state.repository.metadataDir);
    next.truncated = next.truncated || result.truncated;
    next.error.clear();

    // A parent repository reports a known nested repository as one untracked directory. The
    // nested repository already lists its own files; drop the duplicate parent entry.
    QSet<QString> nestedRoots;
    for (auto other = repositories.cbegin(); other != repositories.cend(); ++other)
    {
        if (other.key() != key)
        {
            nestedRoots.insert(QDir::cleanPath(other->repository.root));
        }
    }

    QList<SuVcsFileStatus> filtered;
    filtered.reserve(next.files.size());
    QHash<QString, SuVcsFileStatus> filesByPath;
    for (const SuVcsFileStatus& file : next.files)
    {
        const QString absolute = QDir::cleanPath(QDir { state.repository.root }.absoluteFilePath(file.path));
        if (file.unstaged == SuVcsChangeKind::Untracked && nestedRoots.contains(absolute))
        {
            continue;
        }

        filtered.append(file);
        filesByPath.insert(absolute, file);
    }
    next.files = filtered;

    const bool changed = !state.hasStatus || !sameStatus(state.status, next);
    state.hasStatus = true;
    state.filesByPath = filesByPath;
    if (changed)
    {
        next.revision = ++revisionCounter;
        state.status = next;
        setLastError({});
        emit owner->repositoryStatusChanged(next);
    }
    else
    {
        next.revision = state.status.revision;
        state.status = next;
        setLastError({});
    }

    auto after = repositories.find(key);
    if (after != repositories.end() && after->dirty)
    {
        scheduleRefresh(RefreshDebounceMs);
    }
}

quint64 SuVcsServiceImplPrivate::startContentRead(const SuVcsContentRequest& request)
{
    const quint64 id = ++requestCounter;

    SuVcsContentRequest cleaned = request;
    cleaned.root = QDir::cleanPath(request.root);
    cleaned.path = cleanAbsolutePath(request.path);

    const auto fail = [this, &cleaned, id](const QString& error)
    {
        SuVcsFileContent content;
        content.id = id;
        content.root = cleaned.root;
        content.path = cleaned.path;
        content.revision = cleaned.revision;
        content.revisionId = cleaned.revisionId;
        content.error = error;
        deliverContent(content);
        return id;
    };

    if (cleaned.revision == SuVcsRevision::Empty)
    {
        // A side with no object (the parent of a root commit). This is a normal answer, not a
        // missing repository path, so it is served before the repository lookup.
        SuVcsFileContent content;
        content.id = id;
        content.root = cleaned.root;
        content.path = cleaned.path;
        content.revision = cleaned.revision;
        content.revisionId = cleaned.revisionId;
        deliverContent(content);
        return id;
    }

    const QString key = canonicalKey(cleaned.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }

    const QString relative = relativeInside(repo->repository.root, cleaned.path);
    if (relative.isEmpty())
    {
        return fail(translate("The path is not inside the repository: %1").arg(cleaned.path));
    }
    cleaned.root = repo->repository.root;

    if (cleaned.revision == SuVcsRevision::Commit && !isObjectId(cleaned.revisionId))
    {
        return fail(translate("The commit id is not valid: %1").arg(cleaned.revisionId));
    }

    if (cleaned.revision == SuVcsRevision::WorkTree)
    {
        deliverContent(readWorkTree(cleaned, id));
        return id;
    }

    if (cleaned.revision == SuVcsRevision::Head && repo->hasStatus && repo->status.unborn)
    {
        // The first commit has not been made: every file has an empty HEAD side.
        SuVcsFileContent content;
        content.id = id;
        content.root = cleaned.root;
        content.path = cleaned.path;
        content.revision = cleaned.revision;
        content.revisionId = cleaned.revisionId;
        deliverContent(content);
        return id;
    }

    ReadJob job;
    job.id = id;
    job.key = key;
    job.request = cleaned;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    reads.insert(id, job);

    QObject::connect(command, &SuGitCommand::finished, owner, [this, id](const SuGitCommand::Result& result)
    {
        handleContentFinished(id, result);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = cleaned.root;
    commandRequest.timeoutMs = ReadTimeoutMs;
    // One byte over the cap is enough to tell "at the limit" from "above it"; the truncation flag
    // covers everything beyond.
    commandRequest.maxOutputBytes = SuVcsContentLimits::MaxBytes + 1;
    QString revisionSpecifier;
    switch (cleaned.revision)
    {
    case SuVcsRevision::Head:
        revisionSpecifier = QStringLiteral("HEAD:");
        break;
    case SuVcsRevision::Index:
        revisionSpecifier = QStringLiteral(":");
        break;
    case SuVcsRevision::Base:
        revisionSpecifier = QStringLiteral(":1:");
        break;
    case SuVcsRevision::Ours:
        revisionSpecifier = QStringLiteral(":2:");
        break;
    case SuVcsRevision::Theirs:
        revisionSpecifier = QStringLiteral(":3:");
        break;
    case SuVcsRevision::Commit:
        revisionSpecifier = cleaned.revisionId + QLatin1Char { ':' };
        break;
    case SuVcsRevision::WorkTree:
    case SuVcsRevision::Empty:
        break;
    }
    commandRequest.arguments = { QStringLiteral("show"), revisionSpecifier + relative };

    if (!command->start(commandRequest))
    {
        reads.remove(id);
        command->deleteLater();
        return fail(translate("The Git read command could not be started."));
    }
    return id;
}

void SuVcsServiceImplPrivate::handleContentFinished(quint64 id, const SuGitCommand::Result& result)
{
    auto it = reads.find(id);
    if (it == reads.end())
    {
        return;
    }

    const ReadJob job = *it;
    reads.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsFileContent content;
    content.id = id;
    content.root = job.request.root;
    content.path = job.request.path;
    content.revision = job.request.revision;
    content.revisionId = job.request.revisionId;

    if (result.status != SuProcessRunner::Status::Normal)
    {
        if (result.timedOut)
        {
            content.error = translate("The Git read timed out.");
        }
        else if (!result.error.isEmpty())
        {
            content.error = result.error;
        }
        else
        {
            content.error = translate("Git could not read the file.");
        }
        deliverContent(content);
        return;
    }

    if (result.exitCode != 0)
    {
        if (missingRevisionObject(result.standardError))
        {
            // A normal state: the path has no content in this revision.
            deliverContent(content);
            return;
        }
        content.error = QString::fromUtf8(result.standardError).trimmed();
        if (content.error.isEmpty())
        {
            content.error = translate("Git could not read the file.");
        }
        deliverContent(content);
        return;
    }

    deliverContent(decodeContent(job.request, id, result.standardOutput, result.truncated));
}

SuVcsFileContent SuVcsServiceImplPrivate::decodeContent(const SuVcsContentRequest& request,
                                                        quint64 id,
                                                        const QByteArray& bytes,
                                                        bool truncated) const
{
    SuVcsFileContent content;
    content.id = id;
    content.root = request.root;
    content.path = request.path;
    content.revision = request.revision;
    content.revisionId = request.revisionId;

    if (truncated || bytes.size() > SuVcsContentLimits::MaxBytes)
    {
        content.tooLarge = true;
        return content;
    }
    const QString fallback = SuTextEncoding::defaultForPath(request.path);
    const QString bom = SuTextEncoding::bomEncoding(bytes);
    const bool wide = SuTextEncoding::isWideEncoding(bom.isEmpty() ? fallback : bom);
    if (looksBinary(bytes) && !wide)
    {
        content.binary = true;
        return content;
    }

    const SuTextEncoding::Decoded decoded = SuTextEncoding::decode(bytes, fallback, false);
    QString text = decoded.text;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    if (text.count(QLatin1Char { '\n' }) + 1 > SuVcsContentLimits::MaxLines)
    {
        content.tooLarge = true;
        return content;
    }

    content.exists = true;
    content.text = text;
    return content;
}

SuVcsFileContent SuVcsServiceImplPrivate::readWorkTree(const SuVcsContentRequest& request, quint64 id) const
{
    SuVcsFileContent content;
    content.id = id;
    content.root = request.root;
    content.path = request.path;
    content.revision = request.revision;
    content.revisionId = request.revisionId;

    const QFileInfo info { request.path };
    if (!info.exists() || !info.isFile())
    {
        return content;
    }
    if (info.size() > SuVcsContentLimits::MaxBytes)
    {
        content.tooLarge = true;
        return content;
    }

    QFile file { request.path };
    if (!file.open(QIODevice::ReadOnly))
    {
        content.error = translate("The file cannot be read: %1").arg(request.path);
        return content;
    }
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError)
    {
        content.error = translate("The file cannot be read: %1").arg(request.path);
        return content;
    }
    return decodeContent(request, id, bytes, false);
}

void SuVcsServiceImplPrivate::deliverContent(SuVcsFileContent content)
{
    QMetaObject::invokeMethod(owner, [this, content]()
    {
        emit owner->fileContentReady(content);
    }, Qt::QueuedConnection);
}

quint64
SuVcsServiceImplPrivate::startOperation(SuVcsOperationKind kind, const QString& root, const QStringList& absolutePaths)
{
    const quint64 id = ++requestCounter;

    SuVcsOperationResult result;
    result.id = id;
    result.kind = kind;
    result.root = QDir::cleanPath(root);

    const auto fail = [this, &result](const QString& error)
    {
        result.error = error;
        deliverOperation(result);
        return result.id;
    };

    const QString key = canonicalKey(result.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }
    if (absolutePaths.isEmpty())
    {
        return fail(translate("No files were selected."));
    }

    QStringList relatives;
    for (const QString& path : absolutePaths)
    {
        const QString cleaned = cleanAbsolutePath(path);
        const QString relative = relativeInside(repo->repository.root, cleaned);
        if (relative.isEmpty())
        {
            return fail(translate("The path is not inside the repository: %1").arg(path));
        }
        result.paths.append(cleaned);
        if (!relatives.contains(relative))
        {
            relatives.append(relative);
        }
    }
    result.root = repo->repository.root;

    OperationJob job;
    job.id = id;
    job.kind = kind;
    job.key = key;
    job.root = result.root;
    job.paths = result.paths;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    operations.insert(id, job);

    QObject::connect(command, &SuGitCommand::finished, owner, [this, id](const SuGitCommand::Result& commandResult)
    {
        handleOperationFinished(id, commandResult);
    });

    SuGitCommand::Request request;
    request.executable = gitExecutable;
    request.workingDirectory = job.root;
    request.timeoutMs = OperationTimeoutMs;
    request.maxOutputBytes = 1024 * 1024;

    if (kind == SuVcsOperationKind::Stage)
    {
        request.arguments = { QStringLiteral("add"), QStringLiteral("-A"), QStringLiteral("--") };
    }
    else if (kind == SuVcsOperationKind::Revert)
    {
        // Both sides: a staged-only change is reset and an unstaged one is checked out again.
        request.arguments = { QStringLiteral("restore"), QStringLiteral("--source=HEAD"), QStringLiteral("--staged"),
                              QStringLiteral("--worktree"), QStringLiteral("--") };
    }
    else if (repo->hasStatus && repo->status.unborn)
    {
        // There is no HEAD to reset to, so unstage by dropping the entries from the index only.
        // The working-tree files stay where they are.
        request.arguments = { QStringLiteral("rm"), QStringLiteral("--cached"), QStringLiteral("-q"),
                              QStringLiteral("-r"), QStringLiteral("-f"),       QStringLiteral("--") };
    }
    else
    {
        request.arguments = { QStringLiteral("reset"), QStringLiteral("-q"), QStringLiteral("--") };
    }
    request.arguments += relatives;

    if (!command->start(request))
    {
        operations.remove(id);
        command->deleteLater();
        return fail(translate("The Git command could not be started."));
    }
    return id;
}

void SuVcsServiceImplPrivate::handleOperationFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = operations.find(id);
    if (it == operations.end())
    {
        return;
    }

    const OperationJob job = *it;
    operations.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsOperationResult result;
    result.id = job.id;
    result.kind = job.kind;
    result.root = job.root;
    result.paths = job.paths;

    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        if (commandResult.timedOut)
        {
            result.error = translate("The Git command timed out.");
        }
        else
        {
            result.error = QString::fromUtf8(commandResult.standardError).trimmed();
            if (result.error.isEmpty())
            {
                result.error = commandResult.error;
            }
            if (result.error.isEmpty())
            {
                result.error = job.kind == SuVcsOperationKind::Stage  ? translate("Git could not stage the files.") :
                               job.kind == SuVcsOperationKind::Revert ? translate("Git could not revert the files.") :
                                                                        translate("Git could not unstage the files.");
            }
        }
    }
    else
    {
        result.success = true;
        auto repo = repositories.find(job.key);
        if (repo != repositories.end())
        {
            repo->dirty = true;
            scheduleRefresh(RefreshDebounceMs);
        }
    }

    deliverOperation(result);
}

void SuVcsServiceImplPrivate::deliverOperation(SuVcsOperationResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->operationFinished(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startCommit(const SuVcsCommitRequest& request)
{
    const quint64 id = ++requestCounter;

    SuVcsCommitResult result;
    result.id = id;
    result.root = QDir::cleanPath(request.root);
    result.message = request.message;
    result.amend = request.amend;

    const auto fail = [this, &result](const QString& error)
    {
        result.error = error;
        deliverCommit(result);
        return result.id;
    };

    const QString key = canonicalKey(result.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }

    const QString message = request.message.trimmed();
    if (message.isEmpty())
    {
        return fail(translate("The commit message is empty."));
    }
    result.root = repo->repository.root;

    CommitJob job;
    job.id = id;
    job.key = key;
    job.root = result.root;
    job.message = message;
    job.amend = request.amend;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    commits.insert(id, job);

    QObject::connect(command, &SuGitCommand::finished, owner, [this, id](const SuGitCommand::Result& commandResult)
    {
        handleCommitFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = CommitTimeoutMs;
    commandRequest.maxOutputBytes = 1024 * 1024;
    // One argument, not a shell string: a multi-line message keeps its blank line.
    commandRequest.arguments = { QStringLiteral("commit"), QStringLiteral("-q") };
    if (job.amend)
    {
        commandRequest.arguments.append(QStringLiteral("--amend"));
    }
    commandRequest.arguments.append(QStringLiteral("-m"));
    commandRequest.arguments.append(job.message);

    if (!command->start(commandRequest))
    {
        commits.remove(id);
        command->deleteLater();
        return fail(translate("The Git commit command could not be started."));
    }
    return id;
}

void SuVcsServiceImplPrivate::handleCommitFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = commits.find(id);
    if (it == commits.end())
    {
        return;
    }

    const CommitJob job = *it;
    commits.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsCommitResult result;
    result.id = job.id;
    result.root = job.root;
    result.message = job.message;
    result.amend = job.amend;

    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        if (commandResult.timedOut)
        {
            result.error = translate("The Git commit timed out.");
        }
        else
        {
            result.error = QString::fromUtf8(commandResult.standardError).trimmed();
            if (result.error.isEmpty())
            {
                // "nothing to commit" and similar refusals are printed on stdout, after the
                // branch/upstream hint; the last non-empty line is the actual reason.
                const QString output = QString::fromUtf8(commandResult.standardOutput).trimmed();
                if (!output.isEmpty())
                {
                    const QStringList lines = output.split(QLatin1Char { '\n' }, Qt::SkipEmptyParts);
                    result.error = lines.isEmpty() ? output : lines.last().trimmed();
                }
            }
            if (result.error.isEmpty())
            {
                result.error = commandResult.error;
            }
            if (result.error.isEmpty())
            {
                result.error = translate("Git could not commit the changes.");
            }
        }
    }
    else
    {
        result.success = true;
        auto repo = repositories.find(job.key);
        if (repo != repositories.end())
        {
            repo->dirty = true;
            scheduleRefresh(RefreshDebounceMs);
        }
    }

    deliverCommit(result);
}

void SuVcsServiceImplPrivate::deliverCommit(SuVcsCommitResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->commitFinished(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startLog(const SuVcsLogRequest& request)
{
    const quint64 id = ++requestCounter;

    SuVcsLogResult result;
    result.id = id;
    result.root = QDir::cleanPath(request.root);
    result.path = QDir::cleanPath(request.path);

    const auto fail = [this, &result](const QString& error)
    {
        result.error = error;
        deliverLog(result);
        return result.id;
    };

    const QString key = canonicalKey(result.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }
    const bool repositoryWide = result.path.isEmpty();
    QString relative;
    if (!repositoryWide)
    {
        relative = relativeInside(repo->repository.root, result.path);
        if (relative.isEmpty())
        {
            return fail(translate("The path is not inside the repository: %1").arg(request.path));
        }
    }
    result.root = repo->repository.root;
    const int maxEntries = qBound(1, request.maxEntries, 1000);
    result.offset = qMax(0, request.offset);

    LogJob job;
    job.id = id;
    job.key = key;
    job.root = result.root;
    job.path = result.path;
    job.maxEntries = maxEntries;
    job.offset = result.offset;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    logs.insert(id, job);

    QObject::connect(command, &SuGitCommand::finished, owner, [this, id](const SuGitCommand::Result& commandResult)
    {
        handleLogFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = 30000;
    commandRequest.maxOutputBytes = 16 * 1024 * 1024;
    commandRequest.arguments = { QStringLiteral("log") };
    if (!repositoryWide)
    {
        // --follow carries one file's history across renames and needs a single path.
        commandRequest.arguments.append(QStringLiteral("--follow"));
    }
    commandRequest.arguments.append(QStringLiteral("-n"));
    commandRequest.arguments.append(QString::number(maxEntries + 1));
    if (job.offset > 0)
    {
        // --skip pages the newest commits; the view keeps the previous page in front.
        commandRequest.arguments.append(QStringLiteral("--skip"));
        commandRequest.arguments.append(QString::number(job.offset));
    }
    commandRequest.arguments.append(
        // Unit separators keep subjects with spaces intact and make every field independently
        // addressable; the record separator survives a multi-line body, which is newline-joined.
        QStringLiteral("--format=%H%x1f%h%x1f%an%x1f%ae%x1f%aI%x1f%cn%x1f%ce%x1f%cI%x1f%P%x1f%D%x1f%s%x1f%b%x00"));
    if (!repositoryWide)
    {
        commandRequest.arguments.append(QStringLiteral("--"));
        commandRequest.arguments.append(relative);
    }

    if (!command->start(commandRequest))
    {
        logs.remove(id);
        command->deleteLater();
        return fail(translate("The Git log command could not be started."));
    }
    return id;
}

void SuVcsServiceImplPrivate::handleLogFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = logs.find(id);
    if (it == logs.end())
    {
        return;
    }

    const LogJob job = *it;
    logs.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsLogResult result;
    result.id = job.id;
    result.root = job.root;
    result.path = job.path;
    result.offset = job.offset;

    // An unborn branch has no commits to list; Git would fail with "does not have any commits
    // yet". That is a valid empty history, not an error.
    const auto repo = repositories.constFind(job.key);
    if (repo != repositories.constEnd() && repo->hasStatus && repo->status.unborn)
    {
        result.success = true;
        deliverLog(result);
        return;
    }

    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        if (commandResult.timedOut)
        {
            result.error = translate("The Git log command timed out.");
        }
        else
        {
            result.error = QString::fromUtf8(commandResult.standardError).trimmed();
            if (result.error.isEmpty())
            {
                result.error = commandResult.error;
            }
            if (result.error.isEmpty())
            {
                result.error = translate("Git could not read the file history.");
            }
        }
    }
    else if (commandResult.truncated)
    {
        result.error = translate("The file history is too large to read.");
    }
    else
    {
        result.success = true;
        QList<SuVcsCommitEntry> entries;
        const QString output = QString::fromUtf8(commandResult.standardOutput);
        // git prints one newline after each --format record; the NUL record separator lets a
        // multi-line %b body (which cannot contain NUL) stay inside one record.
        for (QString record : output.split(QChar { 0 }))
        {
            while (record.startsWith(QLatin1Char { '\n' }))
            {
                record.remove(0, 1);
            }
            if (record.trimmed().isEmpty())
            {
                continue;
            }
            const QStringList fields = record.split(QChar { 0x1f });
            if (fields.size() < 11)
            {
                continue;
            }
            SuVcsCommitEntry entry;
            entry.id = fields.at(0);
            entry.shortId = fields.at(1);
            entry.author = fields.at(2);
            entry.authorEmail = fields.at(3);
            entry.authorDate = QDateTime::fromString(fields.at(4), Qt::ISODate);
            entry.committer = fields.at(5);
            entry.committerEmail = fields.at(6);
            entry.committerDate = QDateTime::fromString(fields.at(7), Qt::ISODate);
            entry.parents = fields.at(8).split(QLatin1Char { ' ' }, Qt::SkipEmptyParts);
            entry.refs = parseRefs(fields.at(9));
            entry.subject = fields.at(10);
            if (fields.size() > 11)
            {
                entry.body = fields.mid(11).join(QChar { 0x1f });
            }
            entries.append(entry);
        }
        result.hasMore = entries.size() > job.maxEntries;
        if (result.hasMore)
        {
            entries = entries.mid(0, job.maxEntries);
        }
        result.entries = entries;
    }

    deliverLog(result);
}

void SuVcsServiceImplPrivate::deliverLog(SuVcsLogResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->logReady(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startCommitFiles(const SuVcsCommitFilesRequest& request)
{
    const quint64 id = ++requestCounter;

    SuVcsCommitFilesResult result;
    result.id = id;
    result.root = QDir::cleanPath(request.root);
    result.commitId = request.commitId.trimmed();
    result.baseId = request.baseId.trimmed();

    const auto fail = [this, &result](const QString& error)
    {
        result.error = error;
        deliverCommitFiles(result);
        return result.id;
    };

    const QString key = canonicalKey(result.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }
    if (!isObjectId(result.commitId))
    {
        return fail(translate("The commit id is not valid: %1").arg(result.commitId));
    }
    if (!result.baseId.isEmpty() && !isObjectId(result.baseId))
    {
        return fail(translate("The base commit id is not valid: %1").arg(result.baseId));
    }
    result.root = repo->repository.root;

    CommitFilesJob job;
    job.id = id;
    job.key = key;
    job.root = result.root;
    job.commitId = result.commitId;
    job.baseId = result.baseId;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    commitFiles.insert(id, job);

    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, id](const SuGitCommand::Result& commandResult)
    {
        handleCommitFilesFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = 30000;
    commandRequest.maxOutputBytes = 8 * 1024 * 1024;
    commandRequest.arguments = { QStringLiteral("diff-tree"),
                                 QStringLiteral("--no-commit-id"),
                                 QStringLiteral("--name-status"),
                                 QStringLiteral("-r"),
                                 QStringLiteral("-z"),
                                 QStringLiteral("-M") };
    if (job.baseId.isEmpty())
    {
        // A root commit has no parent to compare with: list its whole tree as additions.
        commandRequest.arguments.append(QStringLiteral("--root"));
    }
    else
    {
        // The first parent the caller chose; a merge commit would otherwise produce a combined
        // diff with a shape the view cannot present as "the file list of this commit".
        commandRequest.arguments.append(job.baseId);
    }
    commandRequest.arguments.append(job.commitId);

    if (!command->start(commandRequest))
    {
        commitFiles.remove(id);
        command->deleteLater();
        return fail(translate("The Git history command could not be started."));
    }
    return id;
}

void SuVcsServiceImplPrivate::handleCommitFilesFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = commitFiles.find(id);
    if (it == commitFiles.end())
    {
        return;
    }

    const CommitFilesJob job = *it;
    commitFiles.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsCommitFilesResult result;
    result.id = job.id;
    result.root = job.root;
    result.commitId = job.commitId;
    result.baseId = job.baseId;

    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        if (commandResult.timedOut)
        {
            result.error = translate("The Git history command timed out.");
        }
        else
        {
            result.error = QString::fromUtf8(commandResult.standardError).trimmed();
            if (result.error.isEmpty())
            {
                result.error = commandResult.error;
            }
            if (result.error.isEmpty())
            {
                result.error = translate("Git could not read the commit's files.");
            }
        }
    }
    else if (commandResult.truncated)
    {
        result.error = translate("The commit touches too many files to list.");
    }
    else
    {
        result.success = true;
        result.files = parseCommitFileList(commandResult.standardOutput);
    }

    deliverCommitFiles(result);
}

void SuVcsServiceImplPrivate::deliverCommitFiles(SuVcsCommitFilesResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->commitFilesReady(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startBlame(const SuVcsBlameRequest& request)
{
    const quint64 id = ++requestCounter;

    SuVcsBlameResult result;
    result.id = id;
    result.root = QDir::cleanPath(request.root);
    result.path = QDir::cleanPath(request.path);

    const auto fail = [this, &result](const QString& error)
    {
        result.error = error;
        deliverBlame(result);
        return result.id;
    };

    const QString key = canonicalKey(result.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }
    if (result.path.isEmpty())
    {
        return fail(translate("No file was selected."));
    }
    const QString relative = relativeInside(repo->repository.root, result.path);
    if (relative.isEmpty())
    {
        return fail(translate("The path is not inside the repository: %1").arg(request.path));
    }
    result.root = repo->repository.root;

    BlameJob job;
    job.id = id;
    job.key = key;
    job.root = result.root;
    job.path = result.path;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    blames.insert(id, job);

    QObject::connect(command, &SuGitCommand::finished, owner, [this, id](const SuGitCommand::Result& commandResult)
    {
        handleBlameFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = 60000;
    commandRequest.maxOutputBytes = 16 * 1024 * 1024;
    commandRequest.arguments = {
        QStringLiteral("blame"),
        QStringLiteral("--line-porcelain"),
        QStringLiteral("--"),
        relative,
    };

    if (!command->start(commandRequest))
    {
        blames.remove(id);
        command->deleteLater();
        return fail(translate("The Git blame command could not be started."));
    }
    return id;
}

void SuVcsServiceImplPrivate::handleBlameFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = blames.find(id);
    if (it == blames.end())
    {
        return;
    }

    const BlameJob job = *it;
    blames.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsBlameResult result;
    result.id = job.id;
    result.root = job.root;
    result.path = job.path;

    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        if (commandResult.timedOut)
        {
            result.error = translate("The Git blame command timed out.");
        }
        else
        {
            result.error = QString::fromUtf8(commandResult.standardError).trimmed();
            if (result.error.isEmpty())
            {
                result.error = commandResult.error;
            }
            if (result.error.isEmpty())
            {
                result.error = translate("Git could not annotate the file.");
            }
        }
        deliverBlame(result);
        return;
    }

    const auto isHex = [](const QString& text)
    {
        if (text.size() < 7 || text.size() > 64)
        {
            return false;
        }
        for (const QChar character : text)
        {
            if (!character.isDigit() &&
                (character.toLower() < QLatin1Char { 'a' } || character.toLower() > QLatin1Char { 'f' }))
            {
                return false;
            }
        }
        return true;
    };
    const auto isDigits = [](const QString& text)
    {
        if (text.isEmpty())
        {
            return false;
        }
        for (const QChar character : text)
        {
            if (!character.isDigit())
            {
                return false;
            }
        }
        return true;
    };

    result.success = true;
    constexpr int MaxBlameLines = 200000;
    QString sha;
    QString author;
    QString email;
    QString summary;
    qint64 authorTime = 0;
    int finalLine = 0;
    bool haveHeader = false;
    const QString output = QString::fromUtf8(commandResult.standardOutput);
    for (const QString& line : output.split(QLatin1Char { '\n' }))
    {
        if (line.startsWith(QLatin1Char { '\t' }))
        {
            if (haveHeader && result.lines.size() < MaxBlameLines)
            {
                SuVcsBlameLine entry;
                entry.line = finalLine;
                entry.commitId = sha;
                entry.shortId = sha.left(7);
                entry.author = author;
                entry.authorEmail = email;
                entry.summary = summary;
                if (authorTime > 0)
                {
                    entry.authorDate = QDateTime::fromSecsSinceEpoch(authorTime, Qt::UTC);
                }
                result.lines.append(entry);
            }
            continue;
        }

        const QStringList fields = line.split(QLatin1Char { ' ' });
        if (fields.size() >= 3 && isHex(fields.at(0)) && isDigits(fields.at(1)) && isDigits(fields.at(2)))
        {
            sha = fields.at(0);
            finalLine = fields.at(2).toInt();
            author.clear();
            email.clear();
            summary.clear();
            authorTime = 0;
            haveHeader = true;
            continue;
        }
        if (line.startsWith(QStringLiteral("author ")))
        {
            author = line.mid(7);
        }
        else if (line.startsWith(QStringLiteral("author-mail ")))
        {
            email = line.mid(12).trimmed();
            if (email.startsWith(QLatin1Char { '<' }) && email.endsWith(QLatin1Char { '>' }))
            {
                email = email.mid(1, email.size() - 2);
            }
        }
        else if (line.startsWith(QStringLiteral("author-time ")))
        {
            authorTime = line.mid(12).toLongLong();
        }
        else if (line.startsWith(QStringLiteral("summary ")))
        {
            summary = line.mid(8);
        }
    }

    deliverBlame(result);
}

void SuVcsServiceImplPrivate::deliverBlame(SuVcsBlameResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->blameReady(result);
    }, Qt::QueuedConnection);
}

QString SuVcsServiceImplPrivate::commandOutput(const SuGitCommand::Result& result) const
{
    QString output = QString::fromUtf8(result.standardOutput).trimmed();
    const QString diagnostics = QString::fromUtf8(result.standardError).trimmed();
    if (!diagnostics.isEmpty())
    {
        if (!output.isEmpty())
        {
            output += QLatin1Char { '\n' };
        }
        output += diagnostics;
    }
    return output;
}

void SuVcsServiceImplPrivate::markRepositoryDirty(const QString& key)
{
    auto repo = repositories.find(key);
    if (repo != repositories.end())
    {
        repo->dirty = true;
        scheduleRefresh(RefreshDebounceMs);
    }
}

void SuVcsServiceImplPrivate::deliverRepositoryFailure(const RepositoryJob& job,
                                                       const QString& error,
                                                       bool canceled)
{
    switch (job.kind)
    {
    case RepositoryJob::Kind::Remote:
    {
        SuVcsRemoteResult result;
        result.id = job.id;
        result.root = job.root;
        result.operation = job.remote;
        result.canceled = canceled;
        result.error = error;
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->remoteFinished(result);
        }, Qt::QueuedConnection);
        break;
    }
    case RepositoryJob::Kind::Branches:
    {
        SuVcsBranchListResult result;
        result.id = job.id;
        result.root = job.root;
        result.canceled = canceled;
        result.error = error;
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->branchesReady(result);
        }, Qt::QueuedConnection);
        break;
    }
    case RepositoryJob::Kind::Integration:
    {
        SuVcsIntegrationResult result;
        result.id = job.id;
        result.root = job.root;
        result.revision = job.revision;
        result.kind = job.integration;
        result.canceled = canceled;
        result.error = error;
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->integrationFinished(result);
        }, Qt::QueuedConnection);
        break;
    }
    case RepositoryJob::Kind::MultiStep:
    {
        SuVcsMultiStepResult result;
        result.id = job.id;
        result.root = job.root;
        result.operation = job.multiStep.operation;
        result.action = job.multiStep.action;
        result.canceled = canceled;
        result.error = error;
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->multiStepFinished(result);
        }, Qt::QueuedConnection);
        break;
    }
    case RepositoryJob::Kind::Stash:
    {
        SuVcsStashResult result;
        result.id = job.id;
        result.root = job.root;
        result.action = job.stash.action;
        result.index = job.stash.index;
        result.canceled = canceled;
        result.error = error;
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->stashFinished(result);
        }, Qt::QueuedConnection);
        break;
    }
    case RepositoryJob::Kind::StashList:
    {
        SuVcsStashListResult result;
        result.id = job.id;
        result.root = job.root;
        result.canceled = canceled;
        result.error = error;
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->stashListReady(result);
        }, Qt::QueuedConnection);
        break;
    }
    }
}

quint64 SuVcsServiceImplPrivate::startRepositoryCommand(const RepositoryJob& job,
                                                        const QStringList& arguments,
                                                        int timeoutMs,
                                                        const QMap<QString, QString>& environment)
{
    auto* command = new SuGitCommand { owner };
    RepositoryJob running = job;
    running.command = command;
    repositoryJobs.insert(running.id, running);

    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, id = running.id](const SuGitCommand::Result& commandResult)
    {
        handleRepositoryFinished(id, commandResult);
    });

    SuGitCommand::Request request;
    request.executable = gitExecutable;
    request.workingDirectory = running.root;
    request.timeoutMs = timeoutMs;
    request.maxOutputBytes = 2 * 1024 * 1024;
    request.arguments = arguments;
    request.environment = environment;

    if (running.kind == RepositoryJob::Kind::Remote)
    {
        const QString repositoryName = QFileInfo { running.root }.fileName();
        request.processLabel = repositoryName.isEmpty() ?
                                   remoteOperationName(running.remote) :
                                   translate("%1 — %2").arg(remoteOperationName(running.remote), repositoryName);
        request.processKind = SuProcessKind::Other;
        // Git writes progress to stderr. Forward every chunk so the VCS console can show it
        // while the command is still running instead of only after it finishes.
        QObject::connect(command, &SuGitCommand::output, owner, [this, id = running.id](const QByteArray& data)
        {
            emit owner->remoteOutput(id, data);
        });
    }

    const bool started = command->start(request);
    if (!started)
    {
        repositoryJobs.remove(running.id);
        command->deleteLater();
        deliverRepositoryFailure(running, translate("The Git command could not be started."));
    }
    else if (running.kind == RepositoryJob::Kind::Remote)
    {
        emit owner->remoteStarted(running.id, running.root, running.remote);
    }
    return running.id;
}

quint64 SuVcsServiceImplPrivate::startRemote(const SuVcsRemoteRequest& request)
{
    const quint64 id = ++requestCounter;

    RepositoryJob job;
    job.id = id;
    job.kind = RepositoryJob::Kind::Remote;
    job.remote = request.operation;

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        job.root = QDir::cleanPath(request.root);
        deliverRepositoryFailure(job, translate("The path is not inside a known repository."));
        return id;
    }
    job.key = key;
    job.root = repo->repository.root;

    QStringList arguments;
    QMap<QString, QString> environment;
    switch (request.operation)
    {
    case SuVcsRemoteOperation::Fetch:
        arguments = { QStringLiteral("fetch"), QStringLiteral("--prune"), QStringLiteral("--progress") };
        break;
    case SuVcsRemoteOperation::Pull:
    {
        // The project that owns the repository decides; the workspace value is the fallback, so
        // one repository's merge policy never changes how another one pulls.
        const SuVcsPullMode pullMode = pullModeForRoot(job.root).mode;
        if (pullMode == SuVcsPullMode::Merge)
        {
            // A merge pull may need a merge message; never open an editor for it.
            arguments = { QStringLiteral("pull"), QStringLiteral("--progress"), QStringLiteral("--no-rebase"),
                          QStringLiteral("--no-edit") };
            environment.insert(QStringLiteral("GIT_MERGE_AUTOEDIT"), QStringLiteral("no"));
            environment.insert(QStringLiteral("GIT_EDITOR"), QStringLiteral("true"));
        }
        else if (pullMode == SuVcsPullMode::Rebase)
        {
            // Replay local commits on top of the upstream. A conflict leaves the usual
            // rebase-merge/rebase-apply state, so the existing Continue/Skip/Abort actions apply.
            arguments = { QStringLiteral("pull"), QStringLiteral("--progress"), QStringLiteral("--rebase") };
            environment.insert(QStringLiteral("GIT_EDITOR"), QStringLiteral("true"));
            environment.insert(QStringLiteral("GIT_SEQUENCE_EDITOR"), QStringLiteral("true"));
        }
        else
        {
            // Fast-forward only: a pull must never create an unexpected merge commit. A branch
            // that diverged from its upstream reports Git's error and the user can merge/rebase.
            arguments = { QStringLiteral("pull"), QStringLiteral("--progress"), QStringLiteral("--ff-only") };
        }
        break;
    }
    case SuVcsRemoteOperation::Push:
        // A branch created here has no upstream yet, and a plain `git push` refuses it with
        // "The current branch <name> has no upstream branch". push.autoSetupRemote makes that one
        // push publish the branch under its own name and record the tracking ref, so ahead/behind
        // works from then on; a branch that already has an upstream is pushed exactly as before,
        // and a detached HEAD keeps Git's own refusal. Set per command, never in the repository:
        // it only describes what this push does when there is no upstream to honour. Git older
        // than 2.37 ignores the key and reports its usual refusal.
        arguments = { QStringLiteral("-c"), QStringLiteral("push.autoSetupRemote=true"), QStringLiteral("push"),
                      QStringLiteral("--progress") };
        break;
    }
    return startRepositoryCommand(job, arguments, RemoteTimeoutMs, environment);
}

quint64 SuVcsServiceImplPrivate::startBranches(const SuVcsBranchListRequest& request)
{
    const quint64 id = ++requestCounter;

    RepositoryJob job;
    job.id = id;
    job.kind = RepositoryJob::Kind::Branches;

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        job.root = QDir::cleanPath(request.root);
        deliverRepositoryFailure(job, translate("The path is not inside a known repository."));
        return id;
    }
    job.key = key;
    job.root = repo->repository.root;

    return startRepositoryCommand(job,
                                  { QStringLiteral("for-each-ref"),
                                    // for-each-ref spells a hex escape as %xx (no 'x'), unlike
                                    // git log's %xNN.
                                    QStringLiteral("--format=%(refname)%1f%(refname:short)%1f%(objectname:short)%1f"
                                                   "%(upstream:short)%1f%(HEAD)"),
                                    QStringLiteral("refs/heads"), QStringLiteral("refs/remotes") },
                                  RepositoryQueryTimeoutMs);
}

quint64 SuVcsServiceImplPrivate::startBranchSwitch(const SuVcsBranchSwitchRequest& request)
{
    const quint64 id = ++requestCounter;

    SuVcsBranchSwitchResult result;
    result.id = id;
    result.root = QDir::cleanPath(request.root);
    result.branch = request.branch.trimmed();
    result.create = request.create;

    const auto fail = [this, &result](const QString& error)
    {
        result.error = error;
        deliverBranchSwitch(result);
        return result.id;
    };

    const QString key = canonicalKey(result.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }
    result.root = repo->repository.root;

    if (result.branch.isEmpty())
    {
        return fail(translate("No branch was selected."));
    }
    if (result.branch.startsWith(QLatin1Char { '-' }))
    {
        return fail(translate("The branch name is not valid: %1").arg(result.branch));
    }
    if (operationFor(repo->repository.metadataDir) != SuVcsOperation::None)
    {
        return fail(translate("Finish or abort the operation in progress before switching branches."));
    }

    BranchSwitchJob job;
    job.id = id;
    job.key = key;
    job.root = result.root;
    job.branch = result.branch;
    job.create = result.create;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    branchSwitches.insert(id, job);

    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, id](const SuGitCommand::Result& commandResult)
    {
        handleBranchSwitchFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = OperationTimeoutMs;
    // checkout is available on every Git the IDE supports; switch would need >= 2.23.
    commandRequest.arguments = { QStringLiteral("checkout") };
    if (job.create)
    {
        commandRequest.arguments.append(QStringLiteral("-b"));
    }
    commandRequest.arguments.append(job.branch);

    if (!command->start(commandRequest))
    {
        branchSwitches.remove(id);
        command->deleteLater();
        return fail(translate("The Git branch switch could not be started."));
    }
    return id;
}

void SuVcsServiceImplPrivate::handleBranchSwitchFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = branchSwitches.find(id);
    if (it == branchSwitches.end())
    {
        return;
    }

    const BranchSwitchJob job = *it;
    branchSwitches.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsBranchSwitchResult result;
    result.id = job.id;
    result.root = job.root;
    result.branch = job.branch;
    result.create = job.create;

    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        if (commandResult.timedOut)
        {
            result.error = translate("The Git branch switch timed out.");
        }
        else
        {
            result.error = QString::fromUtf8(commandResult.standardError).trimmed();
            if (result.error.isEmpty())
            {
                result.error = commandResult.error;
            }
            if (result.error.isEmpty())
            {
                result.error = translate("Git could not switch branches.");
            }
        }
    }
    else
    {
        result.success = true;
        markRepositoryDirty(job.key);
    }

    deliverBranchSwitch(result);
}

void SuVcsServiceImplPrivate::deliverBranchSwitch(SuVcsBranchSwitchResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->branchSwitchFinished(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startPick(const SuVcsPickRequest& request)
{
    const quint64 id = ++requestCounter;

    SuVcsPickResult result;
    result.id = id;
    result.root = QDir::cleanPath(request.root);
    result.commitId = request.commitId.trimmed();
    result.action = request.action;

    const auto fail = [this, &result](const QString& error)
    {
        result.error = error;
        deliverPick(result);
        return result.id;
    };

    const QString key = canonicalKey(result.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }
    result.root = repo->repository.root;
    if (result.commitId.isEmpty())
    {
        return fail(translate("No commit was selected."));
    }
    if (result.commitId.startsWith(QLatin1Char { '-' }))
    {
        return fail(translate("The commit id is not valid: %1").arg(result.commitId));
    }
    if (operationFor(repo->repository.metadataDir) != SuVcsOperation::None)
    {
        return fail(translate("Finish or abort the operation in progress first."));
    }

    PickJob job;
    job.id = id;
    job.key = key;
    job.root = result.root;
    job.commitId = result.commitId;
    job.action = request.action;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    picks.insert(id, job);
    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, id](const SuGitCommand::Result& commandResult)
    {
        handlePickFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = OperationTimeoutMs;
    if (request.action == SuVcsCommitAction::Revert)
    {
        commandRequest.arguments = { QStringLiteral("revert"), QStringLiteral("--no-edit"), job.commitId };
    }
    else
    {
        commandRequest.arguments = { QStringLiteral("cherry-pick"), job.commitId };
    }
    commandRequest.environment.insert(QStringLiteral("GIT_EDITOR"), QStringLiteral("true"));
    commandRequest.environment.insert(QStringLiteral("GIT_MERGE_AUTOEDIT"), QStringLiteral("no"));

    if (!command->start(commandRequest))
    {
        picks.remove(id);
        command->deleteLater();
        return fail(translate("The Git command could not be started."));
    }
    return id;
}

void SuVcsServiceImplPrivate::handlePickFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = picks.find(id);
    if (it == picks.end())
    {
        return;
    }
    const PickJob job = *it;
    picks.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsPickResult result;
    result.id = job.id;
    result.root = job.root;
    result.commitId = job.commitId;
    result.action = job.action;

    const bool failed =
        commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0;
    if (!failed)
    {
        result.success = true;
        result.output = commandOutput(commandResult);
        markRepositoryDirty(job.key);
    }
    else
    {
        const auto repo = repositories.constFind(job.key);
        const SuVcsOperation current =
            repo == repositories.constEnd() ? SuVcsOperation::None :
                                              operationFor(repo->repository.metadataDir);
        const SuVcsOperation expected = job.action == SuVcsCommitAction::Revert ? SuVcsOperation::Revert :
                                                                                 SuVcsOperation::CherryPick;
        if (current == expected)
        {
            result.success = true;
            result.conflicts = true;
            result.output = commandOutput(commandResult);
            markRepositoryDirty(job.key);
        }
        else
        {
            result.canceled = commandResult.canceled;
            if (commandResult.timedOut)
            {
                result.error = translate("The Git command timed out.");
            }
            else
            {
                result.error = QString::fromUtf8(commandResult.standardError).trimmed();
                if (result.error.isEmpty())
                {
                    result.error = commandResult.error;
                }
                if (result.error.isEmpty())
                {
                    result.error = translate("Git could not apply the commit.");
                }
            }
        }
    }
    deliverPick(result);
}

void SuVcsServiceImplPrivate::deliverPick(SuVcsPickResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->pickFinished(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startTagList(const SuVcsTagListRequest& request)
{
    const quint64 id = ++requestCounter;

    TagListJob job;
    job.id = id;

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        SuVcsTagListResult result;
        result.id = id;
        result.root = QDir::cleanPath(request.root);
        result.error = translate("The path is not inside a known repository.");
        deliverTagList(result);
        return id;
    }
    job.key = key;
    job.root = repo->repository.root;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    tagLists.insert(id, job);
    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, id](const SuGitCommand::Result& commandResult)
    {
        handleTagListFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = RepositoryQueryTimeoutMs;
    commandRequest.arguments = { QStringLiteral("for-each-ref"), QStringLiteral("refs/tags"),
                                 QStringLiteral("--format=%(refname:short)%1f%(objectname)%1f%(objecttype)") };
    if (!command->start(commandRequest))
    {
        tagLists.remove(id);
        command->deleteLater();
        SuVcsTagListResult result;
        result.id = id;
        result.root = job.root;
        result.error = translate("The Git tag list command could not be started.");
        deliverTagList(result);
    }
    return id;
}

void SuVcsServiceImplPrivate::handleTagListFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = tagLists.find(id);
    if (it == tagLists.end())
    {
        return;
    }
    const TagListJob job = *it;
    tagLists.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsTagListResult result;
    result.id = job.id;
    result.root = job.root;
    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        result.error = QString::fromUtf8(commandResult.standardError).trimmed();
        if (result.error.isEmpty())
        {
            result.error = translate("Git could not list the tags.");
        }
    }
    else
    {
        result.success = true;
        result.tags = parseTagList(commandResult.standardOutput);
    }
    deliverTagList(result);
}

void SuVcsServiceImplPrivate::deliverTagList(SuVcsTagListResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->tagListReady(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startTagDelete(const SuVcsTagDeleteRequest& request)
{
    const quint64 id = ++requestCounter;

    TagDeleteJob job;
    job.id = id;
    job.name = request.name.trimmed();

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        SuVcsTagDeleteResult result;
        result.id = id;
        result.root = QDir::cleanPath(request.root);
        result.name = job.name;
        result.error = translate("The path is not inside a known repository.");
        deliverTagDelete(result);
        return id;
    }
    job.key = key;
    job.root = repo->repository.root;

    SuVcsTagDeleteResult result;
    result.id = id;
    result.root = job.root;
    result.name = job.name;
    if (job.name.isEmpty() || job.name.startsWith(QLatin1Char { '-' }))
    {
        result.error = translate("The tag name is not valid: %1").arg(job.name);
        deliverTagDelete(result);
        return id;
    }

    auto* command = new SuGitCommand { owner };
    job.command = command;
    tagDeletes.insert(id, job);
    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, id](const SuGitCommand::Result& commandResult)
    {
        handleTagDeleteFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = OperationTimeoutMs;
    commandRequest.arguments = { QStringLiteral("tag"), QStringLiteral("-d"), job.name };
    if (!command->start(commandRequest))
    {
        tagDeletes.remove(id);
        command->deleteLater();
        SuVcsTagDeleteResult failed;
        failed.id = id;
        failed.root = job.root;
        failed.name = job.name;
        failed.error = translate("The Git tag delete command could not be started.");
        deliverTagDelete(failed);
    }
    return id;
}

void SuVcsServiceImplPrivate::handleTagDeleteFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = tagDeletes.find(id);
    if (it == tagDeletes.end())
    {
        return;
    }
    const TagDeleteJob job = *it;
    tagDeletes.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsTagDeleteResult result;
    result.id = job.id;
    result.root = job.root;
    result.name = job.name;
    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        result.error = QString::fromUtf8(commandResult.standardError).trimmed();
        if (result.error.isEmpty())
        {
            result.error = translate("Git could not delete the tag.");
        }
    }
    else
    {
        result.success = true;
    }
    deliverTagDelete(result);
}

void SuVcsServiceImplPrivate::deliverTagDelete(SuVcsTagDeleteResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->tagDeleteFinished(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startTagPush(const SuVcsTagPushRequest& request)
{
    const quint64 id = ++requestCounter;

    TagPushJob job;
    job.id = id;
    job.name = request.name.trimmed();

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        SuVcsTagPushResult result;
        result.id = id;
        result.root = QDir::cleanPath(request.root);
        result.name = job.name;
        result.error = translate("The path is not inside a known repository.");
        deliverTagPush(result);
        return id;
    }
    job.key = key;
    job.root = repo->repository.root;

    SuVcsTagPushResult result;
    result.id = id;
    result.root = job.root;
    result.name = job.name;
    if (job.name.isEmpty() || job.name.startsWith(QLatin1Char { '-' }))
    {
        result.error = translate("The tag name is not valid: %1").arg(job.name);
        deliverTagPush(result);
        return id;
    }

    auto* command = new SuGitCommand { owner };
    job.command = command;
    tagPushes.insert(id, job);
    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, id](const SuGitCommand::Result& commandResult)
    {
        handleTagPushFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = RemoteTimeoutMs;
    commandRequest.arguments = { QStringLiteral("push"), QStringLiteral("origin"),
                                 QStringLiteral("refs/tags/") + job.name };
    if (!command->start(commandRequest))
    {
        tagPushes.remove(id);
        command->deleteLater();
        result.error = translate("The Git tag push command could not be started.");
        deliverTagPush(result);
    }
    return id;
}

void SuVcsServiceImplPrivate::handleTagPushFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = tagPushes.find(id);
    if (it == tagPushes.end())
    {
        return;
    }
    const TagPushJob job = *it;
    tagPushes.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsTagPushResult result;
    result.id = job.id;
    result.root = job.root;
    result.name = job.name;
    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        result.error = QString::fromUtf8(commandResult.standardError).trimmed();
        if (result.error.isEmpty())
        {
            result.error = commandResult.error;
        }
        if (result.error.isEmpty())
        {
            result.error = translate("Git could not push the tag.");
        }
        if (looksLikeAuthFailure(result.error))
        {
            result.error += QLatin1Char { '\n' } +
                            translate("Authentication needs a credential helper or an SSH agent; "
                                      "run the command in a terminal if the IDE cannot prompt.");
        }
    }
    else
    {
        result.success = true;
        result.output = commandOutput(commandResult);
    }
    deliverTagPush(result);
}

void SuVcsServiceImplPrivate::deliverTagPush(SuVcsTagPushResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->tagPushFinished(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startTagFetch(const SuVcsTagFetchRequest& request)
{
    const quint64 id = ++requestCounter;

    TagFetchJob job;
    job.id = id;

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        SuVcsTagFetchResult result;
        result.id = id;
        result.root = QDir::cleanPath(request.root);
        result.error = translate("The path is not inside a known repository.");
        deliverTagFetch(result);
        return id;
    }
    job.key = key;
    job.root = repo->repository.root;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    tagFetches.insert(id, job);
    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, id](const SuGitCommand::Result& commandResult)
    {
        handleTagFetchFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = RemoteTimeoutMs;
    commandRequest.arguments = { QStringLiteral("fetch"), QStringLiteral("--tags"), QStringLiteral("--prune") };
    if (!command->start(commandRequest))
    {
        tagFetches.remove(id);
        command->deleteLater();
        SuVcsTagFetchResult result;
        result.id = id;
        result.root = job.root;
        result.error = translate("The Git tag fetch command could not be started.");
        deliverTagFetch(result);
    }
    return id;
}

void SuVcsServiceImplPrivate::handleTagFetchFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = tagFetches.find(id);
    if (it == tagFetches.end())
    {
        return;
    }
    const TagFetchJob job = *it;
    tagFetches.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsTagFetchResult result;
    result.id = job.id;
    result.root = job.root;
    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        result.error = QString::fromUtf8(commandResult.standardError).trimmed();
        if (result.error.isEmpty())
        {
            result.error = commandResult.error;
        }
        if (result.error.isEmpty())
        {
            result.error = translate("Git could not fetch tags.");
        }
        if (looksLikeAuthFailure(result.error))
        {
            result.error += QLatin1Char { '\n' } +
                            translate("Authentication needs a credential helper or an SSH agent; "
                                      "run the command in a terminal if the IDE cannot prompt.");
        }
    }
    else
    {
        result.success = true;
        result.output = commandOutput(commandResult);
    }
    deliverTagFetch(result);
}

void SuVcsServiceImplPrivate::deliverTagFetch(SuVcsTagFetchResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->tagFetchFinished(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startCreateTag(const SuVcsTagRequest& request)
{
    const quint64 id = ++requestCounter;

    SuVcsTagResult result;
    result.id = id;
    result.root = QDir::cleanPath(request.root);
    result.name = request.name.trimmed();
    result.commitId = request.commitId.trimmed();

    const auto fail = [this, &result](const QString& error)
    {
        result.error = error;
        deliverTag(result);
        return result.id;
    };

    const QString key = canonicalKey(result.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }
    result.root = repo->repository.root;
    if (result.name.isEmpty())
    {
        return fail(translate("The tag name is empty."));
    }
    for (const QChar character : std::as_const(result.name))
    {
        if (character.isSpace() || character.isNull())
        {
            return fail(translate("The tag name is not valid: %1").arg(result.name));
        }
    }
    if (result.name.startsWith(QLatin1Char { '-' }))
    {
        return fail(translate("The tag name is not valid: %1").arg(result.name));
    }
    if (result.commitId.startsWith(QLatin1Char { '-' }))
    {
        return fail(translate("The commit id is not valid: %1").arg(result.commitId));
    }

    TagJob job;
    job.id = id;
    job.key = key;
    job.root = result.root;
    job.name = result.name;
    job.commitId = result.commitId;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    tags.insert(id, job);
    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, id](const SuGitCommand::Result& commandResult)
    {
        handleTagFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = OperationTimeoutMs;
    commandRequest.arguments = { QStringLiteral("tag"), job.name };
    if (!job.commitId.isEmpty())
    {
        commandRequest.arguments.append(job.commitId);
    }

    if (!command->start(commandRequest))
    {
        tags.remove(id);
        command->deleteLater();
        return fail(translate("The Git tag command could not be started."));
    }
    return id;
}

void SuVcsServiceImplPrivate::handleTagFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = tags.find(id);
    if (it == tags.end())
    {
        return;
    }
    const TagJob job = *it;
    tags.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsTagResult result;
    result.id = job.id;
    result.root = job.root;
    result.name = job.name;
    result.commitId = job.commitId;
    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        if (commandResult.timedOut)
        {
            result.error = translate("The Git tag command timed out.");
        }
        else
        {
            result.error = QString::fromUtf8(commandResult.standardError).trimmed();
            if (result.error.isEmpty())
            {
                result.error = commandResult.error;
            }
            if (result.error.isEmpty())
            {
                result.error = translate("Git could not create the tag.");
            }
        }
    }
    else
    {
        result.success = true;
    }
    deliverTag(result);
}

void SuVcsServiceImplPrivate::deliverTag(SuVcsTagResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->tagFinished(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startIntegration(const SuVcsIntegrationRequest& request)
{
    const quint64 id = ++requestCounter;

    RepositoryJob job;
    job.id = id;
    job.kind = RepositoryJob::Kind::Integration;
    job.integration = request.kind;
    job.revision = request.revision.trimmed();

    const auto fail = [this, &job](const QString& error)
    {
        deliverRepositoryFailure(job, error);
        return job.id;
    };

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        job.root = QDir::cleanPath(request.root);
        return fail(translate("The path is not inside a known repository."));
    }
    job.key = key;
    job.root = repo->repository.root;

    if (job.revision.isEmpty())
    {
        return fail(translate("No branch or commit was selected."));
    }
    if (job.revision.startsWith(QLatin1Char { '-' }))
    {
        return fail(translate("The revision is not valid: %1").arg(job.revision));
    }

    QMap<QString, QString> environment;
    environment.insert(QStringLiteral("GIT_EDITOR"), QStringLiteral("true"));
    QStringList arguments;
    if (request.kind == SuVcsIntegrationKind::Merge)
    {
        // Never open an editor for the merge message; the user can amend the commit later.
        environment.insert(QStringLiteral("GIT_MERGE_AUTOEDIT"), QStringLiteral("no"));
        arguments = { QStringLiteral("merge"), QStringLiteral("--no-edit"), job.revision };
    }
    else
    {
        arguments = { QStringLiteral("rebase"), job.revision };
    }
    return startRepositoryCommand(job, arguments, IntegrationTimeoutMs, environment);
}

quint64 SuVcsServiceImplPrivate::startMultiStep(const SuVcsMultiStepRequest& request)
{
    const quint64 id = ++requestCounter;

    RepositoryJob job;
    job.id = id;
    job.kind = RepositoryJob::Kind::MultiStep;
    job.multiStep = request;
    job.multiStep.operation = request.operation;

    const auto fail = [this, &job](const QString& error)
    {
        deliverRepositoryFailure(job, error);
        return job.id;
    };

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        job.root = QDir::cleanPath(request.root);
        return fail(translate("The path is not inside a known repository."));
    }
    job.key = key;
    job.root = repo->repository.root;

    const SuVcsOperation current = operationFor(repo->repository.metadataDir);
    if (current == SuVcsOperation::None)
    {
        return fail(translate("There is no operation in progress in this repository."));
    }
    if (current != request.operation)
    {
        return fail(translate("The operation in progress is not the requested one."));
    }
    if (current == SuVcsOperation::Bisect)
    {
        return fail(translate("A bisect cannot be continued from the History view."));
    }
    if (current == SuVcsOperation::Merge && request.action != SuVcsMultiStepAction::Abort)
    {
        return fail(translate("A merge is finished by committing the resolved changes."));
    }

    QStringList arguments;
    switch (current)
    {
    case SuVcsOperation::Merge:
        arguments = { QStringLiteral("merge"), QStringLiteral("--abort") };
        break;
    case SuVcsOperation::Rebase:
    case SuVcsOperation::CherryPick:
    case SuVcsOperation::Revert:
    {
        const QString command = current == SuVcsOperation::Rebase ? QStringLiteral("rebase") :
                                current == SuVcsOperation::CherryPick ? QStringLiteral("cherry-pick") :
                                                                       QStringLiteral("revert");
        const QString action = request.action == SuVcsMultiStepAction::Continue ? QStringLiteral("--continue") :
                               request.action == SuVcsMultiStepAction::Skip     ? QStringLiteral("--skip") :
                                                                                 QStringLiteral("--abort");
        arguments = { command, action };
        break;
    }
    case SuVcsOperation::None:
    case SuVcsOperation::Bisect:
        break;
    }

    QMap<QString, QString> environment;
    environment.insert(QStringLiteral("GIT_EDITOR"), QStringLiteral("true"));
    environment.insert(QStringLiteral("GIT_MERGE_AUTOEDIT"), QStringLiteral("no"));
    return startRepositoryCommand(job, arguments, IntegrationTimeoutMs, environment);
}

quint64 SuVcsServiceImplPrivate::startStash(const SuVcsStashRequest& request)
{
    const quint64 id = ++requestCounter;

    RepositoryJob job;
    job.id = id;
    job.kind = RepositoryJob::Kind::Stash;
    job.stash = request;
    job.stash.index = qMax(0, request.index);

    const auto fail = [this, &job](const QString& error)
    {
        deliverRepositoryFailure(job, error);
        return job.id;
    };

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        job.root = QDir::cleanPath(request.root);
        return fail(translate("The path is not inside a known repository."));
    }
    job.key = key;
    job.root = repo->repository.root;

    const QString entry = QStringLiteral("stash@{%1}").arg(job.stash.index);
    QStringList arguments;
    switch (request.action)
    {
    case SuVcsStashAction::Push:
    {
        arguments = { QStringLiteral("stash"), QStringLiteral("push") };
        if (request.includeUntracked)
        {
            arguments.append(QStringLiteral("--include-untracked"));
        }
        if (!request.message.trimmed().isEmpty())
        {
            arguments.append(QStringLiteral("-m"));
            arguments.append(request.message.trimmed());
        }
        if (!request.paths.isEmpty())
        {
            QStringList pathspecs;
            for (const QString& path : request.paths)
            {
                const QString absolute = QDir::cleanPath(path);
                const QString relative = QDir { job.root }.relativeFilePath(absolute);
                if (relative.isEmpty() || relative == QStringLiteral("..") ||
                    relative.startsWith(QStringLiteral("../")) || QDir::isAbsolutePath(relative))
                {
                    return fail(translate("A selected path is outside the repository: %1").arg(path));
                }
                pathspecs.append(relative);
            }
            arguments.append(QStringLiteral("--"));
            arguments.append(pathspecs);
        }
        break;
    }
    case SuVcsStashAction::Pop:
        arguments = { QStringLiteral("stash"), QStringLiteral("pop"), entry };
        break;
    case SuVcsStashAction::Apply:
        arguments = { QStringLiteral("stash"), QStringLiteral("apply"), entry };
        break;
    case SuVcsStashAction::Drop:
        arguments = { QStringLiteral("stash"), QStringLiteral("drop"), entry };
        break;
    }
    return startRepositoryCommand(job, arguments, StashTimeoutMs);
}

quint64 SuVcsServiceImplPrivate::startStashFiles(const SuVcsStashFilesRequest& request)
{
    const quint64 id = ++requestCounter;

    StashFilesJob job;
    job.id = id;
    job.index = request.index;

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        SuVcsStashFilesResult result;
        result.id = id;
        result.root = QDir::cleanPath(request.root);
        result.index = job.index;
        result.error = translate("The path is not inside a known repository.");
        deliverStashFiles(result);
        return id;
    }
    job.key = key;
    job.root = repo->repository.root;

    if (job.index < 0)
    {
        SuVcsStashFilesResult result;
        result.id = id;
        result.root = job.root;
        result.index = job.index;
        result.error = translate("The stash index is not valid.");
        deliverStashFiles(result);
        return id;
    }

    auto* command = new SuGitCommand { owner };
    job.command = command;
    stashFiles.insert(id, job);
    QObject::connect(command, &SuGitCommand::finished, owner,
                     [this, id](const SuGitCommand::Result& commandResult)
    {
        handleStashFilesFinished(id, commandResult);
    });

    const QString entry = QStringLiteral("stash@{%1}").arg(job.index);
    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = RepositoryQueryTimeoutMs;
    // `stash show` understands the third parent for untracked files; a plain diff of the stash
    // commit against its first parent would miss them.
    commandRequest.arguments = { QStringLiteral("stash"), QStringLiteral("show"),
                                 QStringLiteral("--include-untracked"), QStringLiteral("--name-status"),
                                 QStringLiteral("-z"), QStringLiteral("-M"), entry };
    if (!command->start(commandRequest))
    {
        stashFiles.remove(id);
        command->deleteLater();
        SuVcsStashFilesResult failed;
        failed.id = id;
        failed.root = job.root;
        failed.index = job.index;
        failed.error = translate("The Git stash files command could not be started.");
        deliverStashFiles(failed);
    }
    return id;
}

void SuVcsServiceImplPrivate::handleStashFilesFinished(quint64 id,
                                                       const SuGitCommand::Result& commandResult)
{
    auto it = stashFiles.find(id);
    if (it == stashFiles.end())
    {
        return;
    }
    const StashFilesJob job = *it;
    stashFiles.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    SuVcsStashFilesResult result;
    result.id = job.id;
    result.root = job.root;
    result.index = job.index;
    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        result.error = QString::fromUtf8(commandResult.standardError).trimmed();
        if (result.error.isEmpty())
        {
            result.error = translate("Git could not read the stash's files.");
        }
    }
    else
    {
        result.success = true;
        result.files = parseCommitFileList(commandResult.standardOutput);
    }
    deliverStashFiles(result);
}

void SuVcsServiceImplPrivate::deliverStashFiles(SuVcsStashFilesResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->stashFilesReady(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startStashList(const SuVcsStashListRequest& request)
{
    const quint64 id = ++requestCounter;

    RepositoryJob job;
    job.id = id;
    job.kind = RepositoryJob::Kind::StashList;

    const QString key = canonicalKey(QDir::cleanPath(request.root));
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        job.root = QDir::cleanPath(request.root);
        deliverRepositoryFailure(job, translate("The path is not inside a known repository."));
        return id;
    }
    job.key = key;
    job.root = repo->repository.root;

    return startRepositoryCommand(job,
                                  { QStringLiteral("stash"), QStringLiteral("list"),
                                    QStringLiteral("--format=%gd%x1f%H%x1f%gs%x1f%cI%x00") },
                                  RepositoryQueryTimeoutMs);
}

void SuVcsServiceImplPrivate::handleRepositoryFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = repositoryJobs.find(id);
    if (it == repositoryJobs.end())
    {
        return;
    }

    const RepositoryJob job = *it;
    repositoryJobs.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    if (stopping || !started)
    {
        return;
    }

    const bool failed = commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0;
    const auto errorFor = [&commandResult](const QString& fallback)
    {
        if (commandResult.timedOut)
        {
            return translate("The Git command timed out.");
        }
        const QString stderrText = QString::fromUtf8(commandResult.standardError).trimmed();
        if (!stderrText.isEmpty())
        {
            return stderrText;
        }
        if (!commandResult.error.isEmpty())
        {
            return commandResult.error;
        }
        return fallback;
    };

    if (failed && commandResult.canceled)
    {
        deliverRepositoryFailure(job, {}, true);
        return;
    }

    const auto repositoryOperation = [this, &job]()
    {
        const auto repo = repositories.constFind(job.key);
        return repo == repositories.constEnd() ? SuVcsOperation::None :
                                                 operationFor(repo->repository.metadataDir);
    };

    switch (job.kind)
    {
    case RepositoryJob::Kind::Remote:
    {
        SuVcsRemoteResult result;
        result.id = job.id;
        result.root = job.root;
        result.operation = job.remote;
        if (failed)
        {
            result.error = errorFor(translate("Git could not reach the remote."));
            if (looksLikeAuthFailure(result.error))
            {
                result.error += QLatin1Char { '\n' } +
                                translate("Authentication needs a credential helper or an SSH agent; "
                                          "run the command in a terminal if the IDE cannot prompt.");
            }
        }
        else
        {
            result.success = true;
            result.output = commandOutput(commandResult);
            markRepositoryDirty(job.key);
        }
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->remoteFinished(result);
        }, Qt::QueuedConnection);
        break;
    }
    case RepositoryJob::Kind::Branches:
    {
        SuVcsBranchListResult result;
        result.id = job.id;
        result.root = job.root;
        if (failed)
        {
            result.error = errorFor(translate("Git could not list the branches."));
        }
        else
        {
            result.success = true;
            result.branches = parseBranchList(commandResult.standardOutput);
        }
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->branchesReady(result);
        }, Qt::QueuedConnection);
        break;
    }
    case RepositoryJob::Kind::Integration:
    {
        SuVcsIntegrationResult result;
        result.id = job.id;
        result.root = job.root;
        result.revision = job.revision;
        result.kind = job.integration;
        if (!failed)
        {
            result.success = true;
            result.output = commandOutput(commandResult);
            markRepositoryDirty(job.key);
        }
        else
        {
            // A conflict stops Git mid-operation but is not an error: the repository now has
            // the matching operation state and the changes panel lists the conflicted paths.
            const SuVcsOperation current = repositoryOperation();
            const SuVcsOperation expected = job.integration == SuVcsIntegrationKind::Merge ?
                                                SuVcsOperation::Merge :
                                                SuVcsOperation::Rebase;
            if (current == expected)
            {
                result.success = true;
                result.conflicts = true;
                result.output = commandOutput(commandResult);
                markRepositoryDirty(job.key);
            }
            else
            {
                result.error = errorFor(translate("Git could not start the integration."));
            }
        }
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->integrationFinished(result);
        }, Qt::QueuedConnection);
        break;
    }
    case RepositoryJob::Kind::MultiStep:
    {
        SuVcsMultiStepResult result;
        result.id = job.id;
        result.root = job.root;
        result.operation = job.multiStep.operation;
        result.action = job.multiStep.action;
        if (!failed)
        {
            result.success = true;
            result.output = commandOutput(commandResult);
            markRepositoryDirty(job.key);
        }
        else
        {
            const bool stillRunning = repositoryOperation() == job.multiStep.operation;
            const bool retryable = job.multiStep.action != SuVcsMultiStepAction::Abort;
            if (stillRunning && retryable)
            {
                result.success = true;
                result.conflicts = true;
                result.output = commandOutput(commandResult);
                markRepositoryDirty(job.key);
            }
            else
            {
                result.error = errorFor(translate("Git could not complete the operation."));
            }
        }
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->multiStepFinished(result);
        }, Qt::QueuedConnection);
        break;
    }
    case RepositoryJob::Kind::Stash:
    {
        SuVcsStashResult result;
        result.id = job.id;
        result.root = job.root;
        result.action = job.stash.action;
        result.index = job.stash.index;
        if (failed)
        {
            result.error = errorFor(translate("Git could not update the stash."));
        }
        else
        {
            result.success = true;
            result.output = commandOutput(commandResult);
            markRepositoryDirty(job.key);
        }
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->stashFinished(result);
        }, Qt::QueuedConnection);
        break;
    }
    case RepositoryJob::Kind::StashList:
    {
        SuVcsStashListResult result;
        result.id = job.id;
        result.root = job.root;
        if (failed)
        {
            result.error = errorFor(translate("Git could not list the stashes."));
        }
        else
        {
            result.success = true;
            result.entries = parseStashList(commandResult.standardOutput);
        }
        QMetaObject::invokeMethod(owner, [this, result]()
        {
            emit owner->stashListReady(result);
        }, Qt::QueuedConnection);
        break;
    }
    }
}

quint64 SuVcsServiceImplPrivate::startApplyHunk(const SuVcsHunkRequest& request)
{
    const quint64 id = ++requestCounter;

    SuVcsHunkResult result;
    result.id = id;
    result.root = QDir::cleanPath(request.root);
    result.path = QDir::cleanPath(request.path);
    result.operation = request.operation;

    const auto fail = [this, &result](const QString& error)
    {
        result.error = error;
        deliverHunk(result);
        return result.id;
    };

    const QString key = canonicalKey(result.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }
    if (result.path.isEmpty() || request.patch.isEmpty())
    {
        return fail(translate("The hunk has no patch."));
    }
    if (relativeInside(repo->repository.root, result.path).isEmpty())
    {
        return fail(translate("The path is not inside the repository: %1").arg(request.path));
    }
    if (request.patch.size() > 8 * 1024 * 1024)
    {
        return fail(translate("The hunk patch is too large."));
    }
    result.root = repo->repository.root;

    QTemporaryFile file { QDir::tempPath() + QStringLiteral("/gusu-hunk-XXXXXX.patch") };
    file.setAutoRemove(false);
    if (!file.open() || file.write(request.patch) != request.patch.size())
    {
        return fail(translate("The hunk patch could not be written."));
    }
    const QString patchFile = file.fileName();
    file.close();

    HunkJob job;
    job.id = id;
    job.key = key;
    job.root = result.root;
    job.path = result.path;
    job.patchFile = patchFile;
    job.operation = request.operation;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    hunks.insert(id, job);

    QObject::connect(command, &SuGitCommand::finished, owner, [this, id](const SuGitCommand::Result& commandResult)
    {
        handleHunkFinished(id, commandResult);
    });

    SuGitCommand::Request commandRequest;
    commandRequest.executable = gitExecutable;
    commandRequest.workingDirectory = job.root;
    commandRequest.timeoutMs = OperationTimeoutMs;
    commandRequest.maxOutputBytes = 1024 * 1024;
    commandRequest.arguments = { QStringLiteral("apply"), QStringLiteral("--cached") };
    if (request.operation == SuVcsHunkOperation::Unstage)
    {
        commandRequest.arguments.append(QStringLiteral("--reverse"));
    }
    // The view's hunk may be the whole file (a one-line file has no context lines), so accept
    // zero-context patches; the header lines come from the current index, not from a guess.
    commandRequest.arguments.append(QStringLiteral("--unidiff-zero"));
    commandRequest.arguments.append(QStringLiteral("--whitespace=nowarn"));
    commandRequest.arguments.append(patchFile);

    if (!command->start(commandRequest))
    {
        hunks.remove(id);
        command->deleteLater();
        QFile::remove(patchFile);
        return fail(translate("The Git apply command could not be started."));
    }
    return id;
}

void SuVcsServiceImplPrivate::handleHunkFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = hunks.find(id);
    if (it == hunks.end())
    {
        return;
    }

    const HunkJob job = *it;
    hunks.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }
    QFile::remove(job.patchFile);
    if (stopping || !started)
    {
        return;
    }

    SuVcsHunkResult result;
    result.id = job.id;
    result.root = job.root;
    result.path = job.path;
    result.operation = job.operation;

    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        result.canceled = commandResult.canceled;
        if (commandResult.timedOut)
        {
            result.error = translate("The Git apply command timed out.");
        }
        else
        {
            result.error = QString::fromUtf8(commandResult.standardError).trimmed();
            if (result.error.isEmpty())
            {
                result.error = commandResult.error;
            }
            if (result.error.isEmpty())
            {
                result.error = job.operation == SuVcsHunkOperation::Stage ?
                                   translate("Git could not stage the hunk.") :
                                   translate("Git could not unstage the hunk.");
            }
        }
    }
    else
    {
        result.success = true;
        auto repo = repositories.find(job.key);
        if (repo != repositories.end())
        {
            repo->dirty = true;
            scheduleRefresh(RefreshDebounceMs);
        }
    }

    deliverHunk(result);
}

void SuVcsServiceImplPrivate::deliverHunk(SuVcsHunkResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->hunkFinished(result);
    }, Qt::QueuedConnection);
}

quint64 SuVcsServiceImplPrivate::startResolve(const QString& root,
                                              const QStringList& absolutePaths,
                                              SuVcsConflictResolution resolution)
{
    const quint64 id = ++requestCounter;

    SuVcsResolutionResult result;
    result.id = id;
    result.root = QDir::cleanPath(root);
    result.resolution = resolution;

    const auto fail = [this, &result](const QString& error)
    {
        result.error = error;
        deliverResolution(result);
        return result.id;
    };

    const QString key = canonicalKey(result.root);
    const auto repo = repositories.constFind(key);
    if (repo == repositories.constEnd())
    {
        return fail(translate("The path is not inside a known repository."));
    }
    if (absolutePaths.isEmpty())
    {
        return fail(translate("No files were selected."));
    }
    if (resolution != SuVcsConflictResolution::MarkResolved && absolutePaths.size() != 1)
    {
        return fail(translate("Only one conflicted file can be resolved to a side at a time."));
    }

    QStringList relatives;
    for (const QString& path : absolutePaths)
    {
        const QString cleaned = cleanAbsolutePath(path);
        const QString relative = relativeInside(repo->repository.root, cleaned);
        if (relative.isEmpty())
        {
            return fail(translate("The path is not inside the repository: %1").arg(path));
        }
        if (!result.paths.contains(cleaned))
        {
            result.paths.append(cleaned);
        }
        if (!relatives.contains(relative))
        {
            relatives.append(relative);
        }
    }
    result.root = repo->repository.root;

    ResolveJob job;
    job.id = id;
    job.key = key;
    job.root = result.root;
    job.paths = result.paths;
    job.relatives = relatives;
    job.resolution = resolution;
    resolutions.insert(id, job);
    startResolveStep(id);
    return id;
}

void SuVcsServiceImplPrivate::startResolveStep(quint64 id)
{
    auto it = resolutions.find(id);
    if (it == resolutions.end())
    {
        return;
    }
    ResolveJob& job = *it;

    auto* command = new SuGitCommand { owner };
    job.command = command;
    QObject::connect(command, &SuGitCommand::finished, owner, [this, id](const SuGitCommand::Result& result)
    {
        handleResolveFinished(id, result);
    });

    SuGitCommand::Request request;
    request.executable = gitExecutable;
    request.workingDirectory = job.root;
    request.timeoutMs = OperationTimeoutMs;
    request.maxOutputBytes = 1024 * 1024;

    switch (job.step)
    {
    case ResolveJob::Step::Inspect:
        request.arguments = { QStringLiteral("ls-files"), QStringLiteral("-u"), QStringLiteral("-z"),
                              QStringLiteral("--") };
        request.arguments += job.relatives;
        break;
    case ResolveJob::Step::Checkout:
        request.arguments = {
            QStringLiteral("checkout"),
            job.resolution == SuVcsConflictResolution::Ours ? QStringLiteral("--ours") : QStringLiteral("--theirs"),
            QStringLiteral("--"),
            job.relatives.first(),
        };
        break;
    case ResolveJob::Step::Add:
        request.arguments = { QStringLiteral("add"), QStringLiteral("-A"), QStringLiteral("--") };
        request.arguments += job.relatives;
        break;
    case ResolveJob::Step::Remove:
        request.arguments = { QStringLiteral("rm"), QStringLiteral("-q"), QStringLiteral("-f"), QStringLiteral("--"),
                              job.relatives.first() };
        break;
    }

    if (!command->start(request))
    {
        // finishResolve() erases the job, so nothing may touch `job` after this point.
        finishResolve(id, false, translate("The Git command could not be started."));
    }
}

void SuVcsServiceImplPrivate::handleResolveFinished(quint64 id, const SuGitCommand::Result& commandResult)
{
    auto it = resolutions.find(id);
    if (it == resolutions.end())
    {
        return;
    }

    ResolveJob& job = *it;
    if (job.command)
    {
        job.command->deleteLater();
        job.command = nullptr;
    }
    if (stopping || !started)
    {
        resolutions.erase(it);
        return;
    }

    if (commandResult.status != SuProcessRunner::Status::Normal || commandResult.exitCode != 0)
    {
        if (commandResult.canceled)
        {
            resolutions.erase(it);
            return;
        }
        QString error;
        if (commandResult.timedOut)
        {
            error = translate("The Git command timed out.");
        }
        else
        {
            error = QString::fromUtf8(commandResult.standardError).trimmed();
            if (error.isEmpty())
            {
                error = commandResult.error;
            }
            if (error.isEmpty())
            {
                error = translate("Git could not resolve the conflict.");
            }
        }
        finishResolve(id, false, error);
        return;
    }

    if (job.step == ResolveJob::Step::Inspect)
    {
        const QHash<QString, QSet<int>> stages = parseUnmergedStages(commandResult.standardOutput);
        for (const QString& relative : job.relatives)
        {
            if (!stages.contains(relative))
            {
                finishResolve(id, false, translate("The path has no unresolved conflict: %1").arg(relative));
                return;
            }
        }
        if (job.resolution == SuVcsConflictResolution::MarkResolved)
        {
            job.step = ResolveJob::Step::Add;
        }
        else
        {
            const int stage = job.resolution == SuVcsConflictResolution::Ours ? 2 : 3;
            // A side that does not exist is the resolution: delete the file.
            const bool hasSide = stages.value(job.relatives.first()).contains(stage);
            job.step = hasSide ? ResolveJob::Step::Checkout : ResolveJob::Step::Remove;
        }
        startResolveStep(id);
        return;
    }

    if (job.step == ResolveJob::Step::Checkout)
    {
        job.step = ResolveJob::Step::Add;
        startResolveStep(id);
        return;
    }

    // Add or Remove: the index now holds the chosen content, so the conflict is settled.
    finishResolve(id, true, {});
}

void SuVcsServiceImplPrivate::finishResolve(quint64 id, bool success, const QString& error, bool canceled)
{
    auto it = resolutions.find(id);
    if (it == resolutions.end())
    {
        return;
    }

    const ResolveJob job = *it;
    resolutions.erase(it);
    if (job.command)
    {
        job.command->deleteLater();
    }

    SuVcsResolutionResult result;
    result.id = job.id;
    result.root = job.root;
    result.paths = job.paths;
    result.resolution = job.resolution;
    result.success = success;
    result.error = error;
    result.canceled = canceled;

    if (success)
    {
        auto repo = repositories.find(job.key);
        if (repo != repositories.end())
        {
            repo->dirty = true;
            scheduleRefresh(RefreshDebounceMs);
        }
    }

    deliverResolution(result);
}

void SuVcsServiceImplPrivate::deliverResolution(SuVcsResolutionResult result)
{
    QMetaObject::invokeMethod(owner, [this, result]()
    {
        emit owner->resolutionFinished(result);
    }, Qt::QueuedConnection);
}

void SuVcsServiceImplPrivate::cancelAdditionalRequests()
{
    for (auto it = reads.begin(); it != reads.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    reads.clear();

    for (auto it = operations.begin(); it != operations.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    operations.clear();

    for (auto it = commits.begin(); it != commits.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    commits.clear();

    for (auto it = resolutions.begin(); it != resolutions.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    resolutions.clear();

    for (auto it = hunks.begin(); it != hunks.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
        QFile::remove(it->patchFile);
    }
    hunks.clear();

    for (auto it = logs.begin(); it != logs.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    logs.clear();

    for (auto it = commitFiles.begin(); it != commitFiles.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    commitFiles.clear();

    for (auto it = blames.begin(); it != blames.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    blames.clear();

    for (auto it = repositoryJobs.begin(); it != repositoryJobs.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    repositoryJobs.clear();

    for (auto it = branchSwitches.begin(); it != branchSwitches.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    branchSwitches.clear();

    for (auto it = picks.begin(); it != picks.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    picks.clear();

    for (auto it = tags.begin(); it != tags.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    tags.clear();

    for (auto it = tagLists.begin(); it != tagLists.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    tagLists.clear();

    for (auto it = stashFiles.begin(); it != stashFiles.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    stashFiles.clear();

    for (auto it = tagDeletes.begin(); it != tagDeletes.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    tagDeletes.clear();

    for (auto it = tagPushes.begin(); it != tagPushes.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    tagPushes.clear();

    for (auto it = tagFetches.begin(); it != tagFetches.end(); ++it)
    {
        if (it->command)
        {
            QObject::disconnect(it->command, nullptr, owner, nullptr);
            delete it->command;
        }
    }
    tagFetches.clear();
}

void SuVcsServiceImplPrivate::setStatus(const QString& key, SuVcsRepositoryStatus status)
{
    auto it = repositories.find(key);
    if (it == repositories.end())
    {
        return;
    }

    RepoState& state = *it;
    const bool changed = !state.hasStatus || !sameStatus(state.status, status);
    state.hasStatus = true;
    if (changed)
    {
        status.revision = ++revisionCounter;
        state.status = status;
        emit owner->repositoryStatusChanged(status);
    }
    else
    {
        status.revision = state.status.revision;
        state.status = status;
    }
}

bool SuVcsServiceImplPrivate::sameStatus(const SuVcsRepositoryStatus& left, const SuVcsRepositoryStatus& right) const
{
    if (left.branch != right.branch || left.head != right.head || left.upstream != right.upstream ||
        left.detached != right.detached || left.unborn != right.unborn || left.ahead != right.ahead ||
        left.behind != right.behind || left.operation != right.operation || left.error != right.error ||
        left.truncated != right.truncated || left.files.size() != right.files.size())
    {
        return false;
    }

    for (qsizetype index = 0; index < left.files.size(); ++index)
    {
        const SuVcsFileStatus& a = left.files.at(index);
        const SuVcsFileStatus& b = right.files.at(index);
        if (a.path != b.path || a.originalPath != b.originalPath || a.staged != b.staged || a.unstaged != b.unstaged ||
            a.conflict != b.conflict || a.submodule != b.submodule || a.directory != b.directory)
        {
            return false;
        }
    }
    return true;
}

QString SuVcsServiceImplPrivate::errorText(const SuGitCommand::Result& result) const
{
    if (result.timedOut)
    {
        return QStringLiteral("git status timed out.");
    }
    const QString stderrText = QString::fromUtf8(result.standardError).trimmed();
    if (!stderrText.isEmpty())
    {
        return stderrText;
    }
    if (!result.error.isEmpty())
    {
        return result.error;
    }
    if (result.status == SuProcessRunner::Status::FailedToStart)
    {
        return QStringLiteral("Git could not be started.");
    }
    return QStringLiteral("git status failed.");
}

SuVcsOperation SuVcsServiceImplPrivate::operationFor(const QString& metadataDir) const
{
    if (metadataDir.isEmpty())
    {
        return SuVcsOperation::None;
    }

    const QDir dir { metadataDir };
    const auto exists = [&dir](const QString& name)
    {
        return QFileInfo { dir.filePath(name) }.exists();
    };

    if (exists(QStringLiteral("MERGE_HEAD")))
    {
        return SuVcsOperation::Merge;
    }
    if (exists(QStringLiteral("rebase-merge")) || exists(QStringLiteral("rebase-apply")))
    {
        return SuVcsOperation::Rebase;
    }
    if (exists(QStringLiteral("CHERRY_PICK_HEAD")))
    {
        return SuVcsOperation::CherryPick;
    }
    if (exists(QStringLiteral("REVERT_HEAD")))
    {
        return SuVcsOperation::Revert;
    }
    if (exists(QStringLiteral("BISECT_LOG")))
    {
        return SuVcsOperation::Bisect;
    }
    return SuVcsOperation::None;
}

void SuVcsServiceImplPrivate::rebuildWatcher()
{
    const QStringList oldPaths = watcher->directories();
    if (!oldPaths.isEmpty())
    {
        watcher->removePaths(oldPaths);
    }
    watchRepos.clear();

    for (auto it = repositories.cbegin(); it != repositories.cend(); ++it)
    {
        const QString& key = it.key();
        const RepoState& state = *it;
        const auto add = [this, &key](const QString& path)
        {
            if (path.isEmpty())
            {
                return;
            }
            const QFileInfo info { path };
            if (!info.exists() || !info.isDir())
            {
                return;
            }
            watchRepos[QDir::cleanPath(path)].insert(key);
        };

        add(state.repository.root);
        add(state.repository.metadataDir);
        add(state.commonDir);

        for (const QString& base : { state.repository.metadataDir, state.commonDir })
        {
            if (base.isEmpty())
            {
                continue;
            }
            add(QDir { base }.filePath(QStringLiteral("refs/heads")));
            add(QDir { base }.filePath(QStringLiteral("refs/tags")));
            add(QDir { base }.filePath(QStringLiteral("refs/remotes")));
        }
    }

    QStringList paths = watchRepos.keys();
    if (!paths.isEmpty())
    {
        watcher->addPaths(paths);
    }
}

void SuVcsServiceImplPrivate::cancelCommand(RepoState& state)
{
    if (!state.command)
    {
        return;
    }

    SuGitCommand* command = state.command;
    state.command = nullptr;
    state.running = false;
    QObject::disconnect(command, nullptr, owner, nullptr);
    delete command;
}

void SuVcsServiceImplPrivate::handleActivation()
{
    if (!started || stopping)
    {
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - lastActivationRefreshMs < 5000)
    {
        return;
    }
    lastActivationRefreshMs = now;

    for (auto it = repositories.begin(); it != repositories.end(); ++it)
    {
        it->dirty = true;
    }
    scheduleRefresh(RefreshDebounceMs);

    if (now - lastDiscoveryMs >= 60000)
    {
        scheduleDiscovery();
    }
}

SuVcsServiceImpl::SuVcsServiceImpl(QObject* parent) :
    SuVcsService { parent }, impl { new SuVcsServiceImplPrivate { this } }
{
    qRegisterMetaType<SuVcsRepositoryStatus>("SuVcsRepositoryStatus");
    qRegisterMetaType<SuVcsFileContent>("SuVcsFileContent");
    qRegisterMetaType<SuVcsOperationResult>("SuVcsOperationResult");
    qRegisterMetaType<SuVcsCommitResult>("SuVcsCommitResult");
    qRegisterMetaType<SuVcsResolutionResult>("SuVcsResolutionResult");
    qRegisterMetaType<SuVcsHunkResult>("SuVcsHunkResult");
    qRegisterMetaType<SuVcsLogResult>("SuVcsLogResult");
    qRegisterMetaType<SuVcsCommitFilesResult>("SuVcsCommitFilesResult");
    qRegisterMetaType<SuVcsBlameResult>("SuVcsBlameResult");
    qRegisterMetaType<SuVcsRemoteResult>("SuVcsRemoteResult");
    qRegisterMetaType<SuVcsBranchListResult>("SuVcsBranchListResult");
    qRegisterMetaType<SuVcsBranchSwitchResult>("SuVcsBranchSwitchResult");
    qRegisterMetaType<SuVcsPickResult>("SuVcsPickResult");
    qRegisterMetaType<SuVcsTagResult>("SuVcsTagResult");
    qRegisterMetaType<SuVcsTagListResult>("SuVcsTagListResult");
    qRegisterMetaType<SuVcsTagDeleteResult>("SuVcsTagDeleteResult");
    qRegisterMetaType<SuVcsTagPushResult>("SuVcsTagPushResult");
    qRegisterMetaType<SuVcsTagFetchResult>("SuVcsTagFetchResult");
    qRegisterMetaType<SuVcsIntegrationResult>("SuVcsIntegrationResult");
    qRegisterMetaType<SuVcsMultiStepResult>("SuVcsMultiStepResult");
    qRegisterMetaType<SuVcsStashResult>("SuVcsStashResult");
    qRegisterMetaType<SuVcsStashListResult>("SuVcsStashListResult");
    qRegisterMetaType<SuVcsStashFilesResult>("SuVcsStashFilesResult");

    impl->discovery = new SuGitRepositoryDiscovery { this };
    QObject::connect(impl->discovery, &SuGitRepositoryDiscovery::finished, this,
                     [this](const SuGitRepositoryDiscovery::Result& result)
    {
        impl->handleDiscoveryFinished(result);
    });

    impl->discoveryTimer = new QTimer { this };
    impl->discoveryTimer->setSingleShot(true);
    QObject::connect(impl->discoveryTimer, &QTimer::timeout, this, [this]()
    {
        impl->beginDiscovery();
    });

    impl->refreshTimer = new QTimer { this };
    impl->refreshTimer->setSingleShot(true);
    QObject::connect(impl->refreshTimer, &QTimer::timeout, this, [this]()
    {
        impl->startPendingRefreshes();
    });

    impl->watcher = new QFileSystemWatcher { this };
    QObject::connect(impl->watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString& path)
    {
        const QSet<QString> keys = impl->watchRepos.value(QDir::cleanPath(path));
        for (const QString& key : keys)
        {
            auto it = impl->repositories.find(key);
            if (it != impl->repositories.end())
            {
                impl->refreshPath(it->repository.root);
            }
        }
    });
}

SuVcsServiceImpl::~SuVcsServiceImpl()
{
    stop();
    delete impl;
}

QString SuVcsServiceImpl::serviceName() const
{
    return QStringLiteral("VCS");
}

bool SuVcsServiceImpl::initialize(QString* error)
{
    Q_UNUSED(error)
    return true;
}

bool SuVcsServiceImpl::start(QString* error)
{
    Q_UNUSED(error)
    if (impl->started)
    {
        return true;
    }
    impl->started = true;
    impl->stopping = false;

    if (!impl->gitExecutableOverridden)
    {
        const QString configured =
            QcwSettings::get().value(QStringLiteral("gusu/vcs/gitExecutable"), QStringLiteral("git")).toString().trimmed();
        impl->gitExecutable = configured.isEmpty() ? QStringLiteral("git") : configured;
    }

    SuProjectManager* manager = projectManager;
    QObject::connect(manager, &SuProjectManager::projectAdded, this, [this](const QString&)
    {
        impl->scheduleDiscovery();
    });
    QObject::connect(manager, &SuProjectManager::projectRemoved, this, [this](const QString&)
    {
        impl->scheduleDiscovery();
    });
    QObject::connect(manager, &SuProjectManager::projectClosed, this, [this](const QString&)
    {
        impl->scheduleDiscovery();
    });
    QObject::connect(manager, &SuProjectManager::projectOpened, this, [this](const QString&)
    {
        impl->scheduleDiscovery();
    });
    QObject::connect(manager, &SuProjectManager::projectRenamed, this, [this](const QString&, const QString&)
    {
        impl->scheduleDiscovery();
    });
    QObject::connect(manager, &SuProjectManager::projectRelocated, this, [this](const QString&, const QString&)
    {
        impl->scheduleDiscovery();
    });

    if (auto* gui = qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
    {
        QObject::connect(gui, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state)
        {
            if (state == Qt::ApplicationActive)
            {
                impl->handleActivation();
            }
        });
    }

    if (auto* topics = QcwTopicService::forApplication())
    {
        const auto refreshFromPayload = [this](const QVariantMap& payload)
        {
            impl->refreshPath(payload.value(QString { SuEditorTopics::PathKey }).toString());
        };
        topics->subscribe(QString { SuEditorTopics::Saved }, this, refreshFromPayload);
        topics->subscribe(QString { SuEditorTopics::PathChanged }, this, refreshFromPayload);
    }

    // Window/session restore runs on the GUI thread before the first event-loop turn. Starting
    // discovery here would launch a Git command that can hit its timeout while the UI is blocked
    // restoring many tabs, leaving the service without repositories. Start on the first turn.
    QTimer::singleShot(0, this, [this]()
    {
        impl->beginDiscovery();
    });
    return true;
}

void SuVcsServiceImpl::stop()
{
    if (impl->stopping)
    {
        return;
    }
    impl->stopping = true;
    impl->started = false;

    impl->discoveryTimer->stop();
    impl->refreshTimer->stop();
    if (impl->discovery)
    {
        impl->discovery->cancel();
    }

    for (auto it = impl->repositories.begin(); it != impl->repositories.end(); ++it)
    {
        impl->cancelCommand(*it);
    }
    impl->cancelAdditionalRequests();
    impl->repositories.clear();
    impl->watchRepos.clear();
    if (impl->watcher)
    {
        const QStringList paths = impl->watcher->directories();
        if (!paths.isEmpty())
        {
            impl->watcher->removePaths(paths);
        }
    }
    impl->lastError.clear();
}

QList<SuVcsRepository> SuVcsServiceImpl::repositories() const
{
    QList<SuVcsRepository> result;
    for (const QString& key : impl->sortedKeys())
    {
        result.append(impl->repositories.value(key).repository);
    }
    return result;
}

QList<SuVcsRepositoryStatus> SuVcsServiceImpl::repositoryStatuses() const
{
    QList<SuVcsRepositoryStatus> result;
    for (const QString& key : impl->sortedKeys())
    {
        const SuVcsServiceImplPrivate::RepoState& state = impl->repositories.value(key);
        if (state.hasStatus)
        {
            result.append(state.status);
        }
    }
    return result;
}

bool SuVcsServiceImpl::statusForPath(const QString& absolutePath,
                                     SuVcsFileStatus* status,
                                     QString* repositoryRoot) const
{
    if (absolutePath.isEmpty() || !status)
    {
        return false;
    }

    const QString cleaned = QDir::cleanPath(QFileInfo { absolutePath }.absoluteFilePath());
    const QString key = impl->repoKeyForPath(cleaned);
    if (key.isEmpty())
    {
        return false;
    }

    const auto it = impl->repositories.find(key);
    if (it == impl->repositories.end() || !it->filesByPath.contains(cleaned))
    {
        return false;
    }

    *status = it->filesByPath.value(cleaned);
    if (repositoryRoot)
    {
        *repositoryRoot = it->repository.root;
    }
    return true;
}

QString SuVcsServiceImpl::lastError() const
{
    return impl->lastError;
}

SuVcsPullModeState SuVcsServiceImpl::pullMode(const QString& absolutePath) const
{
    return impl->pullModeForRoot(absolutePath);
}

bool SuVcsServiceImpl::setPullMode(const QString& absolutePath,
                                   SuVcsPullMode mode,
                                   bool useWorkspaceDefault,
                                   QString* error)
{
    const auto fail = [error](const QString& reason)
    {
        if (error)
        {
            *error = reason;
        }
        return false;
    };

    const QString key = impl->repoKeyForPath(absolutePath);
    if (key.isEmpty())
    {
        return fail(tr("The path is not inside a known repository."));
    }

    SuProject* project = impl->projectForRoot(impl->repositories.value(key).repository.root);
    if (!project)
    {
        return fail(tr("No open project owns this repository, so there is no project setting to write."));
    }

    const QString settingsKey = QString(suVcsProjectPullModeKey());
    const bool written = useWorkspaceDefault ?
                             project->removeSettingValue(settingsKey) :
                             project->setSettingValue(settingsKey, suVcsPullModeValue(mode));
    if (!written)
    {
        return fail(tr("The project settings file %1 is not writable.")
                        .arg(QDir::toNativeSeparators(project->settingsFilePath())));
    }

    return true;
}

void SuVcsServiceImpl::requestDiscovery()
{
    impl->scheduleDiscovery();
}

void SuVcsServiceImpl::requestRefresh(const QString& absolutePath)
{
    impl->refreshPath(absolutePath);
}

void SuVcsServiceImpl::requestRefreshAll()
{
    if (!impl->started || impl->stopping)
    {
        return;
    }

    for (auto it = impl->repositories.begin(); it != impl->repositories.end(); ++it)
    {
        it->dirty = true;
    }
    impl->scheduleRefresh(SuVcsServiceImplPrivate::RefreshDebounceMs);
    impl->scheduleDiscovery();
}

quint64 SuVcsServiceImpl::requestFileContent(const SuVcsContentRequest& request)
{
    return impl->startContentRead(request);
}

quint64 SuVcsServiceImpl::requestStage(const QString& root, const QStringList& absolutePaths)
{
    return impl->startOperation(SuVcsOperationKind::Stage, root, absolutePaths);
}

quint64 SuVcsServiceImpl::requestUnstage(const QString& root, const QStringList& absolutePaths)
{
    return impl->startOperation(SuVcsOperationKind::Unstage, root, absolutePaths);
}

quint64 SuVcsServiceImpl::requestLog(const SuVcsLogRequest& request)
{
    return impl->startLog(request);
}

quint64 SuVcsServiceImpl::requestCommitFiles(const SuVcsCommitFilesRequest& request)
{
    return impl->startCommitFiles(request);
}

quint64 SuVcsServiceImpl::requestBlame(const SuVcsBlameRequest& request)
{
    return impl->startBlame(request);
}

quint64 SuVcsServiceImpl::requestRevert(const QString& root, const QStringList& absolutePaths)
{
    return impl->startOperation(SuVcsOperationKind::Revert, root, absolutePaths);
}

quint64 SuVcsServiceImpl::requestCommit(const SuVcsCommitRequest& request)
{
    return impl->startCommit(request);
}

quint64 SuVcsServiceImpl::requestApplyHunk(const SuVcsHunkRequest& request)
{
    return impl->startApplyHunk(request);
}

quint64 SuVcsServiceImpl::requestResolveConflicts(const QString& root,
                                                  const QStringList& absolutePaths,
                                                  SuVcsConflictResolution resolution)
{
    return impl->startResolve(root, absolutePaths, resolution);
}

quint64 SuVcsServiceImpl::requestPick(const SuVcsPickRequest& request)
{
    return impl->startPick(request);
}

quint64 SuVcsServiceImpl::requestCreateTag(const SuVcsTagRequest& request)
{
    return impl->startCreateTag(request);
}

quint64 SuVcsServiceImpl::requestTags(const SuVcsTagListRequest& request)
{
    return impl->startTagList(request);
}

quint64 SuVcsServiceImpl::requestDeleteTag(const SuVcsTagDeleteRequest& request)
{
    return impl->startTagDelete(request);
}

quint64 SuVcsServiceImpl::requestPushTag(const SuVcsTagPushRequest& request)
{
    return impl->startTagPush(request);
}

quint64 SuVcsServiceImpl::requestFetchTags(const SuVcsTagFetchRequest& request)
{
    return impl->startTagFetch(request);
}

quint64 SuVcsServiceImpl::requestRemote(const SuVcsRemoteRequest& request)
{
    return impl->startRemote(request);
}

quint64 SuVcsServiceImpl::requestBranches(const SuVcsBranchListRequest& request)
{
    return impl->startBranches(request);
}

quint64 SuVcsServiceImpl::requestBranchSwitch(const SuVcsBranchSwitchRequest& request)
{
    return impl->startBranchSwitch(request);
}

quint64 SuVcsServiceImpl::requestIntegration(const SuVcsIntegrationRequest& request)
{
    return impl->startIntegration(request);
}

quint64 SuVcsServiceImpl::requestMultiStep(const SuVcsMultiStepRequest& request)
{
    return impl->startMultiStep(request);
}

quint64 SuVcsServiceImpl::requestStash(const SuVcsStashRequest& request)
{
    return impl->startStash(request);
}

quint64 SuVcsServiceImpl::requestStashList(const SuVcsStashListRequest& request)
{
    return impl->startStashList(request);
}

quint64 SuVcsServiceImpl::requestStashFiles(const SuVcsStashFilesRequest& request)
{
    return impl->startStashFiles(request);
}

void SuVcsServiceImpl::setGitExecutableForTesting(const QString& executable)
{
    if (!executable.isEmpty())
    {
        impl->gitExecutable = executable;
        impl->gitExecutableOverridden = true;
    }
}

quint64 SuVcsServiceImpl::statusRunCountForTesting() const
{
    return impl->statusRuns;
}

void SuVcsServiceImpl::resetStatusRunCountForTesting()
{
    impl->statusRuns = 0;
}

void SuVcsServiceImpl::resetActivationThrottleForTesting()
{
    impl->lastActivationRefreshMs = 0;
}

QT_END_NAMESPACE
