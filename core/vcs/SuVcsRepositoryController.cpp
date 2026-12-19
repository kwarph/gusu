// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsRepositoryController.h"

#include "SuVcsBranchDialog.h"
#include "SuVcsCommitDialog.h"
#include "SuVcsDiffOpener.h"
#include "SuVcsService.h"
#include "SuVcsTagDialog.h"
#include "SuVcsStashDialog.h"

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuServices.h"

#include <QDir>
#include <QFileInfo>
#include <QInputDialog>
#include <QMessageBox>
#include <QWidget>
#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwPluginManager.h>
#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

namespace
{
QString cleaned(const QString& path)
{
    return path.isEmpty() ? QString {} : QDir::cleanPath(path);
}

QString operationName(SuVcsOperation operation)
{
    switch (operation)
    {
    case SuVcsOperation::Merge:
        return SuVcsRepositoryController::tr("Merge");
    case SuVcsOperation::Rebase:
        return SuVcsRepositoryController::tr("Rebase");
    case SuVcsOperation::CherryPick:
        return SuVcsRepositoryController::tr("Cherry-pick");
    case SuVcsOperation::Revert:
        return SuVcsRepositoryController::tr("Revert");
    case SuVcsOperation::Bisect:
        return SuVcsRepositoryController::tr("Bisect");
    case SuVcsOperation::None:
        break;
    }
    return {};
}

/// Git output can be long (a merge summary, a push report); keep notifications readable.
QString summarized(const QString& output)
{
    constexpr int MaxChars = 1200;
    const QString text = output.trimmed();
    return text.size() > MaxChars ? text.left(MaxChars) + QStringLiteral("…") : text;
}

void postNotification(QcwNotification::Level level, const QString& title, const QString& text)
{
    QcwNotification notification;
    notification.level = level;
    notification.title = title;
    notification.text = text;
    QcwNotificationManager::instance()->post(notification);
}
} // namespace

SuVcsRepositoryController::SuVcsRepositoryController(SuVcsService* service, QObject* parent) :
    QObject { parent }, mService { service }
{
    connectService();
}

SuVcsRepositoryController::~SuVcsRepositoryController()
{
    if (mService)
    {
        QObject::disconnect(mService, nullptr, this, nullptr);
    }
}

void SuVcsRepositoryController::connectService()
{
    if (!mService)
    {
        return;
    }
    connect(mService, &SuVcsService::logReady, this, [this](const SuVcsLogResult& result)
    {
        handleAmendLog(result);
    });
    connect(mService, &SuVcsService::commitFinished, this, [this](const SuVcsCommitResult& result)
    {
        handleCommit(result);
    });
    connect(mService, &SuVcsService::branchesReady, this, [this](const SuVcsBranchListResult& result)
    {
        handleBranches(result);
    });
    connect(mService, &SuVcsService::branchSwitchFinished, this,
            [this](const SuVcsBranchSwitchResult& result)
    {
        handleBranchSwitch(result);
    });
    connect(mService, &SuVcsService::remoteFinished, this, [this](const SuVcsRemoteResult& result)
    {
        handleRemote(result);
    });
    connect(mService, &SuVcsService::integrationFinished, this, [this](const SuVcsIntegrationResult& result)
    {
        handleIntegration(result);
    });
    connect(mService, &SuVcsService::multiStepFinished, this, [this](const SuVcsMultiStepResult& result)
    {
        handleMultiStep(result);
    });
    connect(mService, &SuVcsService::stashFinished, this, [this](const SuVcsStashResult& result)
    {
        handleStash(result);
    });
    connect(mService, &QObject::destroyed, this, [this]()
    {
        mService = nullptr;
        mPendingRemotes.clear();
        mBusyRemoteRoots.clear();
        mPendingBranchLists.clear();
        mBranchParents.clear();
        mPendingBranchSwitches.clear();
        mPendingAmendLogs.clear();
        mAmendParents.clear();
        mPendingCommits.clear();
        mPendingIntegrations.clear();
        mPendingMultiSteps.clear();
        mPendingStashes.clear();
    });
}

QString SuVcsRepositoryController::repositoryRootFor(const QString& contextPath) const
{
    if (!mService)
    {
        return {};
    }

    const QString path = contextPath.isEmpty() ? QString {} :
                                                QDir::cleanPath(QFileInfo { contextPath }.absoluteFilePath());
    QString best;
    const QList<SuVcsRepository> repositories = mService->repositories();
    if (!path.isEmpty())
    {
        for (const SuVcsRepository& repository : repositories)
        {
            const QString root = QDir::cleanPath(repository.root);
            if (root.isEmpty() || !(path == root || path.startsWith(root + QLatin1Char { '/' })))
            {
                continue;
            }
            if (root.size() > best.size())
            {
                best = root;
            }
        }
    }
    if (!best.isEmpty())
    {
        return best;
    }
    // The context is outside every repository (or missing): a single open repository still
    // gives the menu a sensible target; with several the user has to select a file first.
    return repositories.size() == 1 ? QDir::cleanPath(repositories.first().root) : QString {};
}

SuVcsRepositoryStatus SuVcsRepositoryController::statusFor(const QString& repositoryRoot) const
{
    SuVcsRepositoryStatus result;
    result.root = cleaned(repositoryRoot);
    if (!mService || result.root.isEmpty())
    {
        return result;
    }
    for (const SuVcsRepositoryStatus& status : mService->repositoryStatuses())
    {
        if (QDir::cleanPath(status.root) == result.root)
        {
            return status;
        }
    }
    return result;
}

SuVcsOperation SuVcsRepositoryController::operationFor(const QString& repositoryRoot) const
{
    return statusFor(repositoryRoot).operation;
}

bool SuVcsRepositoryController::canRemote(const QString& contextPath) const
{
    return !repositoryRootFor(contextPath).isEmpty();
}

bool SuVcsRepositoryController::canStartRemote(const QString& contextPath) const
{
    const QString root = repositoryRootFor(contextPath);
    return !root.isEmpty() && !mBusyRemoteRoots.contains(root);
}

bool SuVcsRepositoryController::canManageTags(const QString& contextPath) const
{
    return !repositoryRootFor(contextPath).isEmpty() && mService != nullptr;
}

bool SuVcsRepositoryController::canIntegrate(const QString& contextPath) const
{
    const QString root = repositoryRootFor(contextPath);
    return !root.isEmpty() && operationFor(root) == SuVcsOperation::None;
}

bool SuVcsRepositoryController::canStash(const QString& contextPath) const
{
    const QString root = repositoryRootFor(contextPath);
    return !root.isEmpty() && operationFor(root) == SuVcsOperation::None;
}

bool SuVcsRepositoryController::canSwitchBranch(const QString& contextPath) const
{
    const QString root = repositoryRootFor(contextPath);
    return !root.isEmpty() && operationFor(root) == SuVcsOperation::None;
}

bool SuVcsRepositoryController::canCreateBranch(const QString& contextPath) const
{
    return canSwitchBranch(contextPath);
}

bool SuVcsRepositoryController::canAmend(const QString& contextPath) const
{
    const QString root = repositoryRootFor(contextPath);
    if (root.isEmpty())
    {
        return false;
    }
    const SuVcsRepositoryStatus status = statusFor(root);
    return !status.unborn && !status.head.isEmpty() && status.operation == SuVcsOperation::None;
}

bool SuVcsRepositoryController::canContinueCommitAction(const QString& contextPath) const
{
    const QString root = repositoryRootFor(contextPath);
    if (root.isEmpty())
    {
        return false;
    }
    const SuVcsOperation operation = operationFor(root);
    return operation == SuVcsOperation::CherryPick || operation == SuVcsOperation::Revert;
}

bool SuVcsRepositoryController::canAbortCommitAction(const QString& contextPath) const
{
    return canContinueCommitAction(contextPath);
}

bool SuVcsRepositoryController::canContinueRebase(const QString& contextPath) const
{
    const QString root = repositoryRootFor(contextPath);
    return !root.isEmpty() && operationFor(root) == SuVcsOperation::Rebase;
}

bool SuVcsRepositoryController::canSkipRebase(const QString& contextPath) const
{
    return canContinueRebase(contextPath);
}

bool SuVcsRepositoryController::canAbortRebase(const QString& contextPath) const
{
    return canContinueRebase(contextPath);
}

bool SuVcsRepositoryController::canAbortMerge(const QString& contextPath) const
{
    const QString root = repositoryRootFor(contextPath);
    return !root.isEmpty() && operationFor(root) == SuVcsOperation::Merge;
}

void SuVcsRepositoryController::fetch(QWidget* dialogParent, const QString& contextPath)
{
    Q_UNUSED(dialogParent)
    const QString root = repositoryRootFor(contextPath);
    if (!root.isEmpty())
    {
        requestRemote(root, SuVcsRemoteOperation::Fetch);
    }
}

void SuVcsRepositoryController::pull(QWidget* dialogParent, const QString& contextPath)
{
    Q_UNUSED(dialogParent)
    const QString root = repositoryRootFor(contextPath);
    if (!root.isEmpty())
    {
        requestRemote(root, SuVcsRemoteOperation::Pull);
    }
}

void SuVcsRepositoryController::push(QWidget* dialogParent, const QString& contextPath)
{
    Q_UNUSED(dialogParent)
    const QString root = repositoryRootFor(contextPath);
    if (!root.isEmpty())
    {
        requestRemote(root, SuVcsRemoteOperation::Push);
    }
}

void SuVcsRepositoryController::requestRemote(const QString& root, SuVcsRemoteOperation operation)
{
    if (!mService || root.isEmpty())
    {
        return;
    }
    if (mBusyRemoteRoots.contains(root))
    {
        notifyWarning(tr("A remote operation is already running for %1.").arg(repositoryLabel(root)));
        return;
    }
    mBusyRemoteRoots.insert(root);
    const QString name = operation == SuVcsRemoteOperation::Fetch  ? tr("Fetch") :
                         operation == SuVcsRemoteOperation::Pull   ? tr("Pull") :
                                                                    tr("Push");
    notifyInformation(tr("%1 in progress…").arg(name));
    const quint64 id = mService->requestRemote({ root, operation });
    mPendingRemotes.insert(id, operation);
}

void SuVcsRepositoryController::mergeBranch(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (!root.isEmpty())
    {
        requestBranchPicker(dialogParent, root, BranchPicker::Merge);
    }
}

void SuVcsRepositoryController::rebaseOnto(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (!root.isEmpty())
    {
        requestBranchPicker(dialogParent, root, BranchPicker::Rebase);
    }
}

void SuVcsRepositoryController::switchBranch(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (!root.isEmpty())
    {
        requestBranchPicker(dialogParent, root, BranchPicker::Switch);
    }
}

void SuVcsRepositoryController::createBranch(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (root.isEmpty())
    {
        return;
    }

    bool accepted = false;
    const QString name = QInputDialog::getText(dialogParent, tr("New Branch"), tr("Branch name:"),
                                               QLineEdit::Normal, {}, &accepted)
                             .trimmed();
    if (!accepted || name.isEmpty())
    {
        return;
    }
    if (name.startsWith(QLatin1Char { '-' }))
    {
        notifyWarning(tr("The branch name is not valid: %1").arg(name));
        return;
    }
    requestBranchSwitch(root, name, true);
}

void SuVcsRepositoryController::amendCommit(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (root.isEmpty() || !mService)
    {
        return;
    }
    if (!canAmend(root))
    {
        notifyWarning(tr("There is no commit to amend, or the repository has an operation in progress."));
        return;
    }
    const quint64 id = mService->requestLog({ root, {}, 1 });
    mPendingAmendLogs.insert(id, root);
    mAmendParents.insert(id, dialogParent);
}

void SuVcsRepositoryController::handleAmendLog(const SuVcsLogResult& result)
{
    if (!mPendingAmendLogs.contains(result.id))
    {
        return;
    }
    const QString root = mPendingAmendLogs.take(result.id);
    const QPointer<QWidget> parent = mAmendParents.take(result.id);
    if (!result.success || result.entries.isEmpty())
    {
        notifyWarning(result.error.isEmpty() ? tr("Could not read the last commit's message.") : result.error);
        return;
    }

    const SuVcsCommitEntry& entry = result.entries.first();
    QString message = entry.subject;
    const QString body = entry.body.trimmed();
    if (!body.isEmpty())
    {
        message += QStringLiteral("\n\n") + body;
    }
    openAmendDialog(root, message, parent.data());
}

void SuVcsRepositoryController::openAmendDialog(const QString& root,
                                                const QString& message,
                                                QWidget* dialogParent)
{
    const SuVcsRepositoryStatus status = statusFor(root);
    int stagedCount = 0;
    bool hasConflicts = false;
    for (const SuVcsFileStatus& file : status.files)
    {
        if (file.conflict || file.staged == SuVcsChangeKind::Unmerged ||
            file.unstaged == SuVcsChangeKind::Unmerged)
        {
            hasConflicts = true;
        }
        else if (file.hasStagedChange())
        {
            ++stagedCount;
        }
    }
    if (hasConflicts)
    {
        notifyWarning(tr("Resolve the merge conflicts in %1 before amending.")
                          .arg(repositoryLabel(root)));
        return;
    }

    SuVcsCommitDialog dialog { repositoryLabel(root), root, stagedCount, dialogParent, true };
    dialog.setMessage(message);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    const QString text = dialog.message().trimmed();
    if (text.isEmpty())
    {
        return;
    }

    const quint64 id = mService->requestCommit({ root, text, true });
    mPendingCommits.insert(id, dialog.pushAfterCommit());
}

void SuVcsRepositoryController::handleCommit(const SuVcsCommitResult& result)
{
    if (!mPendingCommits.contains(result.id))
    {
        return;
    }
    const bool pushAfter = mPendingCommits.take(result.id);
    if (!result.success)
    {
        if (!result.canceled)
        {
            notifyWarning(tr("%1 failed: %2").arg(result.amend ? tr("Amend") : tr("Commit"), result.error));
        }
        return;
    }

    notifyInformation(result.amend ? tr("Amended HEAD.") : tr("Committed the staged changes."));
    if (pushAfter && mService)
    {
        requestRemote(result.root, SuVcsRemoteOperation::Push);
    }
}

void SuVcsRepositoryController::requestBranchPicker(QWidget* dialogParent,
                                                    const QString& root,
                                                    BranchPicker picker)
{
    if (!mService)
    {
        return;
    }
    const quint64 id = mService->requestBranches({ root });
    mPendingBranchLists.insert(id, picker);
    mBranchParents.insert(id, dialogParent);
}

void SuVcsRepositoryController::requestBranchSwitch(const QString& root, const QString& branch, bool create)
{
    if (!mService)
    {
        return;
    }
    QString error;
    if (!saveEditorsUnder(root, &error))
    {
        notifyWarning(tr("Could not save the open files before switching: %1").arg(error));
        return;
    }
    const quint64 id = mService->requestBranchSwitch({ root, branch, create });
    mPendingBranchSwitches.insert(id, root);
}

bool SuVcsRepositoryController::saveEditorsUnder(const QString& root, QString* error)
{
    auto* editors = SuServices::get<SuEditorService>();
    if (!editors)
    {
        return true;
    }
    for (SuEditor* editor : editors->editorsUnder(root))
    {
        if (!editor || editor->isSnapshot() || !editor->isModified())
        {
            continue;
        }
        QString saveError;
        if (!editor->saveDocument(&saveError))
        {
            if (error)
            {
                *error = saveError.isEmpty() ? editor->filePath() : saveError;
            }
            return false;
        }
    }
    return true;
}

void SuVcsRepositoryController::reloadEditorsUnder(const QString& root)
{
    auto* editors = SuServices::get<SuEditorService>();
    if (!editors)
    {
        return;
    }

    QStringList vanished;
    QString failure;
    for (SuEditor* editor : editors->editorsUnder(root))
    {
        if (!editor || editor->isSnapshot())
        {
            continue;
        }
        if (!QFileInfo::exists(editor->filePath()))
        {
            // The new branch does not carry this path; a clean tab with stale content is worse
            // than closing it.
            vanished.append(editor->filePath());
            continue;
        }
        QString error;
        if (!editor->reloadDocument(&error) && failure.isEmpty())
        {
            failure = error;
        }
    }
    if (!vanished.isEmpty())
    {
        editors->closeEditorsUnder(vanished);
    }
    if (!failure.isEmpty())
    {
        notifyWarning(tr("Some open files could not be reloaded: %1").arg(failure));
    }
}

void SuVcsRepositoryController::handleBranches(const SuVcsBranchListResult& result)
{
    if (!mPendingBranchLists.contains(result.id))
    {
        return;
    }
    const BranchPicker picker = mPendingBranchLists.take(result.id);
    const QPointer<QWidget> parent = mBranchParents.take(result.id);

    if (!mService)
    {
        return;
    }
    if (!result.success)
    {
        notifyWarning(tr("Could not list the branches: %1").arg(result.error));
        return;
    }
    if (result.branches.isEmpty())
    {
        notifyInformation(tr("The repository has no branches to choose from."));
        return;
    }

    if (picker == BranchPicker::Switch)
    {
        SuVcsBranchDialog dialog { repositoryLabel(result.root), SuVcsBranchDialog::Mode::Switch,
                                   result.branches, parent.data() };
        if (dialog.exec() != QDialog::Accepted)
        {
            return;
        }
        const QString branch = dialog.selectedRevision();
        if (!branch.isEmpty())
        {
            requestBranchSwitch(result.root, branch, false);
        }
        return;
    }

    const SuVcsIntegrationKind kind = picker == BranchPicker::Merge ? SuVcsIntegrationKind::Merge :
                                                                       SuVcsIntegrationKind::Rebase;
    SuVcsBranchDialog dialog { repositoryLabel(result.root), kind, result.branches, parent.data() };
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    const QString revision = dialog.selectedRevision();
    if (revision.isEmpty())
    {
        return;
    }

    const quint64 id = mService->requestIntegration({ result.root, revision, kind });
    mPendingIntegrations.insert(id);
}

void SuVcsRepositoryController::handleBranchSwitch(const SuVcsBranchSwitchResult& result)
{
    if (!mPendingBranchSwitches.contains(result.id))
    {
        return;
    }
    const QString root = mPendingBranchSwitches.take(result.id);
    if (!result.success)
    {
        if (!result.canceled)
        {
            notifyWarning(tr("Could not switch to %1: %2").arg(result.branch, result.error));
        }
        return;
    }

    reloadEditorsUnder(root);
    notifyInformation(result.create ? tr("Created and switched to branch %1.").arg(result.branch) :
                                      tr("Switched to branch %1.").arg(result.branch));
}

void SuVcsRepositoryController::handleIntegration(const SuVcsIntegrationResult& result)
{
    if (!mPendingIntegrations.remove(result.id))
    {
        return;
    }
    if (!result.success)
    {
        if (!result.canceled)
        {
            notifyWarning(result.kind == SuVcsIntegrationKind::Merge ?
                              tr("Merge failed: %1").arg(result.error) :
                              tr("Rebase failed: %1").arg(result.error));
        }
        return;
    }

    const QString revision = result.revision;
    if (result.conflicts)
    {
        if (result.kind == SuVcsIntegrationKind::Merge)
        {
            notifyWarning(tr("Merging %1 stopped with conflicts. Resolve them in the Changes panel, "
                             "stage the result, then commit to finish the merge.")
                              .arg(revision));
        }
        else
        {
            notifyWarning(tr("Rebasing onto %1 stopped with conflicts. Resolve them in the Changes panel, "
                             "stage the result, then use Vcs > Continue Rebase.")
                              .arg(revision));
        }
        return;
    }

    const QString summary = result.output.isEmpty() ?
                                (result.kind == SuVcsIntegrationKind::Merge ?
                                     tr("Merged %1.").arg(revision) :
                                     tr("Rebased onto %1.").arg(revision)) :
                                summarized(result.output);
    notifyInformation(summary);
}

void SuVcsRepositoryController::continueRebase(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (!root.isEmpty())
    {
        requestMultiStep(dialogParent, root, SuVcsOperation::Rebase, SuVcsMultiStepAction::Continue);
    }
}

void SuVcsRepositoryController::skipRebase(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (!root.isEmpty())
    {
        requestMultiStep(dialogParent, root, SuVcsOperation::Rebase, SuVcsMultiStepAction::Skip);
    }
}

void SuVcsRepositoryController::abortRebase(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (!root.isEmpty())
    {
        requestMultiStep(dialogParent, root, SuVcsOperation::Rebase, SuVcsMultiStepAction::Abort);
    }
}

void SuVcsRepositoryController::abortMerge(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (!root.isEmpty())
    {
        requestMultiStep(dialogParent, root, SuVcsOperation::Merge, SuVcsMultiStepAction::Abort);
    }
}

void SuVcsRepositoryController::continueCommitAction(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (root.isEmpty())
    {
        return;
    }
    const SuVcsOperation operation = operationFor(root);
    if (operation != SuVcsOperation::CherryPick && operation != SuVcsOperation::Revert)
    {
        return;
    }
    requestMultiStep(dialogParent, root, operation, SuVcsMultiStepAction::Continue);
}

void SuVcsRepositoryController::abortCommitAction(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (root.isEmpty())
    {
        return;
    }
    const SuVcsOperation operation = operationFor(root);
    if (operation != SuVcsOperation::CherryPick && operation != SuVcsOperation::Revert)
    {
        return;
    }
    requestMultiStep(dialogParent, root, operation, SuVcsMultiStepAction::Abort);
}

void SuVcsRepositoryController::requestMultiStep(QWidget* dialogParent,
                                                 const QString& root,
                                                 SuVcsOperation operation,
                                                 SuVcsMultiStepAction action)
{
    if (!mService)
    {
        return;
    }
    if (action == SuVcsMultiStepAction::Abort)
    {
        const QString question =
            operation == SuVcsOperation::Merge ?
                tr("Discard the merge in %1? The conflict resolution work is lost.").arg(repositoryLabel(root)) :
            operation == SuVcsOperation::Rebase ?
                tr("Abort the rebase in %1? The repository returns to its pre-rebase state.")
                    .arg(repositoryLabel(root)) :
                tr("Abort the %1 in %2? The repository returns to its previous state.")
                    .arg(operationName(operation).toLower(), repositoryLabel(root));
        if (QMessageBox::question(dialogParent, tr("Abort"), question,
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        {
            return;
        }
    }

    const quint64 id = mService->requestMultiStep({ root, operation, action });
    mPendingMultiSteps.insert(id);
}

void SuVcsRepositoryController::handleMultiStep(const SuVcsMultiStepResult& result)
{
    if (!mPendingMultiSteps.remove(result.id))
    {
        return;
    }
    if (!result.success)
    {
        if (!result.canceled)
        {
            notifyWarning(tr("%1 failed: %2").arg(operationName(result.operation), result.error));
        }
        return;
    }
    if (result.conflicts)
    {
        notifyWarning(tr("The %1 stopped again with conflicts. Resolve and stage the files, then try again.")
                          .arg(operationName(result.operation).toLower()));
        return;
    }

    const QString summary = result.output.isEmpty() ?
                                tr("%1 completed.").arg(operationName(result.operation)) :
                                summarized(result.output);
    notifyInformation(summary);
}

void SuVcsRepositoryController::setDiffContext(QcwPluginManager* plugins, const QString& diffViewType)
{
    mPlugins = plugins;
    mDiffViewType = diffViewType;
}

void SuVcsRepositoryController::openStashes(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (root.isEmpty() || !mService)
    {
        return;
    }
    SuVcsStashDialog dialog { mService, root, dialogParent };
    QObject::connect(&dialog, &SuVcsStashDialog::stashFileDiffRequested, &dialog,
                     [this, dialogParent](const QString& repositoryRoot, const QString& stashCommitId,
                                          const QString& path, const QString& originalPath)
    {
        auto* window = qobject_cast<QcwWindow*>(dialogParent);
        if (!window || !mPlugins || mDiffViewType.isEmpty())
        {
            return;
        }
        const QString base = stashCommitId + QStringLiteral("^");
        SuVcsDiffView::Side left { originalPath.isEmpty() ? path : originalPath,
                                   SuVcsRevision::Commit, base };
        SuVcsDiffView::Side right { path, SuVcsRevision::Commit, stashCommitId };
        SuVcsDiffOpener::open(window, mPlugins, mDiffViewType, repositoryRoot, left, right);
    });
    dialog.exec();
}

void SuVcsRepositoryController::manageTags(QWidget* dialogParent, const QString& contextPath)
{
    const QString root = repositoryRootFor(contextPath);
    if (root.isEmpty() || !mService)
    {
        return;
    }
    SuVcsTagDialog dialog { mService, root, dialogParent };
    dialog.exec();
}

void SuVcsRepositoryController::stashPop(QWidget* dialogParent, const QString& contextPath)
{
    Q_UNUSED(dialogParent)
    const QString root = repositoryRootFor(contextPath);
    if (root.isEmpty() || !mService)
    {
        return;
    }
    SuVcsStashRequest request;
    request.root = root;
    request.action = SuVcsStashAction::Pop;
    request.index = 0;
    const quint64 id = mService->requestStash(request);
    mPendingStashes.insert(id);
}

void SuVcsRepositoryController::handleRemote(const SuVcsRemoteResult& result)
{
    if (!mPendingRemotes.contains(result.id))
    {
        return;
    }
    const SuVcsRemoteOperation operation = mPendingRemotes.take(result.id);
    mBusyRemoteRoots.remove(cleaned(result.root));
    const QString name = operation == SuVcsRemoteOperation::Fetch  ? tr("Fetch") :
                         operation == SuVcsRemoteOperation::Pull   ? tr("Pull") :
                                                                    tr("Push");
    if (!result.success)
    {
        if (!result.canceled)
        {
            notifyWarning(tr("%1 failed: %2").arg(name, result.error));
        }
        return;
    }
    notifyInformation(result.output.isEmpty() ? tr("%1 completed.").arg(name) : summarized(result.output));
}

void SuVcsRepositoryController::handleStash(const SuVcsStashResult& result)
{
    if (!mPendingStashes.remove(result.id))
    {
        return;
    }
    if (!result.success)
    {
        if (!result.canceled)
        {
            notifyWarning(tr("The stash operation failed: %1").arg(result.error));
        }
        return;
    }
    notifyInformation(result.output.isEmpty() ? tr("The stash was applied.") : summarized(result.output));
}

void SuVcsRepositoryController::notifyInformation(const QString& text) const
{
    postNotification(QcwNotification::Level::Information, tr("Vcs"), text);
}

void SuVcsRepositoryController::notifyWarning(const QString& text) const
{
    postNotification(QcwNotification::Level::Warning, tr("Vcs"), text);
}

QString SuVcsRepositoryController::repositoryLabel(const QString& root) const
{
    const QString cleanedRoot = cleaned(root);
    const QString name = QFileInfo { cleanedRoot }.fileName();
    return name.isEmpty() ? cleanedRoot : name;
}

QT_END_NAMESPACE
