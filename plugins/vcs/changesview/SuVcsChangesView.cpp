// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsChangesView.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuToolBar.h"
#include "SuVcsChangesModel.h"

#include <QcwTreeProxyModel.h>

#include <QAbstractItemModel>
#include <QAction>
#include <QIcon>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMap>
#include <QMenu>
#include <QModelIndex>
#include <QSet>
#include <QToolBar>
#include <QTreeView>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{

/// Only a rename/copy row owns an old path that still has to travel with the new one. A
/// modified row of a file whose rename is already staged carries the same SuVcsFileStatus
/// original path, but that old path no longer exists in the index or the worktree; passing it
/// to git add makes the whole command fail with "pathspec ... did not match any files".
bool changeMovesPath(SuVcsChangeKind kind)
{
    return kind == SuVcsChangeKind::Renamed || kind == SuVcsChangeKind::Copied;
}

} // namespace

class SuVcsChangesViewPrivate
{
public:
    struct SelectedFile
    {
        QString repositoryRoot;
        QString path;
        QString originalPath;
        SuVcsChangesArea area { SuVcsChangesArea::Unstaged };
        SuVcsChangeKind status { SuVcsChangeKind::Untouched };
        bool directory { false };
    };

    explicit SuVcsChangesViewPrivate(SuVcsChangesView* interface);

    void updateStatus();
    void expandInsertedRows(const QModelIndex& parent, int first, int last);
    void activateIndex(const QModelIndex& proxyIndex);
    QString summaryText() const;

    QList<SelectedFile> selectedFiles() const;
    QString selectedRepositoryRoot() const;
    QStringList repositoryRootsWithRows(SuVcsChangesArea area) const;
    QStringList repositoryRootsWithRevertableRows() const;
    QString revertAllRoot() const;
    QStringList allRevertablePaths(const QString& root) const;
    QString actionRoot(const QStringList& candidates) const;
    QString commitRoot() const;
    QString stageAllRoot() const;
    QStringList allUnstagedPaths(const QString& root) const;
    QStringList stashPaths() const;
    void triggerDiff();
    void triggerOperation(bool unstage);
    void triggerStageAll();
    void triggerStash();
    void triggerMarkResolved();
    void triggerRevert();
    void triggerRevertAll();
    void triggerCommit();
    void updateActionState();

public:
    SuVcsChangesView* owner;
    SuVcsChangesModel* model { nullptr };
    SuToolBar* toolBar { nullptr };
    QAction* refreshAction { nullptr };
    QAction* diffAction { nullptr };
    QAction* stageAction { nullptr };
    QAction* stageAllAction { nullptr };
    QAction* stashAction { nullptr };
    QAction* unstageAction { nullptr };
    QAction* revertAction { nullptr };
    QAction* revertAllAction { nullptr };
    QAction* resolveAction { nullptr };
    QAction* commitAction { nullptr };
    QLabel* statusLabel { nullptr };
    QString serviceError;
    QString statusText;
    bool ready { false };
};

SuVcsChangesViewPrivate::SuVcsChangesViewPrivate(SuVcsChangesView* interface) :
    owner { interface }
{
}

QString SuVcsChangesViewPrivate::summaryText() const
{
    if (!model)
    {
        return serviceError.isEmpty() ? SuVcsChangesView::tr("Version control is not available.") : serviceError;
    }

    const int repositoryCount = model->repositoryCount();
    if (repositoryCount == 0)
    {
        if (!serviceError.isEmpty())
        {
            return serviceError;
        }
        if (model->knownRepositoryCount() == 0)
        {
            return SuVcsChangesView::tr("No repositories. Open a project inside a Git repository.");
        }
        return SuVcsChangesView::tr("No changes.");
    }

    const int changeCount = model->changeCount();
    const auto changes =
        changeCount == 1 ? SuVcsChangesView::tr("1 change") : SuVcsChangesView::tr("%1 changes").arg(changeCount);
    const auto repositories = repositoryCount == 1 ? SuVcsChangesView::tr("1 repository") :
                                                     SuVcsChangesView::tr("%1 repositories").arg(repositoryCount);
    QString text = SuVcsChangesView::tr("%1 in %2").arg(changes, repositories);

    const int conflictCount = model->conflictCount();
    if (conflictCount > 0)
    {
        text += QStringLiteral(" · ") + (conflictCount == 1 ? SuVcsChangesView::tr("1 conflict") :
                                                              SuVcsChangesView::tr("%1 conflicts").arg(conflictCount));
    }

    const QString operation = model->operationSummary();
    if (!operation.isEmpty())
    {
        text += QStringLiteral(" · ") + operation;
    }

    const int errorCount = model->errorCount();
    if (errorCount > 0)
    {
        text += QStringLiteral(" · ") +
                (errorCount == 1 ? SuVcsChangesView::tr("1 error") : SuVcsChangesView::tr("%1 errors").arg(errorCount));
    }

    if (model->truncatedCount() > 0)
    {
        text += QStringLiteral(" · ") + SuVcsChangesView::tr("status truncated");
    }

    return text;
}

void SuVcsChangesViewPrivate::updateStatus()
{
    if (!statusLabel)
    {
        return;
    }

    statusText = summaryText();
    statusLabel->setText(statusText);
    statusLabel->setToolTip(serviceError.isEmpty() ? statusText : serviceError);
}

void SuVcsChangesViewPrivate::expandInsertedRows(const QModelIndex& parent, int first, int last)
{
    auto* view = owner->internalView();
    auto* proxy = owner->proxyModel();
    if (!view || !proxy || !model)
    {
        return;
    }

    for (int row = first; row <= last; ++row)
    {
        const QModelIndex source = model->index(row, 0, parent);
        if (!source.isValid())
        {
            continue;
        }

        const QModelIndex mapped = proxy->mapFromSource(source);
        if (!mapped.isValid())
        {
            continue;
        }

        if (!parent.isValid())
        {
            // A new repository: show its branch and groups right away.
            view->expand(mapped);
            continue;
        }

        if (source.data(SuVcsChangesRoles::IsGroupRole).toBool())
        {
            // A new group follows the user's decision for its repository: a collapsed
            // repository stays collapsed, an expanded one reveals the new group.
            const QModelIndex repository = mapped.parent();
            if (repository.isValid() && view->isExpanded(repository))
            {
                view->expand(mapped);
            }
        }
    }
}

void SuVcsChangesViewPrivate::activateIndex(const QModelIndex& proxyIndex)
{
    if (!proxyIndex.isValid() || proxyIndex.data(SuVcsChangesRoles::IsGroupRole).toBool())
    {
        return;
    }

    const QString path = proxyIndex.data(SuVcsChangesRoles::PathRole).toString();
    if (!path.isEmpty())
    {
        emit owner->fileActivated(path);
    }
}

QList<SuVcsChangesViewPrivate::SelectedFile> SuVcsChangesViewPrivate::selectedFiles() const
{
    QList<SelectedFile> result;
    auto* view = owner->internalView();
    auto* proxy = owner->proxyModel();
    if (!view || !proxy || !model || !view->selectionModel())
    {
        return result;
    }

    QSet<QString> seen;
    for (const QModelIndex& proxyIndex : view->selectionModel()->selectedIndexes())
    {
        if (proxyIndex.column() != 0)
        {
            continue;
        }
        const QModelIndex source = proxy->mapToSource(proxyIndex);
        if (!source.isValid())
        {
            continue;
        }

        const QString path = source.data(SuVcsChangesRoles::PathRole).toString();
        const int area = source.data(SuVcsChangesRoles::AreaRole).toInt();
        if (path.isEmpty() || area < 0 || area > int(SuVcsChangesArea::Unstaged))
        {
            continue;
        }

        SelectedFile file;
        file.repositoryRoot = source.data(SuVcsChangesRoles::RepositoryRootRole).toString();
        file.path = path;
        file.originalPath = source.data(SuVcsChangesRoles::OriginalPathRole).toString();
        file.area = static_cast<SuVcsChangesArea>(area);
        file.status = static_cast<SuVcsChangeKind>(source.data(SuVcsChangesRoles::StatusRole).toInt());
        file.directory = source.data(SuVcsChangesRoles::IsDirectoryRole).toBool();

        // The same file can be one staged and one unstaged row; both are distinct selections.
        const QString key =
            file.repositoryRoot + QLatin1Char { '\n' } + QString::number(area) + QLatin1Char { '\n' } + file.path;
        if (seen.contains(key))
        {
            continue;
        }
        seen.insert(key);
        result.append(file);
    }
    return result;
}

void SuVcsChangesViewPrivate::triggerDiff()
{
    const QList<SelectedFile> files = selectedFiles();
    if (files.size() != 1)
    {
        return;
    }
    const SelectedFile& file = files.first();
    emit owner->diffRequested(file.repositoryRoot, file.path, file.originalPath, file.area);
}

void SuVcsChangesViewPrivate::triggerOperation(bool unstage)
{
    const QList<SelectedFile> files = selectedFiles();
    const SuVcsChangesArea wanted = unstage ? SuVcsChangesArea::Staged : SuVcsChangesArea::Unstaged;

    QMap<QString, QStringList> byRoot;
    for (const SelectedFile& file : files)
    {
        if (file.area != wanted)
        {
            continue;
        }
        QStringList& paths = byRoot[file.repositoryRoot];
        if (!paths.contains(file.path))
        {
            paths.append(file.path);
        }
        // A rename must move both sides of the entry: the old path is part of the same change.
        // Other kinds may inherit a stale original path from a rename already in the index.
        if (changeMovesPath(file.status) && !file.originalPath.isEmpty() && !paths.contains(file.originalPath))
        {
            paths.append(file.originalPath);
        }
    }

    for (auto it = byRoot.cbegin(); it != byRoot.cend(); ++it)
    {
        if (unstage)
        {
            emit owner->unstageRequested(it.key(), it.value());
        }
        else
        {
            emit owner->stageRequested(it.key(), it.value());
        }
    }
}

QString SuVcsChangesViewPrivate::selectedRepositoryRoot() const
{
    auto* view = owner->internalView();
    auto* proxy = owner->proxyModel();
    if (!view || !proxy || !model || !view->selectionModel())
    {
        return {};
    }

    QString root;
    for (const QModelIndex& proxyIndex : view->selectionModel()->selectedIndexes())
    {
        const QModelIndex source = proxy->mapToSource(proxyIndex);
        if (!source.isValid())
        {
            continue;
        }
        const QString rowRoot = source.data(SuVcsChangesRoles::RepositoryRootRole).toString();
        if (rowRoot.isEmpty())
        {
            continue;
        }
        if (root.isEmpty())
        {
            root = rowRoot;
        }
        else if (root != rowRoot)
        {
            return {};
        }
    }
    return root;
}

QStringList SuVcsChangesViewPrivate::repositoryRootsWithRows(SuVcsChangesArea area) const
{
    QStringList roots;
    if (!model)
    {
        return roots;
    }

    for (int repositoryRow = 0; repositoryRow < model->rowCount(QModelIndex {}); ++repositoryRow)
    {
        const QModelIndex repository = model->index(repositoryRow, 0, QModelIndex {});
        const QString root = repository.data(SuVcsChangesRoles::RepositoryRootRole).toString();
        if (root.isEmpty() || roots.contains(root))
        {
            continue;
        }
        for (int groupRow = 0; groupRow < model->rowCount(repository); ++groupRow)
        {
            const QModelIndex group = model->index(groupRow, 0, repository);
            if (group.data(SuVcsChangesRoles::AreaRole).toInt() == int(area) && model->rowCount(group) > 0)
            {
                roots.append(root);
                break;
            }
        }
    }
    return roots;
}

QString SuVcsChangesViewPrivate::actionRoot(const QStringList& candidates) const
{
    const QString selected = selectedRepositoryRoot();
    if (!selected.isEmpty())
    {
        return candidates.contains(selected) ? selected : QString {};
    }
    // Without a selection only an unambiguous repository qualifies; with several candidates
    // the user has to pick one.
    return candidates.size() == 1 ? candidates.first() : QString {};
}

QString SuVcsChangesViewPrivate::commitRoot() const
{
    return actionRoot(repositoryRootsWithRows(SuVcsChangesArea::Staged));
}

QString SuVcsChangesViewPrivate::stageAllRoot() const
{
    return actionRoot(repositoryRootsWithRows(SuVcsChangesArea::Unstaged));
}

QStringList SuVcsChangesViewPrivate::allUnstagedPaths(const QString& root) const
{
    QStringList paths;
    if (!model || root.isEmpty())
    {
        return paths;
    }

    for (int repositoryRow = 0; repositoryRow < model->rowCount(QModelIndex {}); ++repositoryRow)
    {
        const QModelIndex repository = model->index(repositoryRow, 0, QModelIndex {});
        if (repository.data(SuVcsChangesRoles::RepositoryRootRole).toString() != root)
        {
            continue;
        }
        for (int groupRow = 0; groupRow < model->rowCount(repository); ++groupRow)
        {
            const QModelIndex group = model->index(groupRow, 0, repository);
            if (group.data(SuVcsChangesRoles::AreaRole).toInt() != int(SuVcsChangesArea::Unstaged))
            {
                continue;
            }
            for (int fileRow = 0; fileRow < model->rowCount(group); ++fileRow)
            {
                const QModelIndex file = model->index(fileRow, 0, group);
                const QString path = file.data(SuVcsChangesRoles::PathRole).toString();
                if (!path.isEmpty() && !paths.contains(path))
                {
                    paths.append(path);
                }
                const auto status =
                    static_cast<SuVcsChangeKind>(file.data(SuVcsChangesRoles::StatusRole).toInt());
                const QString original = file.data(SuVcsChangesRoles::OriginalPathRole).toString();
                if (changeMovesPath(status) && !original.isEmpty() && !paths.contains(original))
                {
                    paths.append(original);
                }
            }
        }
        break;
    }
    return paths;
}

QStringList SuVcsChangesViewPrivate::stashPaths() const
{
    const QString root = selectedRepositoryRoot();
    if (root.isEmpty())
    {
        return {};
    }
    QStringList paths;
    for (const SelectedFile& file : selectedFiles())
    {
        if (file.repositoryRoot != root || file.directory || file.area == SuVcsChangesArea::Conflict ||
            file.status == SuVcsChangeKind::Unmerged)
        {
            continue;
        }
        if (!paths.contains(file.path))
        {
            paths.append(file.path);
        }
    }
    return paths;
}

void SuVcsChangesViewPrivate::triggerStageAll()
{
    const QString root = stageAllRoot();
    if (root.isEmpty())
    {
        return;
    }
    const QStringList paths = allUnstagedPaths(root);
    if (!paths.isEmpty())
    {
        emit owner->stageAllRequested(root, paths);
    }
}

void SuVcsChangesViewPrivate::triggerRevert()
{
    const QList<SelectedFile> files = selectedFiles();
    QMap<QString, QStringList> byRoot;
    for (const SelectedFile& file : files)
    {
        if (file.directory || file.area == SuVcsChangesArea::Conflict || file.status == SuVcsChangeKind::Untracked ||
            file.status == SuVcsChangeKind::Added)
        {
            continue;
        }
        QStringList& paths = byRoot[file.repositoryRoot];
        if (!paths.contains(file.path))
        {
            paths.append(file.path);
        }
    }
    for (auto it = byRoot.cbegin(); it != byRoot.cend(); ++it)
    {
        emit owner->revertRequested(it.key(), it.value());
    }
}

QStringList SuVcsChangesViewPrivate::repositoryRootsWithRevertableRows() const
{
    QStringList roots;
    if (!model)
    {
        return roots;
    }
    for (int repositoryRow = 0; repositoryRow < model->rowCount(QModelIndex {}); ++repositoryRow)
    {
        const QModelIndex repository = model->index(repositoryRow, 0, QModelIndex {});
        const QString root = repository.data(SuVcsChangesRoles::RepositoryRootRole).toString();
        if (root.isEmpty() || roots.contains(root))
        {
            continue;
        }
        bool found = false;
        for (int groupRow = 0; groupRow < model->rowCount(repository) && !found; ++groupRow)
        {
            const QModelIndex group = model->index(groupRow, 0, repository);
            const int area = group.data(SuVcsChangesRoles::AreaRole).toInt();
            if (area != int(SuVcsChangesArea::Staged) && area != int(SuVcsChangesArea::Unstaged))
            {
                continue;
            }
            for (int fileRow = 0; fileRow < model->rowCount(group); ++fileRow)
            {
                const QModelIndex file = model->index(fileRow, 0, group);
                const auto status = static_cast<SuVcsChangeKind>(file.data(SuVcsChangesRoles::StatusRole).toInt());
                if (!file.data(SuVcsChangesRoles::IsDirectoryRole).toBool() && status != SuVcsChangeKind::Added &&
                    status != SuVcsChangeKind::Untracked && status != SuVcsChangeKind::Untouched &&
                    status != SuVcsChangeKind::Unmerged)
                {
                    found = true;
                    break;
                }
            }
        }
        if (found)
        {
            roots.append(root);
        }
    }
    return roots;
}

QString SuVcsChangesViewPrivate::revertAllRoot() const
{
    return actionRoot(repositoryRootsWithRevertableRows());
}

QStringList SuVcsChangesViewPrivate::allRevertablePaths(const QString& root) const
{
    QStringList paths;
    if (!model || root.isEmpty())
    {
        return paths;
    }
    for (int repositoryRow = 0; repositoryRow < model->rowCount(QModelIndex {}); ++repositoryRow)
    {
        const QModelIndex repository = model->index(repositoryRow, 0, QModelIndex {});
        if (repository.data(SuVcsChangesRoles::RepositoryRootRole).toString() != root)
        {
            continue;
        }
        for (int groupRow = 0; groupRow < model->rowCount(repository); ++groupRow)
        {
            const QModelIndex group = model->index(groupRow, 0, repository);
            const int area = group.data(SuVcsChangesRoles::AreaRole).toInt();
            if (area != int(SuVcsChangesArea::Staged) && area != int(SuVcsChangesArea::Unstaged))
            {
                continue;
            }
            for (int fileRow = 0; fileRow < model->rowCount(group); ++fileRow)
            {
                const QModelIndex file = model->index(fileRow, 0, group);
                const auto status = static_cast<SuVcsChangeKind>(file.data(SuVcsChangesRoles::StatusRole).toInt());
                if (file.data(SuVcsChangesRoles::IsDirectoryRole).toBool() || status == SuVcsChangeKind::Added ||
                    status == SuVcsChangeKind::Untracked || status == SuVcsChangeKind::Untouched ||
                    status == SuVcsChangeKind::Unmerged)
                {
                    continue;
                }
                const QString path = file.data(SuVcsChangesRoles::PathRole).toString();
                if (!path.isEmpty() && !paths.contains(path))
                {
                    paths.append(path);
                }
            }
        }
        break;
    }
    return paths;
}

void SuVcsChangesViewPrivate::triggerRevertAll()
{
    const QString root = revertAllRoot();
    if (root.isEmpty())
    {
        return;
    }
    const QStringList paths = allRevertablePaths(root);
    if (!paths.isEmpty())
    {
        emit owner->revertAllRequested(root, paths);
    }
}

void SuVcsChangesViewPrivate::triggerStash()
{
    const QString root = selectedRepositoryRoot();
    const QStringList paths = stashPaths();
    if (root.isEmpty() || paths.isEmpty())
    {
        return;
    }
    emit owner->stashRequested(root, paths);
}

void SuVcsChangesViewPrivate::triggerMarkResolved()
{
    const QList<SelectedFile> files = selectedFiles();
    QMap<QString, QStringList> byRoot;
    for (const SelectedFile& file : files)
    {
        if (file.area != SuVcsChangesArea::Conflict || file.path.isEmpty())
        {
            continue;
        }
        QStringList& paths = byRoot[file.repositoryRoot];
        if (!paths.contains(file.path))
        {
            paths.append(file.path);
        }
    }

    for (auto it = byRoot.cbegin(); it != byRoot.cend(); ++it)
    {
        emit owner->markResolvedRequested(it.key(), it.value());
    }
}

void SuVcsChangesViewPrivate::triggerCommit()
{
    const QString root = commitRoot();
    if (!root.isEmpty())
    {
        emit owner->commitRequested(root);
    }
}

void SuVcsChangesViewPrivate::updateActionState()
{
    const QList<SelectedFile> files = selectedFiles();
    bool canDiff = false;
    bool canStage = false;
    bool canUnstage = false;
    for (const SelectedFile& file : files)
    {
        // A conflict row is reported so the creator can explain that V2 does not compare it.
        if (files.size() == 1 && !file.directory)
        {
            canDiff = true;
        }
        if (file.area == SuVcsChangesArea::Unstaged)
        {
            canStage = true;
        }
        else if (file.area == SuVcsChangesArea::Staged)
        {
            canUnstage = true;
        }
    }

    if (diffAction)
    {
        diffAction->setEnabled(canDiff);
    }
    if (stageAction)
    {
        stageAction->setEnabled(canStage);
    }
    if (stageAllAction)
    {
        stageAllAction->setEnabled(!stageAllRoot().isEmpty());
    }
    if (revertAction)
    {
        bool canRevert = false;
        for (const SelectedFile& file : files)
        {
            if (!file.directory && file.area != SuVcsChangesArea::Conflict &&
                file.status != SuVcsChangeKind::Untracked && file.status != SuVcsChangeKind::Added)
            {
                canRevert = true;
                break;
            }
        }
        revertAction->setEnabled(canRevert);
    }
    if (revertAllAction)
    {
        revertAllAction->setEnabled(!revertAllRoot().isEmpty());
    }
    if (resolveAction)
    {
        bool canResolve = false;
        for (const SelectedFile& file : files)
        {
            if (file.area == SuVcsChangesArea::Conflict)
            {
                canResolve = true;
                break;
            }
        }
        resolveAction->setEnabled(canResolve);
    }
    if (unstageAction)
    {
        unstageAction->setEnabled(canUnstage);
    }
    if (stashAction)
    {
        stashAction->setEnabled(!stashPaths().isEmpty());
    }
    if (commitAction)
    {
        commitAction->setEnabled(!commitRoot().isEmpty());
    }
}

// -----------------------------------------------------------------------------

SuVcsChangesView::SuVcsChangesView(QWidget* parent) :
    SuTreeView { parent }, impl { new SuVcsChangesViewPrivate { this } }
{
    setWindowTitle(tr("Changes"));
    setAccessibleName(tr("Changes panel"));
    setAccessibleDescription(tr("Working-tree changes grouped by repository. Double-click a file to open it."));
}

SuVcsChangesView::~SuVcsChangesView()
{
    delete impl;
}

bool SuVcsChangesView::isReady() const
{
    return impl->ready;
}

QString SuVcsChangesView::currentRepositoryRoot() const
{
    return impl ? impl->selectedRepositoryRoot() : QString {};
}

void SuVcsChangesView::setServiceError(const QString& error)
{
    if (impl->serviceError == error)
    {
        return;
    }
    impl->serviceError = error;
    impl->updateStatus();
}

QToolBar* SuVcsChangesView::topRightToolBar() const
{
    return impl ? impl->toolBar : nullptr;
}

void SuVcsChangesView::prepareExtraActions()
{
    QMenu* menu = contextMenu();
    if (!menu)
    {
        return;
    }
    menu->addAction(impl->diffAction);
    menu->addAction(impl->stageAction);
    menu->addAction(impl->stageAllAction);
    menu->addAction(impl->stashAction);
    menu->addAction(impl->unstageAction);
    menu->addAction(impl->revertAction);
    menu->addAction(impl->revertAllAction);
    menu->addAction(impl->resolveAction);
    menu->addSeparator();
    menu->addAction(impl->commitAction);
}

void SuVcsChangesView::updateActionsState()
{
    SuTreeView::updateActionsState();
    impl->updateActionState();
}

bool SuVcsChangesView::postSetupUi()
{
    impl->model = qobject_cast<SuVcsChangesModel*>(sourceModel());
    auto* view = internalView();
    if (!view || !impl->model)
    {
        return false;
    }

    impl->toolBar = new SuToolBar { this };
    impl->toolBar->setObjectName(QStringLiteral("changesToolBar"));
    impl->toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    impl->toolBar->setMovable(false);
    impl->toolBar->setFloatable(false);

    impl->refreshAction = new QAction { tr("Refresh"), this };
    impl->refreshAction->setObjectName(QStringLiteral("changesRefresh"));
    impl->refreshAction->setIcon(SuIcons::icon(SuIconNames::Refresh));
    impl->refreshAction->setToolTip(tr("Refresh changes"));
    connect(impl->refreshAction, &QAction::triggered, this, &SuVcsChangesView::refreshRequested);
    impl->toolBar->addAction(impl->refreshAction);

    impl->toolBar->addSeparator();

    impl->diffAction = new QAction { tr("Open Diff"), this };
    impl->diffAction->setObjectName(QStringLiteral("changesDiff"));
    impl->diffAction->setIcon(SuIcons::icon(SuIconNames::Diff));
    impl->diffAction->setEnabled(false);
    connect(impl->diffAction, &QAction::triggered, this, [this]()
    {
        impl->triggerDiff();
    });
    impl->toolBar->addAction(impl->diffAction);

    impl->stageAction = new QAction { tr("Stage"), this };
    impl->stageAction->setObjectName(QStringLiteral("changesStage"));
    impl->stageAction->setIcon(SuIcons::icon(SuIconNames::Add));
    impl->stageAction->setEnabled(false);
    connect(impl->stageAction, &QAction::triggered, this, [this]()
    {
        impl->triggerOperation(false);
    });
    impl->toolBar->addAction(impl->stageAction);

    impl->stageAllAction = new QAction { tr("Stage All"), this };
    impl->stageAllAction->setObjectName(QStringLiteral("changesStageAll"));
    impl->stageAllAction->setIcon(SuIcons::icon(SuIconNames::CheckAll));
    impl->stageAllAction->setEnabled(false);
    connect(impl->stageAllAction, &QAction::triggered, this, [this]()
    {
        impl->triggerStageAll();
    });
    impl->toolBar->addAction(impl->stageAllAction);

    impl->stashAction = new QAction { tr("Stash Selected..."), this };
    impl->stashAction->setObjectName(QStringLiteral("changesStashSelected"));
    impl->stashAction->setIcon(SuIcons::icon(SuIconNames::GitStash));
    impl->stashAction->setEnabled(false);
    connect(impl->stashAction, &QAction::triggered, this, [this]()
    {
        impl->triggerStash();
    });
    impl->toolBar->addAction(impl->stashAction);

    impl->unstageAction = new QAction { tr("Unstage"), this };
    impl->unstageAction->setObjectName(QStringLiteral("changesUnstage"));
    impl->unstageAction->setIcon(SuIcons::icon(SuIconNames::Remove));
    impl->unstageAction->setEnabled(false);
    connect(impl->unstageAction, &QAction::triggered, this, [this]()
    {
        impl->triggerOperation(true);
    });
    impl->toolBar->addAction(impl->unstageAction);

    impl->revertAction = new QAction { tr("Revert..."), this };
    impl->revertAction->setObjectName(QStringLiteral("changesRevert"));
    impl->revertAction->setIcon(SuIcons::icon(SuIconNames::Undo));
    impl->revertAction->setEnabled(false);
    connect(impl->revertAction, &QAction::triggered, this, [this]()
    {
        impl->triggerRevert();
    });
    impl->toolBar->addAction(impl->revertAction);

    impl->revertAllAction = new QAction { tr("Revert All..."), this };
    impl->revertAllAction->setObjectName(QStringLiteral("changesRevertAll"));
    impl->revertAllAction->setIcon(SuIcons::icon(SuIconNames::Undo));
    impl->revertAllAction->setEnabled(false);
    connect(impl->revertAllAction, &QAction::triggered, this, [this]()
    {
        impl->triggerRevertAll();
    });
    impl->toolBar->addAction(impl->revertAllAction);

    impl->resolveAction = new QAction { tr("Mark Resolved"), this };
    impl->resolveAction->setObjectName(QStringLiteral("changesMarkResolved"));
    impl->resolveAction->setIcon(SuIcons::icon(SuIconNames::Check));
    impl->resolveAction->setEnabled(false);
    connect(impl->resolveAction, &QAction::triggered, this, [this]()
    {
        impl->triggerMarkResolved();
    });
    impl->toolBar->addAction(impl->resolveAction);

    impl->toolBar->addSeparator();

    impl->commitAction = new QAction { tr("Commit..."), this };
    impl->commitAction->setObjectName(QStringLiteral("changesCommit"));
    impl->commitAction->setIcon(SuIcons::icon(SuIconNames::GitCommit));
    impl->commitAction->setEnabled(false);
    connect(impl->commitAction, &QAction::triggered, this, [this]()
    {
        impl->triggerCommit();
    });
    impl->toolBar->addAction(impl->commitAction);

    view->setHeaderHidden(true);
    view->setUniformRowHeights(true);
    view->setAccessibleName(tr("Changes list"));
    view->setAccessibleDescription(tr("Double-click a changed file to open it."));

    impl->statusLabel = new QLabel { this };
    impl->statusLabel->setObjectName(QStringLiteral("changesStatus"));
    impl->statusLabel->setContentsMargins(6, 3, 6, 3);
    impl->statusLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    impl->statusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (auto* layout = mainLayout())
    {
        // Like Search Results, the status summary is the first row of the panel: it stays
        // visible above the filter bar and the tree instead of competing with the bottom edge.
        layout->insertWidget(0, impl->statusLabel);
    }

    connect(view, &QTreeView::activated, this, [this](const QModelIndex& index)
    {
        impl->activateIndex(index);
    });
    connect(impl->model, &SuVcsChangesModel::changed, this, [this]()
    {
        impl->updateStatus();
        impl->updateActionState();
    });
    connect(impl->model, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex& parent, int first, int last)
    {
        impl->expandInsertedRows(parent, first, last);
    });

    // Seeded statuses are already in the model when the creator builds the view; expand the
    // repository and group rows once so the panel opens on files, not on collapsed branches.
    view->expandToDepth(1);
    internalView()->setSortingEnabled(false);
    if (auto* proxy = proxyModel())
    {
        proxy->setDynamicSortFilter(true);
    }
    impl->updateStatus();
    impl->ready = true;
    return true;
}

void SuVcsChangesView::retranslateUi()
{
    SuTreeView::retranslateUi();

    if (impl->refreshAction)
    {
        impl->refreshAction->setText(tr("Refresh"));
        impl->refreshAction->setToolTip(tr("Refresh changes"));
    }
    if (impl->diffAction)
    {
        impl->diffAction->setText(tr("Open Diff"));
        impl->diffAction->setToolTip(tr("Compare this file"));
        impl->diffAction->setStatusTip(tr("Open the file's two versions in a diff view"));
    }
    if (impl->stageAction)
    {
        impl->stageAction->setText(tr("Stage"));
        impl->stageAction->setToolTip(tr("Stage the selected files"));
        impl->stageAction->setStatusTip(tr("Add the selected working-tree changes to the staging area"));
    }
    if (impl->stageAllAction)
    {
        impl->stageAllAction->setText(tr("Stage All"));
        impl->stageAllAction->setToolTip(tr("Stage all changes in the repository"));
        impl->stageAllAction->setStatusTip(tr("Add every working-tree change of one repository to the staging area"));
    }
    if (impl->revertAction)
    {
        impl->revertAction->setText(tr("Revert..."));
        impl->revertAction->setToolTip(tr("Discard the selected files' staged and working-tree changes"));
        impl->revertAction->setStatusTip(tr("Restore the selected files from HEAD (asks first)"));
    }
    if (impl->revertAllAction)
    {
        impl->revertAllAction->setText(tr("Revert All..."));
        impl->revertAllAction->setToolTip(tr("Discard every tracked change of the repository"));
        impl->revertAllAction->setStatusTip(tr("Restore every tracked file of the repository from HEAD (asks first)"));
    }
    if (impl->stashAction)
    {
        impl->stashAction->setText(tr("Stash Selected..."));
    }
    if (impl->resolveAction)
    {
        impl->resolveAction->setText(tr("Mark Resolved"));
        impl->resolveAction->setToolTip(tr("Mark the selected conflicts as resolved"));
        impl->resolveAction->setStatusTip(tr("Stage the working-tree content of the selected conflicts"));
    }
    if (impl->unstageAction)
    {
        impl->unstageAction->setText(tr("Unstage"));
        impl->unstageAction->setToolTip(tr("Unstage the selected files"));
        impl->unstageAction->setStatusTip(tr("Remove the selected files from the staging area"));
    }
    if (impl->commitAction)
    {
        impl->commitAction->setText(tr("Commit..."));
        impl->commitAction->setToolTip(tr("Commit the staged changes"));
        impl->commitAction->setStatusTip(tr("Write a commit message and commit one repository's staged changes"));
    }
    impl->updateStatus();
}

QT_END_NAMESPACE
