// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProjectModelTypes.h"
#include <QcwTreeModel.h>

#include <QSet>

QT_BEGIN_NAMESPACE

class QFileSystemWatcher;
class QTimer;
class SuProjectItem;
class SuProjectModelPrivate;

/**
 * @class SuProjectModel
 * @brief The project tree of the workspace, shared by every window and ProjectView.
 *
 * @details The project view plugin creator owns the one instance and hands it to every view it
 * creates. The model follows
 * SuProjectManager's project lifecycle itself and owns the file system watcher, so every view
 * sees the same rows and no view has to rebuild the tree or watch directories. A view brings
 * its own SuProjectProxyModel through SuTreeView::setupUi() and only expands the rows it shows;
 * rebuilt() tells it when the shared rows were replaced or refreshed.
 */
class GUSU_EXPORT SuProjectModel : public QcwTreeModel
{
    Q_OBJECT
public:
    explicit SuProjectModel(QObject* parent = nullptr);
    ~SuProjectModel() override;

    /// Full reconstruction (used for project switching, workspace switching, etc.); Loading subdirectories on demand.
    void rebuild();

    /// Partial refresh (used for file addition, deletion, modification, drag and drop,
    /// only refreshing specified directory nodes)
    void refreshNode(const QModelIndex& index);

    /// Refresh loaded nodes according to absolute path; When the project root directory disappears,
    /// rebuild the entire tree.
    void refreshPath(const QString& path);

    /// Search by absolute path in the loaded nodes; An unloaded directory returns an invalid index.
    /// Search for the root node of the project containing the path, descending step by step by name,
    /// without scanning other projects/subtrees or accessing the file system node by node.
    QModelIndex indexForPath(const QString& path) const;

    /**
     * @brief Replaces the status map owned by @p root and refreshes the loaded rows.
     *
     * @details Storage is per repository root, not one flat map: a nested repository's update
     * must not erase its parent's decorations. A row resolves through the longest matching
     * repository root. The map is keyed by absolute, cleaned paths. The status keys are built
     * from the project location and the item's relative path, never from
     * SuProjectItem::fullPath() (which stats the filesystem and returns empty for a deleted
     * file).
     */
    void setVcsStatuses(const QString& root, const QHash<QString, SuVcsStatus>& statuses);

    /**
     * @brief Sets the branch decoration shown on the project rows inside @p root.
     *
     * @details The branch is a repository property, not a row property: the model resolves a
     * project node through the longest repository root that contains it, exactly as it resolves
     * status. An empty @p branch removes the decoration, which is what a removed repository
     * leaves behind. Only project rows are decorated; an empty branch (detached HEAD) shows no
     * suffix rather than inventing a name.
     *
     * @p ahead and @p behind are added to the painted label as `↑n` / `↓n`, using the same
     * markers as the Changes view. They make an unpushed commit count visible after the working
     * tree is clean, when the Changes view no longer shows a repository row. Both default to
     * zero, so a caller that only knows the branch keeps the previous label.
     */
    void setVcsBranch(const QString& root, const QString& branch, int ahead = 0, int behind = 0);

    QVariant data(const QModelIndex& index, int role) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    // Lazy loading: scanning sub items only when the directory is expanded
    bool hasChildren(const QModelIndex& parent = QModelIndex()) const override;
    bool canFetchMore(const QModelIndex& parent) const override;
    void fetchMore(const QModelIndex& parent) override;

    // Drag out support
    Qt::DropActions supportedDragActions() const override;
    QStringList mimeTypes() const override;
    QMimeData* mimeData(const QModelIndexList& indexes) const override;

    SuProjectItem* itemFromIndex(const QModelIndex& index) const;

signals:
    /// The whole shared tree was replaced; views restore everything they had open.
    void rebuilt();

    /// The children of one directory were replaced after a directory change. Only expanded paths
    /// below @p directory need restoring; the rest of the tree is still expanded in the view.
    void directoryRefreshed(const QString& directory);

    /// The file system under a watched directory changed. This is a generic fact, not a VCS
    /// concept; the ProjectView plugin's SuVcsProjectDecoration is the only current consumer.
    void watchedDirectoryChanged(const QString& path);

    /// A debounced watcher burst is about to refresh several directories. Proxies can defer
    /// their whole-tree filter-cache rebuild until directoryRefreshBatchFinished().
    void directoryRefreshBatchStarted();

    /// The watcher burst's directory refreshes are done; one final filter pass is sufficient.
    void directoryRefreshBatchFinished();

protected:
    QcwTreeItem* createItem() const override;
    const QStringList& columnLabels() const override;
    void clearExtraData() override;

private:
    SuProjectModelPrivate* impl;
    friend class SuProjectModelPrivate;
};

QT_END_NAMESPACE
