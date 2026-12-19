// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuVcsTypes.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>

QT_BEGIN_NAMESPACE

class QWidget;
class QcwPluginManager;
class SuVcsService;

/**
 * @class SuVcsRepositoryController
 * @brief The repository-level VCS actions behind the Vcs menu (V5).
 *
 * @details The file-level SuVcsCommandController answers "what can I do with this file"; this
 * controller answers "what can I do with the repository this context belongs to": fetch, pull,
 * push, merge a branch, rebase onto a branch, continue/skip/abort a rebase, abort a merge and
 * the stash stack. It resolves the repository from the current file/directory (or the only
 * known repository), runs the asynchronous service requests, owns the branch/stash dialogs and
 * reports every outcome as a notification. It never runs Git and never caches a window: the
 * caller passes the dialog parent for the duration of one action.
 */
class GUSU_EXPORT SuVcsRepositoryController : public QObject
{
    Q_OBJECT
public:
    explicit SuVcsRepositoryController(SuVcsService* service, QObject* parent = nullptr);
    ~SuVcsRepositoryController() override;

    /// Enables opening a stash file's two revisions from the stash manager.
    void setDiffContext(QcwPluginManager* plugins, const QString& diffViewType);

    /**
     * @brief The repository root for @p contextPath (a file or directory), or an empty string.
     *
     * @details The innermost known repository containing the path wins. When the path maps to
     * no repository the only open repository is used, so the Vcs menu works while an unrelated
     * editor is current; with several repositories and no context the action is disabled.
     */
    QString repositoryRootFor(const QString& contextPath) const;

    /// The newest status snapshot for @p repositoryRoot; the root field is set either way.
    SuVcsRepositoryStatus statusFor(const QString& repositoryRoot) const;

    /// The operation state of the repository (None when no status is known yet).
    SuVcsOperation operationFor(const QString& repositoryRoot) const;

    bool canRemote(const QString& contextPath) const;
    bool canStartRemote(const QString& contextPath) const;
    bool canManageTags(const QString& contextPath) const;
    bool canIntegrate(const QString& contextPath) const;
    bool canStash(const QString& contextPath) const;
    bool canSwitchBranch(const QString& contextPath) const;
    bool canCreateBranch(const QString& contextPath) const;
    bool canAmend(const QString& contextPath) const;
    bool canContinueRebase(const QString& contextPath) const;
    bool canSkipRebase(const QString& contextPath) const;
    bool canAbortRebase(const QString& contextPath) const;
    bool canAbortMerge(const QString& contextPath) const;
    bool canContinueCommitAction(const QString& contextPath) const;
    bool canAbortCommitAction(const QString& contextPath) const;

    void fetch(QWidget* dialogParent, const QString& contextPath);
    void pull(QWidget* dialogParent, const QString& contextPath);
    void push(QWidget* dialogParent, const QString& contextPath);

    /// Lists the branches, then asks for one and merges/rebases onto it.
    void mergeBranch(QWidget* dialogParent, const QString& contextPath);
    void rebaseOnto(QWidget* dialogParent, const QString& contextPath);

    /// Saves the repository's dirty editors, then checks out a local branch.
    void switchBranch(QWidget* dialogParent, const QString& contextPath);

    /// Asks for a name and creates/checks out a branch at HEAD (dirty editors saved first).
    void createBranch(QWidget* dialogParent, const QString& contextPath);

    /// Opens the commit dialog for HEAD with its message pre-filled and --amend enabled.
    void amendCommit(QWidget* dialogParent, const QString& contextPath);

    void continueRebase(QWidget* dialogParent, const QString& contextPath);
    void skipRebase(QWidget* dialogParent, const QString& contextPath);
    void abortRebase(QWidget* dialogParent, const QString& contextPath);
    void abortMerge(QWidget* dialogParent, const QString& contextPath);

    /// Continue/abort a cherry-pick or revert that stopped on conflicts.
    void continueCommitAction(QWidget* dialogParent, const QString& contextPath);
    void abortCommitAction(QWidget* dialogParent, const QString& contextPath);

    /// Opens the stash manager (create/pop/apply/drop) for the resolved repository.
    void openStashes(QWidget* dialogParent, const QString& contextPath);

    /// Opens the tag list/deletion dialog for the repository at @p contextPath.
    void manageTags(QWidget* dialogParent, const QString& contextPath);

    /// Pops the newest stash entry without opening the manager.
    void stashPop(QWidget* dialogParent, const QString& contextPath);

private:
    void connectService();
    void requestRemote(const QString& root, SuVcsRemoteOperation operation);
    enum class BranchPicker
    {
        Merge,
        Rebase,
        Switch
    };

    void requestBranchPicker(QWidget* dialogParent, const QString& root, BranchPicker picker);
    void requestBranchSwitch(const QString& root, const QString& branch, bool create);
    bool saveEditorsUnder(const QString& root, QString* error);
    void reloadEditorsUnder(const QString& root);
    void requestMultiStep(QWidget* dialogParent, const QString& root, SuVcsOperation operation,
                          SuVcsMultiStepAction action);
    void handleBranches(const SuVcsBranchListResult& result);
    void handleBranchSwitch(const SuVcsBranchSwitchResult& result);
    void handleAmendLog(const SuVcsLogResult& result);
    void openAmendDialog(const QString& root, const QString& message, QWidget* dialogParent);
    void handleCommit(const SuVcsCommitResult& result);
    void handleIntegration(const SuVcsIntegrationResult& result);
    void handleMultiStep(const SuVcsMultiStepResult& result);
    void handleRemote(const SuVcsRemoteResult& result);
    void handleStash(const SuVcsStashResult& result);

    void notifyInformation(const QString& text) const;
    void notifyWarning(const QString& text) const;
    QString repositoryLabel(const QString& root) const;

    SuVcsService* mService { nullptr };
    QcwPluginManager* mPlugins { nullptr };
    QString mDiffViewType;
    QHash<quint64, SuVcsRemoteOperation> mPendingRemotes;
    QSet<QString> mBusyRemoteRoots;
    QHash<quint64, BranchPicker> mPendingBranchLists;
    QHash<quint64, QPointer<QWidget>> mBranchParents;
    QHash<quint64, QString> mPendingBranchSwitches;
    QHash<quint64, QString> mPendingAmendLogs;
    QHash<quint64, QPointer<QWidget>> mAmendParents;
    QHash<quint64, bool> mPendingCommits;
    QSet<quint64> mPendingIntegrations;
    QSet<quint64> mPendingMultiSteps;
    QSet<quint64> mPendingStashes;
};

QT_END_NAMESPACE
