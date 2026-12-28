// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsChangesViewCreator.h"

#include "PluginInfo.h"
#include "SuEditorService.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"
#include "SuVcsChangesModel.h"
#include "SuVcsCommitDialog.h"
#include "SuVcsChangesView.h"
#include "SuVcsDiffOpener.h"
#include "SuVcsDiffView.h"
#include "SuVcsService.h"
#include "SuVcsViewTypes.h"

#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwViewCreator.h>
#include <QcwWindow.h>
#include <QcwTreeProxyModel.h>

#include <QTreeView>
#include <QDir>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QFileInfo>
#include <QIcon>
#include <QVariant>

QT_BEGIN_NAMESPACE

QString SuVcsChangesViewCreator::defaultWindowTitle() const
{
    return tr("Changes");
}

QIcon SuVcsChangesViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewChanges);
}

bool SuVcsChangesViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuVcsChangesViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args)

    ensureModel();

    auto* view = new SuVcsChangesView { parent };
    auto* proxyProxy = new QcwTreeProxyModel { view };
    if (!view->setupUi(mModel, proxyProxy, false, true, true) || !view->isReady())
    {
        delete view;
        return nullptr;
    }

    proxyProxy->setDynamicSortFilter(true);
    view->internalView()->sortByColumn(0, Qt::AscendingOrder);

    updateViewError(view);

    // Refresh is a service request, not a view reload: discovery plus every known status.
    connect(view, &SuVcsChangesView::refreshRequested, view, [this]()
    {
        if (mService)
        {
            mService->requestRefreshAll();
        }
    });

    connect(view, &SuVcsChangesView::diffRequested, view,
            [this, view](const QString& repositoryRoot, const QString& path, const QString& originalPath,
                         SuVcsChangesArea area)
    {
        openDiff(view, repositoryRoot, path, originalPath, int(area));
    });

    connect(view, &SuVcsChangesView::stageRequested, view,
            [this](const QString& repositoryRoot, const QStringList& paths)
    {
        if (mService)
        {
            mPendingOperations.insert(mService->requestStage(repositoryRoot, paths));
        }
    });
    connect(view, &SuVcsChangesView::markResolvedRequested, view,
            [this](const QString& repositoryRoot, const QStringList& paths)
    {
        if (mService)
        {
            mPendingResolutions.insert(
                mService->requestResolveConflicts(repositoryRoot, paths, SuVcsConflictResolution::MarkResolved));
        }
    });
    connect(view, &SuVcsChangesView::stageAllRequested, view,
            [this](const QString& repositoryRoot, const QStringList& paths)
    {
        if (mService)
        {
            mPendingOperations.insert(mService->requestStage(repositoryRoot, paths));
        }
    });
    connect(view, &SuVcsChangesView::unstageRequested, view,
            [this](const QString& repositoryRoot, const QStringList& paths)
    {
        if (mService)
        {
            mPendingOperations.insert(mService->requestUnstage(repositoryRoot, paths));
        }
    });
    connect(view, &SuVcsChangesView::revertRequested, view,
            [this, view](const QString& repositoryRoot, const QStringList& paths)
    {
        revert(view, repositoryRoot, paths);
    });
    connect(view, &SuVcsChangesView::revertAllRequested, view,
            [this, view](const QString& repositoryRoot, const QStringList& paths)
    {
        revert(view, repositoryRoot, paths);
    });
    connect(view, &SuVcsChangesView::commitRequested, view, [this, view](const QString& repositoryRoot)
    {
        commit(view, repositoryRoot);
    });

    // The panel owns no editor class. A real file goes to the editor service; a deleted path or
    // an untracked directory would only produce an empty tab, so it becomes a notification.
    connect(view, &SuVcsChangesView::fileActivated, view, [view](const QString& path)
    {
        const QFileInfo info { path };
        if (info.isFile())
        {
            if (auto* editors = SuServices::get<SuEditorService>())
            {
                editors->openFile(view, path);
                return;
            }

            QcwNotification notification;
            notification.level = QcwNotification::Level::Warning;
            notification.title = SuVcsChangesView::tr("Changes");
            notification.text = SuVcsChangesView::tr("The editor service is not available.");
            notificationManager->post(notification);
            return;
        }

        QcwNotification notification;
        notification.level = QcwNotification::Level::Information;
        notification.title = SuVcsChangesView::tr("Changes");
        if (info.exists())
        {
            notification.text =
                SuVcsChangesView::tr("%1 is a directory, not a file.").arg(QDir::toNativeSeparators(path));
        }
        else
        {
            notification.text =
                SuVcsChangesView::tr("The file no longer exists:\n%1").arg(QDir::toNativeSeparators(path));
        }
        notificationManager->post(notification);
    });

    if (mService)
    {
        connect(mService.data(), &SuVcsService::repositoriesChanged, view, [this, view]()
        {
            updateViewError(view);
        });
        connect(mService.data(), &SuVcsService::lastErrorChanged, view, [this, view](const QString&)
        {
            updateViewError(view);
        });
        connect(mService.data(), &SuVcsService::repositoryStatusChanged, view, [this, view](const auto&)
        {
            updateViewError(view);
        });
        connect(mService.data(), &SuVcsService::repositoryRemoved, view, [this, view](const auto&)
        {
            updateViewError(view);
        });
    }

    connect(view, &SuVcsChangesView::stashRequested, view,
            [this, view](const QString& root, const QStringList& absolutePaths)
    {
        if (!mService)
        {
            postNotification(QcwNotification::Level::Warning, tr("Version control is not available."));
            return;
        }
        bool accepted = false;
        const QString message = QInputDialog::getText(view, tr("Stash Selected Files"), tr("Stash message (optional):"),
                                                      QLineEdit::Normal, {}, &accepted);
        if (!accepted)
        {
            return;
        }
        const quint64 id =
            mService->requestStash({ root, SuVcsStashAction::Push, 0, message.trimmed(), true, absolutePaths });
        mPendingStashes.insert(id);
    });

    return view;
}

void SuVcsChangesViewCreator::ensureModel()
{
    if (!mModel)
    {
        mModel = new SuVcsChangesModel { this };
    }
    if (mSubscribed)
    {
        return;
    }

    mService = SuServices::get<SuVcsService>();
    if (!mService)
    {
        // A deployment without the VCS plugin: keep mSubscribed false so a later view creation
        // retries the lookup instead of pinning the model to an absent service.
        return;
    }

    applyServiceSnapshot();
    connect(mService.data(), &SuVcsService::repositoryStatusChanged, mModel, [this](const SuVcsRepositoryStatus& status)
    {
        mModel->setStatus(status);
    });
    connect(mService.data(), &SuVcsService::repositoriesChanged, mModel, [this]()
    {
        applyServiceSnapshot();
    });
    connect(mService.data(), &SuVcsService::repositoryRemoved, mModel, [this](const QString& root)
    {
        mModel->removeRepository(root);
    });
    connect(mService.data(), &QObject::destroyed, this, [this]()
    {
        mSubscribed = false;
        mPendingOperations.clear();
        mPendingCommits.clear();
        mPendingPushes.clear();
        mPendingStashes.clear();
    });
    connect(mService.data(), &SuVcsService::operationFinished, this, [this](const SuVcsOperationResult& result)
    {
        if (!mPendingOperations.remove(result.id))
        {
            return;
        }
        if (!result.success && !result.canceled && !result.error.isEmpty())
        {
            postNotification(QcwNotification::Level::Warning, result.error);
        }
    });
    connect(mService.data(), &SuVcsService::commitFinished, this, [this](const SuVcsCommitResult& result)
    {
        if (!mPendingCommits.contains(result.id))
        {
            return;
        }
        const bool pushAfter = mPendingCommits.take(result.id);
        if (!result.success)
        {
            if (!result.canceled && !result.error.isEmpty())
            {
                postNotification(QcwNotification::Level::Warning, tr("Commit failed: %1").arg(result.error));
            }
            return;
        }
        if (pushAfter)
        {
            // The dialog's "Push after commit" only starts the push after the commit succeeded;
            // its own notification reports the remote result.
            mPendingPushes.insert(mService->requestRemote({ result.root, SuVcsRemoteOperation::Push }));
        }
    });
    connect(mService.data(), &SuVcsService::stashFinished, this, [this](const SuVcsStashResult& result)
    {
        if (!mPendingStashes.remove(result.id))
        {
            return;
        }
        if (result.success)
        {
            postNotification(QcwNotification::Level::Information,
                             result.output.isEmpty() ? tr("Stashed the selected files.") : result.output);
        }
        else if (!result.canceled && !result.error.isEmpty())
        {
            postNotification(QcwNotification::Level::Warning, tr("Stash failed: %1").arg(result.error));
        }
    });
    connect(mService.data(), &SuVcsService::remoteFinished, this, [this](const SuVcsRemoteResult& result)
    {
        if (!mPendingPushes.remove(result.id))
        {
            return;
        }
        if (result.success)
        {
            postNotification(QcwNotification::Level::Information,
                             result.output.isEmpty() ? tr("Pushed.") : result.output);
        }
        else if (!result.canceled && !result.error.isEmpty())
        {
            postNotification(QcwNotification::Level::Warning, tr("Push failed: %1").arg(result.error));
        }
    });
    mSubscribed = true;
}

void SuVcsChangesViewCreator::applyServiceSnapshot()
{
    if (!mModel || !mService)
    {
        return;
    }

    mModel->setRepositories(mService->repositories());
    for (const SuVcsRepositoryStatus& status : mService->repositoryStatuses())
    {
        mModel->setStatus(status);
    }
}

void SuVcsChangesViewCreator::updateViewError(SuVcsChangesView* view) const
{
    if (!view)
    {
        return;
    }
    view->setServiceError(mService ? mService->lastError() : SuVcsChangesView::tr("Version control is not available."));
}

void SuVcsChangesViewCreator::openDiff(SuVcsChangesView* view,
                                       const QString& repositoryRoot,
                                       const QString& absolutePath,
                                       const QString& originalPath,
                                       int area)
{
    if (!view || absolutePath.isEmpty() || repositoryRoot.isEmpty())
    {
        return;
    }

    QcwWindow* window = view->owningWindow();
    if (!window)
    {
        postNotification(QcwNotification::Level::Warning, tr("The Changes panel belongs to no window."));
        return;
    }
    QcwTabFolder* folder = window->sharedFolder();
    if (!folder)
    {
        postNotification(QcwNotification::Level::Warning, tr("The window has no editor area for the diff."));
        return;
    }

    const QString cleanedRoot = QDir::cleanPath(repositoryRoot);

    SuVcsDiffView::Side left;
    SuVcsDiffView::Side right;
    right.path = QDir::cleanPath(absolutePath);
    left.path = right.path;

    const bool conflict = area == int(SuVcsChangesArea::Conflict);
    if (conflict)
    {
        // A conflicted path has no single tracked side: compare the two index stages the user
        // has to reconcile. A missing stage (modify/delete) simply shows an empty side.
        left.revision = SuVcsRevision::Ours;
        right.revision = SuVcsRevision::Theirs;
    }
    else
    {
        const bool staged = area == int(SuVcsChangesArea::Staged);
        // The original path belongs to the rename itself. Once the rename is staged, the index
        // holds the new path, so the unstaged comparison of the same file must read the index at
        // that new path instead of the (now removed) old one.
        bool renamed = false;
        if (mService && !originalPath.isEmpty())
        {
            SuVcsFileStatus status;
            QString statusRoot;
            if (mService->statusForPath(absolutePath, &status, &statusRoot) &&
                QDir::cleanPath(statusRoot) == cleanedRoot)
            {
                const SuVcsChangeKind kind = staged ? status.staged : status.unstaged;
                renamed = kind == SuVcsChangeKind::Renamed || kind == SuVcsChangeKind::Copied;
            }
        }
        if (renamed)
        {
            left.path = QDir::cleanPath(originalPath);
        }

        if (staged)
        {
            // The staged version is what HEAD and the index disagree about.
            left.revision = SuVcsRevision::Head;
            right.revision = SuVcsRevision::Index;
        }
        else
        {
            // The working-tree change is what the index and the file on disk disagree about.
            left.revision = SuVcsRevision::Index;
            right.revision = SuVcsRevision::WorkTree;
        }
    }

    SuVcsDiffOpener::open(window, pluginManager, QString(SuVcsViewTypes::DiffView), cleanedRoot, left, right);
}

void SuVcsChangesViewCreator::revert(SuVcsChangesView* view,
                                     const QString& repositoryRoot,
                                     const QStringList& absolutePaths)
{
    if (!view || repositoryRoot.isEmpty())
    {
        return;
    }
    if (!mService)
    {
        postNotification(QcwNotification::Level::Warning, tr("Version control is not available."));
        return;
    }

    const QString cleanedRoot = QDir::cleanPath(repositoryRoot);
    QStringList revertable;
    for (const QString& path : absolutePaths)
    {
        SuVcsFileStatus status;
        QString statusRoot;
        if (!mService->statusForPath(path, &status, &statusRoot) || QDir::cleanPath(statusRoot) != cleanedRoot ||
            status.conflict || status.staged == SuVcsChangeKind::Added ||
            status.unstaged == SuVcsChangeKind::Untracked ||
            (status.staged == SuVcsChangeKind::Untouched && status.unstaged == SuVcsChangeKind::Untouched))
        {
            continue;
        }
        revertable.append(QDir::cleanPath(path));
    }
    if (revertable.isEmpty())
    {
        postNotification(QcwNotification::Level::Information, tr("No tracked changes were selected to revert."));
        return;
    }

    QStringList names;
    for (const QString& path : std::as_const(revertable))
    {
        if (names.size() >= 10)
        {
            names.append(tr("… and %1 more").arg(revertable.size() - 10));
            break;
        }
        names.append(QFileInfo { path }.fileName());
    }
    QWidget* parent = view->owningWindow() ? static_cast<QWidget*>(view->owningWindow()) : view;
    QMessageBox box { QMessageBox::Warning, tr("Revert Files"),
                      tr("Discard all staged and working-tree changes to %1 file(s)?\n\n%2\n\nThis cannot be undone.")
                          .arg(revertable.size())
                          .arg(names.join(QLatin1Char { '\n' })),
                      QMessageBox::Cancel, parent };
    auto* revertButton = box.addButton(tr("Revert"), QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != revertButton)
    {
        return;
    }

    mPendingOperations.insert(mService->requestRevert(cleanedRoot, revertable));
}

void SuVcsChangesViewCreator::commit(SuVcsChangesView* view, const QString& repositoryRoot)
{
    if (!view || repositoryRoot.isEmpty())
    {
        return;
    }
    if (!mService)
    {
        postNotification(QcwNotification::Level::Warning, tr("Version control is not available."));
        return;
    }

    const QString cleanedRoot = QDir::cleanPath(repositoryRoot);
    QString name;
    int stagedCount = 0;
    bool hasConflicts = false;
    for (const SuVcsRepositoryStatus& status : mService->repositoryStatuses())
    {
        if (QDir::cleanPath(status.root) != cleanedRoot)
        {
            continue;
        }
        name = status.name;
        for (const SuVcsFileStatus& file : status.files)
        {
            if (file.conflict || file.staged == SuVcsChangeKind::Unmerged || file.unstaged == SuVcsChangeKind::Unmerged)
            {
                hasConflicts = true;
            }
            else if (file.hasStagedChange())
            {
                ++stagedCount;
            }
        }
        break;
    }

    if (hasConflicts)
    {
        postNotification(
            QcwNotification::Level::Information,
            tr("Resolve the merge conflicts in %1 before committing.").arg(QDir::toNativeSeparators(cleanedRoot)));
        return;
    }

    if (stagedCount == 0)
    {
        postNotification(QcwNotification::Level::Information,
                         tr("There are no staged changes to commit in %1.").arg(QDir::toNativeSeparators(cleanedRoot)));
        return;
    }

    SuVcsCommitDialog dialog { name, cleanedRoot, stagedCount, view };
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    const QString message = dialog.message().trimmed();
    if (message.isEmpty())
    {
        return;
    }
    const quint64 id = mService->requestCommit({ cleanedRoot, message });
    mPendingCommits.insert(id, dialog.pushAfterCommit());
}

void SuVcsChangesViewCreator::postNotification(QcwNotification::Level level, const QString& text) const
{
    QcwNotification notification;
    notification.level = level;
    notification.title = tr("Changes");
    notification.text = text;
    notificationManager->post(notification);
}

QCW_PLUGIN_IMPLEMENT(SuVcsChangesViewCreator, SuVcsViewTypes::Changes)

QT_END_NAMESPACE
