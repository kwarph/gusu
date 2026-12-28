// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuVcsChangesView: filter, Refresh, activation, status line and empty/error states.

#include "SuVcsChangesModel.h"
#include "SuVcsChangesView.h"

#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QLabel>
#include <QLayout>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QMenu>
#include <QSplitter>
#include <QSortFilterProxyModel>
#include <QTextStream>
#include <QTranslator>
#include <QToolBar>
#include <QTreeView>
#include <QcwTreeProxyModel.h>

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

QString changesStatusText(const SuVcsChangesView& view)
{
    QLabel* label = view.findChild<QLabel*>(QStringLiteral("changesStatus"));
    return label ? label->text() : QString {};
}

QAction* changesStashAction(const SuVcsChangesView& view)
{
    return view.findChild<QAction*>(QStringLiteral("changesStashSelected"));
}

SuVcsFileStatus file(const QString& path,
                     SuVcsChangeKind staged = SuVcsChangeKind::Untouched,
                     SuVcsChangeKind unstaged = SuVcsChangeKind::Untouched,
                     const QString& originalPath = {},
                     bool conflict = false,
                     bool directory = false)
{
    SuVcsFileStatus status;
    status.path = path;
    status.originalPath = originalPath;
    status.staged = staged;
    status.unstaged = unstaged;
    status.conflict = conflict;
    status.directory = directory;
    return status;
}

SuVcsRepositoryStatus status(const QString& root, const QString& name, const QList<SuVcsFileStatus>& files = {})
{
    SuVcsRepositoryStatus value;
    value.root = root;
    value.name = name;
    value.metadataDir = QDir { root }.filePath(QStringLiteral(".git"));
    value.branch = QStringLiteral("main");
    value.files = files;
    return value;
}

QModelIndex sourceIndexForPath(const SuVcsChangesModel& model, const QString& path)
{
    const auto search = [&](const QModelIndex& parent, auto&& self) -> QModelIndex
    {
        for (int row = 0; row < model.rowCount(parent); ++row)
        {
            const QModelIndex index = model.index(row, 0, parent);
            if (QDir::cleanPath(index.data(SuVcsChangesRoles::PathRole).toString()) == QDir::cleanPath(path))
            {
                return index;
            }
            if (const QModelIndex child = self(index, self); child.isValid())
            {
                return child;
            }
        }
        return {};
    };
    return search(QModelIndex {}, search);
}

void collectVisiblePaths(const QAbstractItemModel& model, const QModelIndex& parent, QStringList& paths)
{
    for (int row = 0; row < model.rowCount(parent); ++row)
    {
        const QModelIndex index = model.index(row, 0, parent);
        const QString path = index.data(SuVcsChangesRoles::PathRole).toString();
        if (!path.isEmpty())
        {
            paths.append(QDir::cleanPath(path));
        }
        collectVisiblePaths(model, index, paths);
    }
}

QModelIndex sourceIndexForFileInArea(const SuVcsChangesModel& model, const QString& path, SuVcsChangesArea area)
{
    const auto search = [&](const QModelIndex& parent, auto&& self) -> QModelIndex
    {
        for (int row = 0; row < model.rowCount(parent); ++row)
        {
            const QModelIndex index = model.index(row, 0, parent);
            if (QDir::cleanPath(index.data(SuVcsChangesRoles::PathRole).toString()) == QDir::cleanPath(path) &&
                index.data(SuVcsChangesRoles::AreaRole).toInt() == int(area))
            {
                return index;
            }
            if (const QModelIndex child = self(index, self); child.isValid())
            {
                return child;
            }
        }
        return {};
    };
    return search(QModelIndex {}, search);
}

QModelIndex groupIndex(const SuVcsChangesModel& model, SuVcsChangesArea area)
{
    const QModelIndex repository = model.index(0, 0);
    for (int row = 0; row < model.rowCount(repository); ++row)
    {
        const QModelIndex index = model.index(row, 0, repository);
        if (index.data(SuVcsChangesRoles::AreaRole).toInt() == int(area))
        {
            return index;
        }
    }
    return {};
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-changes-view-test"));

    const QString root = QDir { QStringLiteral("/work/gusu") }.absolutePath();
    const QString mainPath = QDir { root }.absoluteFilePath(QStringLiteral("src/main.cpp"));
    const QString untrackedPath = QDir { root }.absoluteFilePath(QStringLiteral("build-untracked"));

    SuVcsChangesModel model;
    SuVcsRepositoryStatus snapshot = status(root, QStringLiteral("gusu"));
    snapshot.files = {
        file(QStringLiteral("src/main.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified),
        file(QStringLiteral("src/new.cpp"), SuVcsChangeKind::Added),
        file(QStringLiteral("src/both.cpp"), SuVcsChangeKind::Modified, SuVcsChangeKind::Modified),
        file(QStringLiteral("build-untracked"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Untracked, {}, false,
             true),
        file(QStringLiteral("src/merge.cpp"), SuVcsChangeKind::Unmerged, SuVcsChangeKind::Unmerged, {}, true),
    };
    model.setStatus(snapshot);

    QcwTreeProxyModel viewProxy;
    SuVcsChangesView view;
    const bool installed = view.setupUi(&model, &viewProxy, false, true, true);
    check(installed && view.isReady(), QStringLiteral("the view installs its model pair"));
    check(qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->sourceModel() == &model,
          QStringLiteral("the view presents the shared model"));
    check(view.internalView()->isHeaderHidden(), QStringLiteral("the changes tree hides its header"));
    check(!view.internalView()->isSortingEnabled(), QStringLiteral("sorting stays off"));
    const QModelIndex rootProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(model.index(0, 0));
    check(rootProxy.isValid() && view.internalView()->isExpanded(rootProxy),
          QStringLiteral("the seeded repository opens expanded"));
    const QModelIndex conflictProxy = qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())
                                          ->mapFromSource(groupIndex(model, SuVcsChangesArea::Conflict));
    check(conflictProxy.isValid() && view.internalView()->isExpanded(conflictProxy),
          QStringLiteral("the seeded groups open expanded"));
    check(changesStatusText(view) == QStringLiteral("4 changes in 1 repository · 1 conflict"),
          QStringLiteral("the status line counts changes, repositories and conflicts"));

    snapshot.operation = SuVcsOperation::Merge;
    model.setStatus(snapshot);
    check(changesStatusText(view) == QStringLiteral("4 changes in 1 repository · 1 conflict · Merge in progress"),
          QStringLiteral("the status line shows the merge in progress; got: %1").arg(changesStatusText(view)));
    snapshot.operation = SuVcsOperation::None;
    model.setStatus(snapshot);
    const auto* statusLabel = view.findChild<QLabel*>(QStringLiteral("changesStatus"));
    check(statusLabel != nullptr && statusLabel->text() == changesStatusText(view),
          QStringLiteral("the status line widget shows the same text"));
    auto* splitter = view.findChild<QSplitter*>(QStringLiteral("splitter"));
    const int statusIndex = view.layout() ? view.layout()->indexOf(statusLabel) : -1;
    const int treeIndex = view.layout() && splitter ? view.layout()->indexOf(splitter) : -1;
    check(statusIndex == 0 && treeIndex > 0,
          QStringLiteral("the status line is the first row, above the filter bar and tree"));

    QToolBar* toolbar = view.topRightToolBar();
    auto* refresh = view.findChild<QAction*>(QStringLiteral("changesRefresh"));
    check(toolbar != nullptr && refresh != nullptr && toolbar->actions().contains(refresh),
          QStringLiteral("the top-right toolbar carries Refresh"));
    check(refresh != nullptr && !refresh->icon().isNull(), QStringLiteral("Refresh has an icon"));

    int refreshRequests = 0;
    QObject::connect(&view, &SuVcsChangesView::refreshRequested, &view, [&refreshRequests]()
    {
        ++refreshRequests;
    });
    if (refresh)
    {
        refresh->trigger();
    }
    check(refreshRequests == 1, QStringLiteral("Refresh emits refreshRequested once"));

    QString activatedPath;
    int activations = 0;
    QObject::connect(&view, &SuVcsChangesView::fileActivated, &view, [&](const QString& path)
    {
        activatedPath = path;
        ++activations;
    });

    const QModelIndex mainSource = sourceIndexForPath(model, mainPath);
    check(mainSource.isValid(), QStringLiteral("the modification row exists"));
    const QModelIndex mainProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(mainSource);
    check(mainProxy.isValid(), QStringLiteral("the modification row maps into the proxy"));
    emit view.internalView()->activated(mainProxy);
    check(activations == 1 && QDir::cleanPath(activatedPath) == QDir::cleanPath(mainPath),
          QStringLiteral("activating a file row reports its absolute path"));

    const QModelIndex conflictGroup = groupIndex(model, SuVcsChangesArea::Conflict);
    const QModelIndex activatedConflictProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(conflictGroup);
    emit view.internalView()->activated(activatedConflictProxy);
    check(activations == 1, QStringLiteral("activating a group row reports nothing"));

    const QModelIndex untrackedSource = sourceIndexForPath(model, untrackedPath);
    const QModelIndex untrackedProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(untrackedSource);
    emit view.internalView()->activated(untrackedProxy);
    check(activations == 2 && QDir::cleanPath(activatedPath) == QDir::cleanPath(untrackedPath),
          QStringLiteral("an untracked directory row is still reported to the creator"));

    // --- Diff / stage / unstage entries -----------------------------------------------------
    auto* diffAction = view.findChild<QAction*>(QStringLiteral("changesDiff"));
    auto* stageAction = view.findChild<QAction*>(QStringLiteral("changesStage"));
    auto* unstageAction = view.findChild<QAction*>(QStringLiteral("changesUnstage"));
    check(diffAction != nullptr && stageAction != nullptr && unstageAction != nullptr,
          QStringLiteral("the panel contributes Open Diff, Stage and Unstage"));
    check(toolbar != nullptr && diffAction != nullptr && stageAction != nullptr && unstageAction != nullptr &&
              toolbar->actions().contains(diffAction) && toolbar->actions().contains(stageAction) &&
              toolbar->actions().contains(unstageAction),
          QStringLiteral("the top-right toolbar carries the three actions"));
    check(diffAction != nullptr && !diffAction->icon().isNull() && stageAction != nullptr &&
              !stageAction->icon().isNull() && unstageAction != nullptr && !unstageAction->icon().isNull(),
          QStringLiteral("the three actions have icons"));
    check(diffAction != nullptr && !diffAction->isEnabled() && stageAction != nullptr && !stageAction->isEnabled() &&
              unstageAction != nullptr && !unstageAction->isEnabled(),
          QStringLiteral("the three actions start disabled without a file selection"));
    QMenu* menu = view.findChild<QMenu*>();
    check(menu != nullptr && diffAction != nullptr && menu->actions().contains(diffAction) && stageAction != nullptr &&
              menu->actions().contains(unstageAction),
          QStringLiteral("the context menu offers the same actions"));

    auto* selection = view.internalView()->selectionModel();
    check(selection != nullptr, QStringLiteral("the view has a selection model"));
    const QModelIndex mainUnstaged = sourceIndexForFileInArea(model, mainPath, SuVcsChangesArea::Unstaged);
    check(mainUnstaged.isValid(), QStringLiteral("the working-tree row of main.cpp exists"));
    const QModelIndex mainUnstagedProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(mainUnstaged);
    if (selection)
    {
        selection->select(mainUnstagedProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }

    QString diffRoot;
    QString diffPath;
    QString diffOriginal;
    int diffArea = -1;
    QObject::connect(
        &view, &SuVcsChangesView::diffRequested, &view,
        [&](const QString& repositoryRoot, const QString& path, const QString& originalPath, SuVcsChangesArea area)
    {
        diffRoot = repositoryRoot;
        diffPath = path;
        diffOriginal = originalPath;
        diffArea = int(area);
    });
    check(diffAction != nullptr && diffAction->isEnabled() && stageAction != nullptr && stageAction->isEnabled() &&
              unstageAction != nullptr && !unstageAction->isEnabled(),
          QStringLiteral("an unstaged row enables Open Diff and Stage only"));
    if (diffAction)
    {
        diffAction->trigger();
    }
    check(diffArea == int(SuVcsChangesArea::Unstaged) && QDir::cleanPath(diffPath) == QDir::cleanPath(mainPath) &&
              QDir::cleanPath(diffRoot) == QDir::cleanPath(root),
          QStringLiteral("Open Diff reports the row's root, path and group"));

    QString stageRoot;
    QStringList stagePaths;
    QObject::connect(&view, &SuVcsChangesView::stageRequested, &view,
                     [&](const QString& repositoryRoot, const QStringList& paths)
    {
        stageRoot = repositoryRoot;
        stagePaths = paths;
    });
    if (stageAction)
    {
        stageAction->trigger();
    }
    check(QDir::cleanPath(stageRoot) == QDir::cleanPath(root) && stagePaths.size() == 1 &&
              QDir::cleanPath(stagePaths.first()) == QDir::cleanPath(mainPath),
          QStringLiteral("Stage reports the selected working-tree path"));

    // A staged row offers Unstage, not Stage.
    const QString stagedPath = QDir { root }.absoluteFilePath(QStringLiteral("src/new.cpp"));
    const QModelIndex stagedRow = sourceIndexForFileInArea(model, stagedPath, SuVcsChangesArea::Staged);
    check(stagedRow.isValid(), QStringLiteral("the staged row of src/new.cpp exists"));
    const QModelIndex stagedProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(stagedRow);
    if (selection)
    {
        selection->select(stagedProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(unstageAction != nullptr && unstageAction->isEnabled() && stageAction != nullptr && !stageAction->isEnabled(),
          QStringLiteral("a staged row enables Unstage only"));
    QString unstageRoot;
    QStringList unstagePaths;
    QObject::connect(&view, &SuVcsChangesView::unstageRequested, &view,
                     [&](const QString& repositoryRoot, const QStringList& paths)
    {
        unstageRoot = repositoryRoot;
        unstagePaths = paths;
    });
    if (unstageAction)
    {
        unstageAction->trigger();
    }
    check(QDir::cleanPath(unstageRoot) == QDir::cleanPath(root) && unstagePaths.size() == 1 &&
              QDir::cleanPath(unstagePaths.first()) == QDir::cleanPath(stagedPath),
          QStringLiteral("Unstage reports the selected staged path"));

    // Stash Selected... applies to the selected files of one repository.
    if (selection)
    {
        selection->select(mainUnstagedProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    auto* stashSelected = changesStashAction(view);
    check(stashSelected != nullptr && stashSelected->isEnabled(),
          QStringLiteral("a working-tree row enables Stash Selected"));
    QString stashRoot;
    QStringList stashPaths;
    QObject::connect(&view, &SuVcsChangesView::stashRequested, &view,
                     [&](const QString& repositoryRoot, const QStringList& paths)
    {
        stashRoot = repositoryRoot;
        stashPaths = paths;
    });
    if (stashSelected)
    {
        stashSelected->trigger();
    }
    check(QDir::cleanPath(stashRoot) == QDir::cleanPath(root) && stashPaths.size() == 1 &&
              QDir::cleanPath(stashPaths.first()) == QDir::cleanPath(mainPath),
          QStringLiteral("Stash Selected reports the selected file"));
    if (selection)
    {
        selection->select(conflictProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(stashSelected != nullptr && !stashSelected->isEnabled(),
          QStringLiteral("a conflict row disables Stash Selected"));

    // A multi-row selection stages every working-tree path once and disables the single-row diff.
    const QString bothPath = QDir { root }.absoluteFilePath(QStringLiteral("src/both.cpp"));
    const QModelIndex bothUnstaged = sourceIndexForFileInArea(model, bothPath, SuVcsChangesArea::Unstaged);
    check(bothUnstaged.isValid(), QStringLiteral("the working-tree row of src/both.cpp exists"));
    const QModelIndex bothUnstagedProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(bothUnstaged);
    if (selection)
    {
        selection->select(mainUnstagedProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        selection->select(bothUnstagedProxy, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    check(diffAction != nullptr && !diffAction->isEnabled(), QStringLiteral("Open Diff needs exactly one file row"));
    stagePaths.clear();
    if (stageAction)
    {
        stageAction->trigger();
    }
    check(stagePaths.size() == 2 && QDir::cleanPath(stagePaths.at(0)) == QDir::cleanPath(mainPath) &&
              QDir::cleanPath(stagePaths.at(1)) == QDir::cleanPath(bothPath),
          QStringLiteral("Stage reports every selected working-tree path"));

    // The two rows of a doubly-changed file are distinct selections; only the working-tree row
    // contributes to Stage.
    const QModelIndex bothStaged = sourceIndexForFileInArea(model, bothPath, SuVcsChangesArea::Staged);
    check(bothStaged.isValid(), QStringLiteral("the staged row of src/both.cpp exists"));
    const QModelIndex bothStagedProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(bothStaged);
    if (selection)
    {
        selection->select(bothUnstagedProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        selection->select(bothStagedProxy, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    check(diffAction != nullptr && !diffAction->isEnabled() && stageAction != nullptr && stageAction->isEnabled(),
          QStringLiteral("both rows of one file select two areas and only Stage applies"));
    stagePaths.clear();
    if (stageAction)
    {
        stageAction->trigger();
    }
    check(stagePaths == QStringList { bothPath },
          QStringLiteral("Stage includes the file once from its working-tree row"));

    // A conflict row is reportable but has no whole-file operation.
    const QString conflictPath = QDir { root }.absoluteFilePath(QStringLiteral("src/merge.cpp"));
    const QModelIndex conflictRow = sourceIndexForFileInArea(model, conflictPath, SuVcsChangesArea::Conflict);
    check(conflictRow.isValid(), QStringLiteral("the conflict row exists"));
    const QModelIndex conflictRowProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(conflictRow);
    if (selection)
    {
        selection->select(conflictRowProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(diffAction != nullptr && diffAction->isEnabled() && stageAction != nullptr && !stageAction->isEnabled() &&
              unstageAction != nullptr && !unstageAction->isEnabled(),
          QStringLiteral("a conflict row offers Open Diff and neither operation"));
    diffArea = -1;
    if (diffAction)
    {
        diffAction->trigger();
    }
    check(diffArea == int(SuVcsChangesArea::Conflict),
          QStringLiteral("Open Diff reports the conflict group so the creator can compare the merge sides"));

    // --- Revert ----------------------------------------------------------------------------
    auto* revertAction = view.findChild<QAction*>(QStringLiteral("changesRevert"));
    check(revertAction != nullptr && !revertAction->icon().isNull(), QStringLiteral("the panel contributes Revert"));
    check(toolbar != nullptr && revertAction != nullptr && toolbar->actions().contains(revertAction) &&
              menu != nullptr && menu->actions().contains(revertAction),
          QStringLiteral("Revert appears in the toolbar and the context menu"));
    QString revertRoot;
    QStringList revertPaths;
    QObject::connect(&view, &SuVcsChangesView::revertRequested, &view,
                     [&](const QString& repositoryRoot, const QStringList& paths)
    {
        revertRoot = repositoryRoot;
        revertPaths = paths;
    });
    const QModelIndex bothRevertRow = sourceIndexForFileInArea(model, bothPath, SuVcsChangesArea::Unstaged);
    if (selection)
    {
        selection->select(
            qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(bothRevertRow),
            QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(revertAction != nullptr && revertAction->isEnabled(),
          QStringLiteral("a tracked working-tree change enables Revert"));
    if (revertAction)
    {
        revertAction->trigger();
    }
    check(QDir::cleanPath(revertRoot) == QDir::cleanPath(root) && revertPaths == QStringList { bothPath },
          QStringLiteral("Revert reports the selected file"));

    const QModelIndex addedRow = sourceIndexForFileInArea(model, stagedPath, SuVcsChangesArea::Staged);
    if (selection)
    {
        selection->select(qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(addedRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(revertAction != nullptr && !revertAction->isEnabled(),
          QStringLiteral("a newly added file cannot be reverted to HEAD"));
    if (selection)
    {
        selection->select(conflictRowProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(revertAction != nullptr && !revertAction->isEnabled(), QStringLiteral("a conflict row disables Revert"));
    const QModelIndex directoryRevertRow = sourceIndexForFileInArea(model, untrackedPath, SuVcsChangesArea::Unstaged);
    if (selection && directoryRevertRow.isValid())
    {
        selection->select(
            qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(directoryRevertRow),
            QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(revertAction != nullptr && !revertAction->isEnabled(),
          QStringLiteral("an untracked directory disables Revert"));

    // A multi-row selection reverts every tracked row in the batch.
    auto* revertProxy = qobject_cast<QSortFilterProxyModel*>(view.internalView()->model());
    if (selection && revertProxy)
    {
        selection->select(revertProxy->mapFromSource(bothRevertRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        selection->select(revertProxy->mapFromSource(mainUnstaged),
                          QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    revertRoot.clear();
    revertPaths.clear();
    if (revertAction)
    {
        revertAction->trigger();
    }
    check(QDir::cleanPath(revertRoot) == QDir::cleanPath(root) && revertPaths.size() == 2 &&
              revertPaths.contains(bothPath) && revertPaths.contains(mainPath),
          QStringLiteral("Revert reports every selected tracked row"));

    // Revert All targets the repository, leaving new/untracked/conflicted rows alone.
    auto* revertAllAction = view.findChild<QAction*>(QStringLiteral("changesRevertAll"));
    check(revertAllAction != nullptr && !revertAllAction->icon().isNull(),
          QStringLiteral("the panel contributes Revert All"));
    check(toolbar != nullptr && revertAllAction != nullptr && toolbar->actions().contains(revertAllAction) &&
              menu != nullptr && menu->actions().contains(revertAllAction),
          QStringLiteral("Revert All appears in the toolbar and the context menu"));
    QString revertAllRoot;
    QStringList revertAllPaths;
    QObject::connect(&view, &SuVcsChangesView::revertAllRequested, &view,
                     [&](const QString& repositoryRoot, const QStringList& paths)
    {
        revertAllRoot = repositoryRoot;
        revertAllPaths = paths;
    });
    if (selection)
    {
        selection->clear();
    }
    check(revertAllAction != nullptr && revertAllAction->isEnabled(),
          QStringLiteral("one repository with tracked changes enables Revert All"));
    if (revertAllAction)
    {
        revertAllAction->trigger();
    }
    check(QDir::cleanPath(revertAllRoot) == QDir::cleanPath(root) && revertAllPaths.size() == 2 &&
              revertAllPaths.contains(bothPath) && revertAllPaths.contains(mainPath) &&
              !revertAllPaths.contains(stagedPath) && !revertAllPaths.contains(conflictPath),
          QStringLiteral("Revert All reports every tracked change and skips added/conflicted rows"));

    // Selecting an added row still picks its repository; the whole repository is reverted.
    if (selection && revertProxy)
    {
        selection->select(revertProxy->mapFromSource(addedRow),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(revertAllAction != nullptr && revertAllAction->isEnabled(),
          QStringLiteral("a selection in the repository keeps Revert All enabled"));
    revertAllRoot.clear();
    revertAllPaths.clear();
    if (revertAllAction)
    {
        revertAllAction->trigger();
    }
    check(QDir::cleanPath(revertAllRoot) == QDir::cleanPath(root) && revertAllPaths.size() == 2,
          QStringLiteral("Revert All ignores the selected row's own area"));

    // --- Mark Resolved ---------------------------------------------------------------------
    if (selection)
    {
        selection->select(conflictRowProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    auto* resolveAction = view.findChild<QAction*>(QStringLiteral("changesMarkResolved"));
    check(resolveAction != nullptr && !resolveAction->icon().isNull(),
          QStringLiteral("the panel contributes Mark Resolved"));
    check(toolbar != nullptr && resolveAction != nullptr && toolbar->actions().contains(resolveAction) &&
              menu != nullptr && menu->actions().contains(resolveAction),
          QStringLiteral("Mark Resolved appears in the toolbar and the context menu"));
    check(resolveAction != nullptr && resolveAction->isEnabled(),
          QStringLiteral("a conflict selection enables Mark Resolved"));
    QString resolveRoot;
    QStringList resolvePaths;
    QObject::connect(&view, &SuVcsChangesView::markResolvedRequested, &view,
                     [&](const QString& repositoryRoot, const QStringList& paths)
    {
        resolveRoot = repositoryRoot;
        resolvePaths = paths;
    });
    if (resolveAction)
    {
        resolveAction->trigger();
    }
    check(QDir::cleanPath(resolveRoot) == QDir::cleanPath(root) && resolvePaths == QStringList { conflictPath },
          QStringLiteral("Mark Resolved reports the conflicted path"));
    const QModelIndex resolvedStagedRow = sourceIndexForFileInArea(model, stagedPath, SuVcsChangesArea::Staged);
    if (selection)
    {
        selection->select(
            qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(resolvedStagedRow),
            QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(resolveAction != nullptr && !resolveAction->isEnabled(),
          QStringLiteral("a staged row disables Mark Resolved"));

    // An untracked directory cannot be compared but can be staged.
    const QModelIndex directoryRow = sourceIndexForFileInArea(model, untrackedPath, SuVcsChangesArea::Unstaged);
    const QModelIndex directoryRowProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(directoryRow);
    if (selection)
    {
        selection->select(directoryRowProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(diffAction != nullptr && !diffAction->isEnabled() && stageAction != nullptr && stageAction->isEnabled(),
          QStringLiteral("an untracked directory is stageable but not comparable"));

    // --- Commit ---------------------------------------------------------------------------
    auto* commitAction = view.findChild<QAction*>(QStringLiteral("changesCommit"));
    check(commitAction != nullptr && !commitAction->icon().isNull(), QStringLiteral("the panel contributes Commit"));
    check(toolbar != nullptr && commitAction != nullptr && toolbar->actions().contains(commitAction) &&
              menu != nullptr && menu->actions().contains(commitAction),
          QStringLiteral("Commit appears in the toolbar and the context menu"));
    check(commitAction != nullptr && commitAction->isEnabled(),
          QStringLiteral("a repository with staged rows enables Commit"));

    QString commitRoot;
    QObject::connect(&view, &SuVcsChangesView::commitRequested, &view, [&commitRoot](const QString& repositoryRoot)
    {
        commitRoot = repositoryRoot;
    });
    if (selection)
    {
        selection->clear();
    }
    check(commitAction != nullptr && commitAction->isEnabled(),
          QStringLiteral("Commit stays available without a selection when one repository has staged rows"));
    if (commitAction)
    {
        commitAction->trigger();
    }
    check(QDir::cleanPath(commitRoot) == QDir::cleanPath(root), QStringLiteral("Commit reports the staged repository"));

    // --- Stage All ------------------------------------------------------------------------
    auto* stageAllAction = view.findChild<QAction*>(QStringLiteral("changesStageAll"));
    check(stageAllAction != nullptr && !stageAllAction->icon().isNull(),
          QStringLiteral("the panel contributes Stage All"));
    check(toolbar != nullptr && stageAllAction != nullptr && toolbar->actions().contains(stageAllAction) &&
              menu != nullptr && menu->actions().contains(stageAllAction),
          QStringLiteral("Stage All appears in the toolbar and the context menu"));
    if (selection)
    {
        selection->clear();
    }
    QString stageAllRoot;
    QStringList stageAllPaths;
    QObject::connect(&view, &SuVcsChangesView::stageAllRequested, &view,
                     [&](const QString& repositoryRoot, const QStringList& paths)
    {
        stageAllRoot = repositoryRoot;
        stageAllPaths = paths;
    });
    check(stageAllAction != nullptr && stageAllAction->isEnabled(),
          QStringLiteral("a repository with unstaged rows enables Stage All without a selection"));
    if (stageAllAction)
    {
        stageAllAction->trigger();
    }
    check(QDir::cleanPath(stageAllRoot) == QDir::cleanPath(root) && stageAllPaths.size() == 3 &&
              stageAllPaths.contains(mainPath) && stageAllPaths.contains(bothPath) &&
              stageAllPaths.contains(untrackedPath) && !stageAllPaths.contains(stagedPath) &&
              !stageAllPaths.contains(conflictPath),
          QStringLiteral("Stage All reports every unstaged row and leaves staged/conflicted rows out; got: %1")
              .arg(stageAllPaths.join(QStringLiteral(", "))));

    // A staged rename that is modified again in the worktree has one row per area, and both
    // rows carry the same original path. Only the row whose own kind moves a path may send the
    // old path to git add; the unstaged "Modified" row must send just the new path.
    const QString movedPath = QDir { root }.absoluteFilePath(QStringLiteral("src/moved.cpp"));
    const QString movedOriginalPath = QDir { root }.absoluteFilePath(QStringLiteral("src/old.cpp"));
    SuVcsRepositoryStatus renamedSnapshot = snapshot;
    renamedSnapshot.files.append(file(QStringLiteral("src/moved.cpp"), SuVcsChangeKind::Renamed,
                                      SuVcsChangeKind::Modified, QStringLiteral("src/old.cpp")));
    model.setStatus(renamedSnapshot);

    stageAllPaths.clear();
    if (stageAllAction)
    {
        stageAllAction->trigger();
    }
    check(stageAllPaths.contains(movedPath) && !stageAllPaths.contains(movedOriginalPath),
          QStringLiteral("Stage All keeps a staged rename's old path out of git add"));

    const QModelIndex movedRow = sourceIndexForFileInArea(model, movedPath, SuVcsChangesArea::Unstaged);
    const QModelIndex movedProxy =
        qobject_cast<QSortFilterProxyModel*>(view.internalView()->model())->mapFromSource(movedRow);
    if (selection && movedProxy.isValid())
    {
        selection->select(movedProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    stagePaths.clear();
    if (stageAction)
    {
        stageAction->trigger();
    }
    check(stagePaths == QStringList { movedPath },
          QStringLiteral("staging a modified file of a staged rename sends only the new path; got: %1")
              .arg(stagePaths.join(QStringLiteral(", "))));

    model.setStatus(snapshot);
    if (selection)
    {
        selection->clear();
    }

    // --- Filter ---------------------------------------------------------------------------
    auto* filter = view.findChild<QLineEdit*>(QStringLiteral("filterEdit"));
    check(filter != nullptr, QStringLiteral("the view has a filter bar"));
    if (filter)
    {
        filter->setText(QStringLiteral("main.cpp"));
        QStringList visible;
        collectVisiblePaths(*view.internalView()->model(), QModelIndex {}, visible);
        check(visible == QStringList { QDir::cleanPath(mainPath) },
              QStringLiteral("the filter keeps the matching file and its ancestors"));
        filter->clear();
    }

    // --- Update in place and status refresh ------------------------------------------------
    snapshot.files = {
        file(QStringLiteral("src/main.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Deleted),
    };
    model.setStatus(snapshot);
    check(changesStatusText(view) == QStringLiteral("1 change in 1 repository"),
          QStringLiteral("the status line follows a status update"));
    check(commitAction != nullptr && !commitAction->isEnabled(),
          QStringLiteral("removing the staged rows disables Commit"));

    // A repository inserted after the view exists opens expanded, including its group.
    model.setStatus(
        status(QStringLiteral("/work/other"), QStringLiteral("other"),
               { file(QStringLiteral("other.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified) }));
    check(model.repositoryCount() == 2 && changesStatusText(view) == QStringLiteral("2 changes in 2 repositories"),
          QStringLiteral("a second repository joins the status line"));
    auto* proxy = qobject_cast<QSortFilterProxyModel*>(view.internalView()->model());
    const QModelIndex otherProxy = proxy->mapFromSource(model.index(1, 0));
    check(otherProxy.isValid() && view.internalView()->isExpanded(otherProxy),
          QStringLiteral("a repository inserted after the view opens expanded"));
    const QModelIndex otherGroupStory = proxy->mapFromSource(model.index(0, 0, model.index(1, 0)));
    check(otherGroupStory.isValid() && view.internalView()->isExpanded(otherGroupStory),
          QStringLiteral("the new repository's group opens expanded"));

    // With two repositories that both have unstaged rows the action needs a selection.
    if (selection)
    {
        selection->clear();
    }
    check(stageAllAction != nullptr && !stageAllAction->isEnabled(),
          QStringLiteral("two repositories with unstaged rows need a selection for Stage All"));
    const QString otherRoot = QStringLiteral("/work/other");
    const QString otherPath = QDir { otherRoot }.absoluteFilePath(QStringLiteral("other.cpp"));
    const QModelIndex otherRepository = proxy->mapFromSource(model.index(1, 0));
    if (selection)
    {
        selection->select(otherRepository, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(stageAllAction != nullptr && stageAllAction->isEnabled(),
          QStringLiteral("selecting a repository enables Stage All for it"));
    stageAllRoot.clear();
    stageAllPaths.clear();
    if (stageAllAction)
    {
        stageAllAction->trigger();
    }
    check(QDir::cleanPath(stageAllRoot) == QDir::cleanPath(otherRoot) && stageAllPaths == QStringList { otherPath },
          QStringLiteral("Stage All targets the selected repository"));

    if (selection)
    {
        selection->clear();
    }
    check(revertAllAction != nullptr && !revertAllAction->isEnabled(),
          QStringLiteral("two repositories with tracked changes need a selection for Revert All"));
    if (selection)
    {
        selection->select(otherRepository, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    check(revertAllAction != nullptr && revertAllAction->isEnabled(),
          QStringLiteral("selecting a repository enables Revert All for it"));
    revertAllRoot.clear();
    revertAllPaths.clear();
    if (revertAllAction)
    {
        revertAllAction->trigger();
    }
    check(QDir::cleanPath(revertAllRoot) == QDir::cleanPath(otherRoot) && revertAllPaths == QStringList { otherPath },
          QStringLiteral("Revert All targets the selected repository"));

    // --- Empty states ----------------------------------------------------------------------
    SuVcsChangesModel empty;
    QcwTreeProxyModel emptyProxy;
    SuVcsChangesView emptyView;
    check(emptyView.setupUi(&empty, &emptyProxy, false, true, true),
          QStringLiteral("the empty view installs its model pair"));
    check(changesStatusText(emptyView) == QStringLiteral("No repositories. Open a project inside a Git repository."),
          QStringLiteral("an empty model with no known repository says so"));
    auto* emptyCommit = emptyView.findChild<QAction*>(QStringLiteral("changesCommit"));
    check(emptyCommit != nullptr && !emptyCommit->isEnabled(),
          QStringLiteral("a panel without staged changes keeps Commit disabled"));
    auto* emptyStageAll = emptyView.findChild<QAction*>(QStringLiteral("changesStageAll"));
    check(emptyStageAll != nullptr && !emptyStageAll->isEnabled(),
          QStringLiteral("a panel without changes keeps Stage All disabled"));
    auto* emptyRevertAll = emptyView.findChild<QAction*>(QStringLiteral("changesRevertAll"));
    check(emptyRevertAll != nullptr && !emptyRevertAll->isEnabled(),
          QStringLiteral("a panel without changes keeps Revert All disabled"));

    empty.setRepositories(
        { SuVcsRepository { root, QDir { root }.filePath(QStringLiteral(".git")), QStringLiteral("gusu"), {} } });
    check(changesStatusText(emptyView) == QStringLiteral("No changes."),
          QStringLiteral("a known but clean repository shows No changes"));

    emptyView.setServiceError(QStringLiteral("Git is not available."));
    check(changesStatusText(emptyView) == QStringLiteral("Git is not available."),
          QStringLiteral("the service error replaces the empty state"));
    auto* emptyStatus = emptyView.findChild<QLabel*>(QStringLiteral("changesStatus"));
    check(emptyStatus && emptyStatus->toolTip() == QStringLiteral("Git is not available."),
          QStringLiteral("the view keeps the service error in the status tooltip"));

    SuVcsRepositoryStatus failed = status(QStringLiteral("/work/broken"), QStringLiteral("broken"));
    failed.error = QStringLiteral("fatal: not a git repository");
    empty.setStatus(failed);
    check(changesStatusText(emptyView) == QStringLiteral("0 changes in 1 repository · 1 error"),
          QStringLiteral("an error repository is reported in the status line"));
    check(statusLabel != nullptr && statusLabel->toolTip() == changesStatusText(view),
          QStringLiteral("the status tooltip falls back to the status text without an error"));

    QAction* stash = changesStashAction(view);
    check(stash != nullptr, QStringLiteral("the view has the Stash Selected action"));
    QTranslator chinese;
    const bool chineseLoaded = chinese.load(QStringLiteral("gusu_zh_CN"), QStringLiteral(GUSU_TRANSLATIONS_DIR));
    check(chineseLoaded, QStringLiteral("the Simplified Chinese catalog loads for the changes view"));
    if (chineseLoaded)
    {
        QCoreApplication::installTranslator(&chinese);
        QEvent languageChange { QEvent::LanguageChange };
        QCoreApplication::sendEvent(&view, &languageChange);
        QCoreApplication::processEvents();

        check(stash &&
                  stash->text() == QCoreApplication::translate("SuVcsChangesView", "Stash Selected...") &&
                  QCoreApplication::translate("SuVcsChangesView", "Stash Selected...") !=
                      QStringLiteral("Stash Selected..."),
              QStringLiteral("the Stash Selected action follows a language change"));

        QCoreApplication::removeTranslator(&chinese);
        QCoreApplication::sendEvent(&view, &languageChange);
        QCoreApplication::processEvents();
        check(stash && stash->text() == QStringLiteral("Stash Selected..."),
              QStringLiteral("the Stash Selected action returns to the source language"));
    }

    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED" : "PASSED") << ": " << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
