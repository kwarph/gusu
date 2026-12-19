// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuService.h"
#include "SuVcsService.h"

#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

class SuVcsServiceImplPrivate;

/**
 * @class SuVcsServiceImpl
 * @brief The workspace-level VCS service: discovery, status snapshots and refresh scheduling.
 *
 * @details The implementation owns the repository registry, one SuGitRepositoryDiscovery, the
 * per-repository status jobs and a QFileSystemWatcher. It reads seeds from SuProjectManager,
 * never stores a widget or window, and registers itself Eager through gsvcsservice. All Git
 * process work goes through SuGitCommand/SuProcessRunner.
 */
class SuVcsServiceImpl : public SuVcsService
{
    Q_OBJECT
public:
    explicit SuVcsServiceImpl(QObject* parent = nullptr);
    ~SuVcsServiceImpl() override;

    // --- SuService ---------------------------------------------------------------------
    QString serviceName() const override;
    bool initialize(QString* error = nullptr) override;
    bool start(QString* error = nullptr) override;
    void stop() override;

    // --- SuVcsService ------------------------------------------------------------------
    QList<SuVcsRepository> repositories() const override;
    QList<SuVcsRepositoryStatus> repositoryStatuses() const override;
    bool statusForPath(const QString& absolutePath,
                       SuVcsFileStatus* status,
                       QString* repositoryRoot = nullptr) const override;
    QString lastError() const override;
    SuVcsPullModeState pullMode(const QString& absolutePath) const override;
    bool setPullMode(const QString& absolutePath,
                     SuVcsPullMode mode,
                     bool useWorkspaceDefault,
                     QString* error = nullptr) override;

    void requestDiscovery() override;
    void requestRefresh(const QString& absolutePath) override;
    void requestRefreshAll() override;
    quint64 requestFileContent(const SuVcsContentRequest& request) override;
    quint64 requestStage(const QString& root, const QStringList& absolutePaths) override;
    quint64 requestUnstage(const QString& root, const QStringList& absolutePaths) override;
    quint64 requestRevert(const QString& root, const QStringList& absolutePaths) override;
    quint64 requestCommit(const SuVcsCommitRequest& request) override;
    quint64 requestApplyHunk(const SuVcsHunkRequest& request) override;
    quint64 requestLog(const SuVcsLogRequest& request) override;
    quint64 requestCommitFiles(const SuVcsCommitFilesRequest& request) override;
    quint64 requestBlame(const SuVcsBlameRequest& request) override;
    quint64 requestPick(const SuVcsPickRequest& request) override;
    quint64 requestCreateTag(const SuVcsTagRequest& request) override;
    quint64 requestTags(const SuVcsTagListRequest& request) override;
    quint64 requestDeleteTag(const SuVcsTagDeleteRequest& request) override;
    quint64 requestPushTag(const SuVcsTagPushRequest& request) override;
    quint64 requestFetchTags(const SuVcsTagFetchRequest& request) override;
    quint64 requestRemote(const SuVcsRemoteRequest& request) override;
    quint64 requestBranches(const SuVcsBranchListRequest& request) override;
    quint64 requestBranchSwitch(const SuVcsBranchSwitchRequest& request) override;
    quint64 requestIntegration(const SuVcsIntegrationRequest& request) override;
    quint64 requestMultiStep(const SuVcsMultiStepRequest& request) override;
    quint64 requestStash(const SuVcsStashRequest& request) override;
    quint64 requestStashList(const SuVcsStashListRequest& request) override;
    quint64 requestStashFiles(const SuVcsStashFilesRequest& request) override;
    quint64 requestResolveConflicts(const QString& root,
                                    const QStringList& absolutePaths,
                                    SuVcsConflictResolution resolution) override;

    /// Provider test seam: use @p executable for every command. Set before start().
    void setGitExecutableForTesting(const QString& executable);

    /// Provider test seam: how many `git status` jobs have been started since reset.
    quint64 statusRunCountForTesting() const;
    void resetStatusRunCountForTesting();

    /// Provider test seam: clears the 5 s application-activation throttle.
    void resetActivationThrottleForTesting();

private:
    SuVcsServiceImplPrivate* impl;
};

QT_END_NAMESPACE
