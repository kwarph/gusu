// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuService.h"
#include "SuVcsTypes.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuVcsService
 * @brief The consumer-facing version-control capability.
 *
 * @details The contract carries data, operations and asynchronous events; it knows no Git
 * executable, command line, process or view. The provider's implementation additionally
 * derives SuService and is registered Eager under this type by the VCS plugin. Consumers
 * (Project decoration, editor decoration, Changes view) depend on this header only.
 *
 * Scope is workspace/process level. Queries are synchronous snapshots on the GUI thread;
 * refresh requests are asynchronous and coalesced. A repository status event carries the
 * complete snapshot for one repository, not a delta.
 */
class GUSU_EXPORT SuVcsService : public QObject, public SuService
{
    Q_OBJECT
public:
    explicit SuVcsService(QObject* parent = nullptr) :
        QObject { parent }
    {
    }

    ~SuVcsService() override = default;

    /// The repositories currently known for the open workspace, ordered by root.
    virtual QList<SuVcsRepository> repositories() const = 0;

    /// Full status snapshots; a repository that never refreshed successfully has no entry.
    virtual QList<SuVcsRepositoryStatus> repositoryStatuses() const = 0;

    /// The status of @p absolutePath in the innermost repository containing it. False when the
    /// path is not inside a known repository or has no file status.
    virtual bool
    statusForPath(const QString& absolutePath, SuVcsFileStatus* status, QString* repositoryRoot = nullptr) const = 0;

    /// The last service-level failure (Git missing, discovery failed, ...).
    virtual QString lastError() const = 0;

    /**
     * @brief The pull strategy in effect for the repository containing @p absolutePath.
     * @details The project that owns the repository decides; the workspace-level
     *          @c gusu/vcs/pullMode is the fallback. @c hasRepository is false when the path is
     *          not inside a known repository, so a caller can grey its controls out instead of
     *          offering a choice that would not stick anywhere.
     */
    virtual SuVcsPullModeState pullMode(const QString& absolutePath) const = 0;

    /**
     * @brief Stores the pull strategy for the project that owns the repository at @p absolutePath.
     * @param mode The strategy to store; ignored when @p useWorkspaceDefault is true.
     * @param useWorkspaceDefault Drop this project's override so the workspace value applies again.
     * @param error Set to a user-readable reason when the request is refused or the project
     *              settings file cannot be written.
     * @return True when the project settings file was updated.
     *
     * @details The value is a project setting (`vcs/pullMode` in GusuProject.ini), not a
     *          repository one: several projects can map to one repository and the innermost
     *          project owns the value. Nothing is reloaded - the next Pull reads the stored mode.
     */
    virtual bool setPullMode(const QString& absolutePath,
                             SuVcsPullMode mode,
                             bool useWorkspaceDefault,
                             QString* error = nullptr) = 0;

    /// Re-runs discovery from the opened projects. Coalesced.
    virtual void requestDiscovery() = 0;

    /// Schedules a status refresh for the repository containing @p absolutePath. Coalesced;
    /// an unknown path is a no-op.
    virtual void requestRefresh(const QString& absolutePath) = 0;

    /// Schedules discovery and a status refresh for every repository.
    virtual void requestRefreshAll() = 0;

    /**
     * @brief Reads one version of @p request.path and delivers SuVcsFileContent.
     * @return The request id carried by the result; never 0. A malformed or unknown request is
     *         answered asynchronously with @c error set, so there is exactly one completion path.
     *
     * @details The read never blocks: a backend runs its own command in the background and the
     * answer arrives through fileContentReady(). Consumers compare the result id with the one
     * returned here and ignore stale answers.
     */
    virtual quint64 requestFileContent(const SuVcsContentRequest& request) = 0;

    /// Stages the whole files (or directories) @p absolutePaths of the repository @p root.
    /// Returns the request id carried by the SuVcsOperationResult.
    virtual quint64 requestStage(const QString& root, const QStringList& absolutePaths) = 0;

    /// Reverses a whole-file stage in @p root. Returns the request id carried by the result.
    virtual quint64 requestUnstage(const QString& root, const QStringList& absolutePaths) = 0;

    /**
     * @brief Discards the staged and working-tree changes of @p absolutePaths.
     * @details Restores both the index and the working tree from HEAD. The caller must confirm
     * the destructive action first; an untracked or newly added file cannot be restored and is
     * answered with the provider's error.
     */
    virtual quint64 requestRevert(const QString& root, const QStringList& absolutePaths) = 0;

    /// Commits the staged changes of request.root. Returns the id carried by commitFinished().
    virtual quint64 requestCommit(const SuVcsCommitRequest& request) = 0;

    /**
     * @brief Applies one hunk of a unified diff to the index.
     * @return The request id carried by hunkFinished().
     *
     * @details The view builds the hunk patch from its comparison; the provider only checks the
     * path and runs `git apply --cached` (with `--reverse` for Unstage).
     */
    virtual quint64 requestApplyHunk(const SuVcsHunkRequest& request) = 0;

    /// Requests the commit history of one file; the answer arrives through logReady().
    virtual quint64 requestLog(const SuVcsLogRequest& request) = 0;

    /// Requests the paths a commit touched (against its base); answers through commitFilesReady().
    virtual quint64 requestCommitFiles(const SuVcsCommitFilesRequest& request) = 0;

    /// Requests the per-line commit annotation (blame) of one file.
    virtual quint64 requestBlame(const SuVcsBlameRequest& request) = 0;

    /// Cherry-picks or reverts one commit; answers through pickFinished().
    virtual quint64 requestPick(const SuVcsPickRequest& request) = 0;

    /// Creates a lightweight tag at one commit (or HEAD); answers through tagFinished().
    virtual quint64 requestCreateTag(const SuVcsTagRequest& request) = 0;

    /// Lists every tag ref; answers through tagListReady().
    virtual quint64 requestTags(const SuVcsTagListRequest& request) = 0;

    /// Deletes one tag ref; answers through tagDeleteFinished().
    virtual quint64 requestDeleteTag(const SuVcsTagDeleteRequest& request) = 0;

    /// Pushes one tag to origin; answers through tagPushFinished().
    virtual quint64 requestPushTag(const SuVcsTagPushRequest& request) = 0;

    /// Fetches tags from the remotes; answers through tagFetchFinished().
    virtual quint64 requestFetchTags(const SuVcsTagFetchRequest& request) = 0;

    /// Runs Fetch/Pull/Push for one repository; answers through remoteFinished().
    virtual quint64 requestRemote(const SuVcsRemoteRequest& request) = 0;

    /// Lists the local and remote-tracking branches a merge/rebase can name.
    virtual quint64 requestBranches(const SuVcsBranchListRequest& request) = 0;

    /// Switches to (or creates) a local branch; answers through branchSwitchFinished().
    virtual quint64 requestBranchSwitch(const SuVcsBranchSwitchRequest& request) = 0;

    /// Merges or rebases onto one revision; answers through integrationFinished().
    virtual quint64 requestIntegration(const SuVcsIntegrationRequest& request) = 0;

    /**
     * @brief Continues, skips or aborts the operation in progress in one repository.
     * @return The request id carried by multiStepFinished().
     *
     * @details The provider re-reads the repository's operation state; a request that does not
     * match a running merge/rebase/cherry-pick/revert is refused instead of running a Git
     * subcommand that would print a less useful error.
     */
    virtual quint64 requestMultiStep(const SuVcsMultiStepRequest& request) = 0;

    /// Saves/applies/pops/drops one stash entry; answers through stashFinished().
    virtual quint64 requestStash(const SuVcsStashRequest& request) = 0;

    /// Lists the repository's stash entries, newest first.
    virtual quint64 requestStashList(const SuVcsStashListRequest& request) = 0;

    /// Lists the changed files of one stash entry; answers through stashFilesReady().
    virtual quint64 requestStashFiles(const SuVcsStashFilesRequest& request) = 0;

    /**
     * @brief Settles conflicted paths with @p resolution and stages the result.
     * @return The request id carried by resolutionFinished().
     *
     * @details Taking a side is only valid for one path; MarkResolved accepts a batch. A path
     * without an unmerged index entry is refused, so a stale row cannot rewrite a normal file.
     */
    virtual quint64 requestResolveConflicts(const QString& root,
                                            const QStringList& absolutePaths,
                                            SuVcsConflictResolution resolution) = 0;

signals:
    /// The repository set (roots, metadata, project mapping) changed.
    void repositoriesChanged();

    /// The service-level error changed; consumers that show lastError() should refresh it.
    void lastErrorChanged(const QString& error);

    /// One repository's complete status snapshot. Replaces the previous snapshot for root.
    void repositoryStatusChanged(const SuVcsRepositoryStatus& status);

    /// The repository is no longer known; consumers drop state and decorations under root.
    void repositoryRemoved(const QString& root);

    /// The answer to requestFileContent(); always emitted asynchronously.
    void fileContentReady(const SuVcsFileContent& content);

    /// The outcome of requestStage()/requestUnstage().
    void operationFinished(const SuVcsOperationResult& result);

    /// The outcome of requestCommit().
    void commitFinished(const SuVcsCommitResult& result);

    /// The outcome of requestResolveConflicts().
    void resolutionFinished(const SuVcsResolutionResult& result);

    /// The outcome of requestApplyHunk().
    void hunkFinished(const SuVcsHunkResult& result);

    /// The answer to requestLog().
    void logReady(const SuVcsLogResult& result);

    /// The answer to requestCommitFiles().
    void commitFilesReady(const SuVcsCommitFilesResult& result);

    /// The answer to requestBlame().
    void blameReady(const SuVcsBlameResult& result);

    /// The outcome of requestPick().
    void pickFinished(const SuVcsPickResult& result);

    /// The outcome of requestCreateTag().
    void tagFinished(const SuVcsTagResult& result);

    /// The answer to requestTags().
    void tagListReady(const SuVcsTagListResult& result);

    /// The outcome of requestDeleteTag().
    void tagDeleteFinished(const SuVcsTagDeleteResult& result);

    /// The outcome of requestPushTag().
    void tagPushFinished(const SuVcsTagPushResult& result);

    /// The outcome of requestFetchTags().
    void tagFetchFinished(const SuVcsTagFetchResult& result);

    /// The outcome of requestRemote().
    void remoteFinished(const SuVcsRemoteResult& result);

    /// A network command (Fetch/Pull/Push) actually started. The VCS console clears its output
    /// and shows @p root; the process is also registered in the Processes view at this point.
    void remoteStarted(quint64 id, const QString& root, SuVcsRemoteOperation operation);

    /// Raw stdout/stderr chunks of a running network command. Forwarded to the VCS console so
    /// Git's progress lines are visible while the command runs.
    void remoteOutput(quint64 id, const QByteArray& data);

    /// The answer to requestBranches().
    void branchesReady(const SuVcsBranchListResult& result);

    /// The outcome of requestBranchSwitch().
    void branchSwitchFinished(const SuVcsBranchSwitchResult& result);

    /// The outcome of requestIntegration().
    void integrationFinished(const SuVcsIntegrationResult& result);

    /// The outcome of requestMultiStep().
    void multiStepFinished(const SuVcsMultiStepResult& result);

    /// The outcome of requestStash().
    void stashFinished(const SuVcsStashResult& result);

    /// The answer to requestStashList().
    void stashListReady(const SuVcsStashListResult& result);

    /// The answer to requestStashFiles().
    void stashFilesReady(const SuVcsStashFilesResult& result);
};

QT_END_NAMESPACE
