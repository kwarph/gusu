// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectModel.h"
#include "SuProjectItem.h"
#include "SuProjectManager.h"
#include "SuProject.h"
#include "SuProjectModelTypes.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuVcsStatusColors.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QUrl>
#include <QMimeData>
#include <QColor>
#include <QIcon>
#include <QTimer>
#include <QDateTime>
#include <algorithm>
#include <functional>
#include <utility>

QT_BEGIN_NAMESPACE

class SuProjectModelPrivate
{
public:
    explicit SuProjectModelPrivate(SuProjectModel* interface);

    QString directoryPath(const SuProjectItem* item) const;
    QList<SuProjectItem*> scanChildren(SuProjectItem* parentItem) const;
    QString absolutePathForItem(const SuProjectItem* item) const;
    SuVcsStatus statusForAbsolutePath(const QString& path) const;
    SuVcsStatus statusForItemPath(const QString& path, bool isFile) const;
    QString vcsBranchForAbsolutePath(const QString& path) const;
    bool vcsSubtreeChanged(const QString& path) const;
    void rebuildVcsChangedPaths();
    void refreshProjectBranches();
    void pruneVcsStatuses();

    void followProjectManager();
    bool isProjectRoot(const QString& path) const;
    void watchProjectRoots();
    void watchDirectory(const QString& path);
    void handleDirectoryChanged(const QString& path);

public:
    struct VcsBranchState
    {
        QString branch;
        int ahead { 0 };
        int behind { 0 };

        bool operator==(const VcsBranchState& other) const
        {
            return ahead == other.ahead && behind == other.behind && branch == other.branch;
        }
    };

    SuProjectModel* owner;
    QHash<QString, QHash<QString, SuVcsStatus>> vcsStatuses;
    QHash<QString, VcsBranchState> vcsBranches;
    QSet<QString> vcsChangedPaths;
    QFileSystemWatcher* watcher { nullptr };
    QTimer* directoryRefreshTimer { nullptr };
    QSet<QString> pendingDirectoryRefreshes;
};

// -----------------------------------------------------------------------------

SuProjectModel::SuProjectModel(QObject* parent) :
    QcwTreeModel { parent }, impl { new SuProjectModelPrivate { this } }
{
    impl->followProjectManager();

    // A build or another process can write many files under the expanded directories while the
    // window is in the background. Refreshing every notification separately made each one
    // rebuild the ProjectView filter cache over the whole loaded tree. Wait until the directory
    // notifications have been quiet for a short window, then refresh once. Restarting the timer
    // is what distinguishes this from a fixed throttle: a build that keeps writing cannot cause
    // a refresh every 100 ms while it runs.
    impl->directoryRefreshTimer->setSingleShot(true);
    impl->directoryRefreshTimer->setInterval(100);

    connect(impl->directoryRefreshTimer, &QTimer::timeout, this, [this]()
    {
        const QSet<QString> pending = std::exchange(impl->pendingDirectoryRefreshes, QSet<QString> {});
        if (pending.isEmpty())
        {
            return;
        }
        emit directoryRefreshBatchStarted();
        for (const QString& path : pending)
        {
            impl->handleDirectoryChanged(path);
        }
        emit directoryRefreshBatchFinished();
    });

    connect(impl->watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString& path)
    {
        impl->pendingDirectoryRefreshes.insert(path);
        if (impl->directoryRefreshTimer)
        {
            impl->directoryRefreshTimer->start();
        }
    });

    rebuild();
}

SuProjectModel::~SuProjectModel()
{
    delete impl;
}

void SuProjectModel::rebuild()
{
    impl->pendingDirectoryRefreshes.clear();
    if (impl->directoryRefreshTimer)
    {
        impl->directoryRefreshTimer->stop();
    }
    clearData();

    // Rebuilding drops every loaded subdirectory, so only the project roots stay watched.
    impl->watchProjectRoots();
    impl->pruneVcsStatuses();

    const auto projects = projectManager->allProjects();
    if (!projects.isEmpty())
    {
        const int projectCount =
            static_cast<int>(std::count_if(projects.cbegin(), projects.cend(), [](const SuProject* project)
        {
            return project != nullptr;
        }));
        if (projectCount > 0)
        {
            beginInsertRows(QModelIndex(), 0, projectCount - 1);
            for (SuProject* project : projects)
            {
                if (!project)
                {
                    continue;
                }

                auto projectRoot = new SuProjectItem();
                projectRoot->project = project->name();
                projectRoot->name = project->name();
                projectRoot->path.clear();
                projectRoot->isFile = false;
                projectRoot->isVirtualNode = false;
                projectRoot->isProjectClosed = !project->isOpened();
                projectRoot->childrenLoaded = false;
                projectRoot->status = impl->statusForItemPath(impl->absolutePathForItem(projectRoot), false);

                rootItem()->addChild(projectRoot);
            }
            endInsertRows();
        }
    }

    emit rebuilt();
}

void SuProjectModel::refreshNode(const QModelIndex& index)
{
    if (!index.isValid())
    {
        return;
    }

    auto item = itemFromIndex(index);
    if (!item)
    {
        return;
    }

    // A file row refreshes its containing directory.
    SuProjectItem* target = item->isFile ? static_cast<SuProjectItem*>(item->parent()) : item;
    if (!target)
    {
        return;
    }

    const QModelIndex targetIndex = indexFromItem(target);
    if (!targetIndex.isValid())
    {
        return;
    }

    const int oldCount = target->childCount();
    if (oldCount > 0)
    {
        removeRows(0, oldCount, targetIndex);
    }

    target->childrenLoaded = false;
    if (canFetchMore(targetIndex))
    {
        fetchMore(targetIndex);
    }

    // Views restore only the expanded directories below this node after its rows were replaced.
    emit directoryRefreshed(impl->absolutePathForItem(target));
}

void SuProjectModel::refreshPath(const QString& path)
{
    const QModelIndex index = indexForPath(path);
    if (index.isValid())
    {
        refreshNode(index);
        return;
    }

    // A removed subdirectory is also reported by its watched parent, so there is nothing to
    // reload here. A vanished project root has no parent row, so the whole tree is rebuilt.
    if (impl->isProjectRoot(path))
    {
        rebuild();
    }
}

QModelIndex SuProjectModel::indexForPath(const QString& path) const
{
    const QString target = QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
    if (target.isEmpty())
    {
        return {};
    }

    const SuProject* project = projectManager->containingProject(target);
    if (!project)
    {
        return {};
    }

    SuProjectItem* item = nullptr;
    for (int index = 0; index < rootItem()->childCount(); ++index)
    {
        auto* candidate = static_cast<SuProjectItem*>(rootItem()->childAt(index));
        if (candidate && candidate->isProjectNode() && candidate->project == project->name())
        {
            item = candidate;
            break;
        }
    }
    if (!item)
    {
        return {};
    }

    const QString root = QDir::cleanPath(QFileInfo { project->location() }.absoluteFilePath());
    const QString relative = QDir::fromNativeSeparators(QDir { root }.relativeFilePath(target));
    if (relative == QLatin1String(".") || relative.isEmpty())
    {
        return indexFromItem(item);
    }
    if (relative.startsWith(QLatin1String("../")))
    {
        return {};
    }

    const QStringList components = relative.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (int component = 0; component < components.size(); ++component)
    {
        const QString& name = components.at(component);
        SuProjectItem* child = nullptr;
        for (int index = 0; index < item->childCount(); ++index)
        {
            auto* candidate = static_cast<SuProjectItem*>(item->childAt(index));
            if (candidate && !candidate->isVirtualNode && candidate->name == name)
            {
                child = candidate;
                break;
            }
        }
        if (!child || (child->isFile && component + 1 < components.size()))
        {
            return {};
        }
        item = child;
    }

    return indexFromItem(item);
}

void SuProjectModel::setVcsStatuses(const QString& root, const QHash<QString, SuVcsStatus>& statuses)
{
    const QString cleanedRoot = QDir::cleanPath(root);
    if (cleanedRoot.isEmpty())
    {
        return;
    }

    if (statuses.isEmpty())
    {
        impl->vcsStatuses.remove(cleanedRoot);
    }
    else
    {
        impl->vcsStatuses.insert(cleanedRoot, statuses);
    }

    impl->rebuildVcsChangedPaths();

    const QList<int> roles { Qt::ForegroundRole, Qt::ToolTipRole, SuProjectItemRoles::VcsStatusRole };

    const auto emitRange = [this, &roles](QcwTreeItem* parent, int firstRow, int lastRow)
    {
        if (firstRow < 0 || lastRow < firstRow)
        {
            return;
        }
        const QModelIndex parentIndex = parent == rootItem() ? QModelIndex() : indexFromItem(parent);
        emit dataChanged(index(firstRow, 0, parentIndex), index(lastRow, 0, parentIndex), roles);
    };

    std::function<void(QcwTreeItem*)> walk = [this, &walk, &cleanedRoot, &emitRange](QcwTreeItem* parent)
    {
        int runStart = -1;
        int runEnd = -1;
        for (int row = 0; row < parent->childCount(); ++row)
        {
            auto* item = static_cast<SuProjectItem*>(parent->childAt(row));
            if (!item)
            {
                continue;
            }

            const QString absolute = impl->absolutePathForItem(item);
            // A refresh in one repository also changes the aggregate status of the rows above
            // that repository, up to the project root. Include both directions of containment.
            const bool inScope = !absolute.isEmpty() &&
                                 (absolute == cleanedRoot || absolute.startsWith(cleanedRoot + QLatin1Char('/')) ||
                                  cleanedRoot.startsWith(absolute + QLatin1Char('/')));
            bool changed = false;
            if (inScope)
            {
                // Resolve through the whole nested map: an outer refresh must keep an inner
                // repository's status (and vice versa, when the inner map is removed). Folders
                // are aggregates: any changed leaf below them is Modified, never the leaf's
                // own New/Renamed/Deleted state.
                const SuVcsStatus next = impl->statusForItemPath(absolute, item->isFile);
                if (item->status != next)
                {
                    item->status = next;
                    changed = true;
                }
            }

            if (changed)
            {
                if (runStart < 0)
                {
                    runStart = row;
                }
                runEnd = row;
            }
            else if (runStart >= 0)
            {
                emitRange(parent, runStart, runEnd);
                runStart = -1;
            }

            walk(item);
        }

        if (runStart >= 0)
        {
            emitRange(parent, runStart, runEnd);
        }
    };

    walk(rootItem());
}

void SuProjectModel::setVcsBranch(const QString& root, const QString& branch, int ahead, int behind)
{
    const QString cleanedRoot = QDir::cleanPath(root);
    if (cleanedRoot.isEmpty())
    {
        return;
    }

    if (branch.isEmpty())
    {
        if (!impl->vcsBranches.contains(cleanedRoot))
        {
            return;
        }
        impl->vcsBranches.remove(cleanedRoot);
    }
    else
    {
        const SuProjectModelPrivate::VcsBranchState next { branch, qMax(0, ahead), qMax(0, behind) };
        if (impl->vcsBranches.value(cleanedRoot) == next)
        {
            return;
        }
        impl->vcsBranches.insert(cleanedRoot, next);
    }

    impl->refreshProjectBranches();
}

QVariant SuProjectModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.column() != 0)
    {
        return QVariant();
    }

    auto item = itemFromIndex(index);
    if (!item)
    {
        return QVariant();
    }

    switch (role)
    {
    case Qt::DisplayRole:
        // The branch is painted by SuProjectItemDelegate from VcsBranchRole; keeping it out of
        // the display text makes labels stable across a branch switch and across the time
        // before the first VCS status arrives (the saved tree expansion uses these labels).
        return item->name;
    case Qt::EditRole:
        return item->name;
    case SuProjectItemRoles::VcsBranchRole:
        return item->isProjectNode() ? impl->vcsBranchForAbsolutePath(impl->absolutePathForItem(item)) : QString {};
    case Qt::ToolTipRole:
    {
        const QString path = impl->absolutePathForItem(item);
        QString itemInfo { path };
        if (item->isFile)
        {
            QFileInfo fileInfo { path };
            auto modifiedTime = fileInfo.fileTime(QFileDevice::FileModificationTime);
            itemInfo += tr("\nSize: %1 bytes, Last modified: %2")
                            .arg(fileInfo.size())
                            .arg(modifiedTime.toString("yyyy-MM-dd HH:mm:ss"));
        }

        if (item->status == SuVcsStatus::Untouched)
        {
            return itemInfo;
        }

        QString statusText;
        switch (item->status)
        {
        case SuVcsStatus::New:
            statusText = tr("Added");
            break;
        case SuVcsStatus::Modified:
            statusText = tr("Modified");
            break;
        case SuVcsStatus::Renamed:
            statusText = tr("Renamed");
            break;
        case SuVcsStatus::Deleted:
            statusText = tr("Deleted");
            break;
        case SuVcsStatus::Conflicted:
            statusText = tr("Conflicted");
            break;
        case SuVcsStatus::Untouched:
            break;
        }
        return itemInfo + QLatin1Char('\n') + tr("VCS: %1").arg(statusText);
    }
    case Qt::ForegroundRole:
    {
        if (item->isProjectClosed)
        {
            return QColor(Qt::gray);
        }

        if (item->status != SuVcsStatus::Untouched)
        {
            return SuVcsStatusColors::accent(item->status);
        }
        break;
    }
    case Qt::DecorationRole:
    {
        if (item->isFile)
        {
            return SuIcons::icon(SuIconNames::File);
        }

        if (item->isProjectNode())
        {
            return SuIcons::icon(item->isProjectClosed ? SuIconNames::RootFolder : SuIconNames::RootFolderOpened);
        }

        return SuIcons::icon(SuIconNames::Folder);
    }
    case SuProjectItemRoles::VcsStatusRole:
        return static_cast<int>(item->status);
    case SuProjectItemRoles::VirtualNodeRole:
        return item->isVirtualNode;
    case SuProjectItemRoles::NodeTypeRole:
        return item->isFile;
    default:
        break;
    }

    return QVariant();
}

Qt::ItemFlags SuProjectModel::flags(const QModelIndex& index) const
{
    if (!index.isValid())
    {
        return Qt::ItemIsDropEnabled;
    }

    Qt::ItemFlags defaultFlags = QcwTreeModel::flags(index) | Qt::ItemIsEditable;
    auto item = itemFromIndex(index);
    if (!item)
    {
        return defaultFlags;
    }

    if (item->isProjectClosed || item->isVirtualNode)
    {
        defaultFlags &= ~Qt::ItemIsDragEnabled;
    }
    else
    {
        defaultFlags |= Qt::ItemIsDragEnabled;
    }

    if (item->isFile || item->isProjectClosed)
    {
        defaultFlags &= ~Qt::ItemIsDropEnabled;
    }
    else
    {
        defaultFlags |= Qt::ItemIsDropEnabled;
    }

    return defaultFlags;
}

bool SuProjectModel::hasChildren(const QModelIndex& parent) const
{
    if (!parent.isValid())
    {
        return rowCount() > 0;
    }

    auto item = itemFromIndex(parent);
    if (!item)
    {
        return false;
    }

    if (item->childrenLoaded)
    {
        return item->childCount() > 0;
    }

    return !item->isFile && !item->isVirtualNode && !item->isProjectClosed;
}

bool SuProjectModel::canFetchMore(const QModelIndex& parent) const
{
    if (!parent.isValid())
    {
        return false;
    }

    auto item = itemFromIndex(parent);
    return item && !item->isFile && !item->isVirtualNode && !item->isProjectClosed && !item->childrenLoaded;
}

void SuProjectModel::fetchMore(const QModelIndex& parent)
{
    auto parentItem = itemFromIndex(parent);
    if (!parentItem || parentItem->childrenLoaded || parentItem->isFile)
    {
        return;
    }

    QList<SuProjectItem*> children = impl->scanChildren(parentItem);
    parentItem->childrenLoaded = true;

    if (!children.isEmpty())
    {
        beginInsertRows(parent, 0, children.size() - 1);
        for (auto child : children)
        {
            parentItem->addChild(child);
        }
        endInsertRows();
    }

    // The model follows every directory it shows, so a change on disk reloads the node here
    // and every view of the shared tree sees it. Closed projects are not watched.
    const SuProject* project = projectManager->getByName(parentItem->project);
    if (project && project->isOpened())
    {
        impl->watchDirectory(impl->directoryPath(parentItem));
    }
}

Qt::DropActions SuProjectModel::supportedDragActions() const
{
    return Qt::CopyAction | Qt::MoveAction;
}

QStringList SuProjectModel::mimeTypes() const
{
    return { "text/uri-list" };
}

QMimeData* SuProjectModel::mimeData(const QModelIndexList& indexes) const
{
    if (indexes.isEmpty())
    {
        return nullptr;
    }

    auto mimeData = new QMimeData();
    QList<QUrl> urls;
    for (const QModelIndex& index : indexes)
    {
        if (index.column() != 0)
        {
            continue;
        }

        auto item = itemFromIndex(index);
        if (item && !item->isVirtualNode && !item->isProjectClosed)
        {
            const QString path = item->fullPath();
            if (!path.isEmpty() && QFile::exists(path))
            {
                urls.append(QUrl::fromLocalFile(path));
            }
        }
    }

    if (!urls.isEmpty())
    {
        mimeData->setUrls(urls);
        return mimeData;
    }

    delete mimeData;
    return nullptr;
}

SuProjectItem* SuProjectModel::itemFromIndex(const QModelIndex& index) const
{
    return static_cast<SuProjectItem*>(itemForIndex(index));
}

QcwTreeItem* SuProjectModel::createItem() const
{
    return new SuProjectItem();
}

const QStringList& SuProjectModel::columnLabels() const
{
    static const QStringList labels = { tr("Resource") };
    return labels;
}

void SuProjectModel::clearExtraData()
{
}

// -----------------------------------------------------------------------------

SuProjectModelPrivate::SuProjectModelPrivate(SuProjectModel* interface) :
    owner { interface },
    watcher { new QFileSystemWatcher { interface } },
    directoryRefreshTimer { new QTimer { interface } }
{
}

QString SuProjectModelPrivate::directoryPath(const SuProjectItem* item) const
{
    if (!item)
    {
        return {};
    }

    SuProject* project = projectManager->getByName(item->project);
    if (!project)
    {
        return {};
    }

    if (item->isProjectNode())
    {
        return project->location();
    }

    return QDir { project->location() }.filePath(item->path);
}

QList<SuProjectItem*> SuProjectModelPrivate::scanChildren(SuProjectItem* parentItem) const
{
    QList<SuProjectItem*> children;
    if (!parentItem || parentItem->isFile || parentItem->isProjectClosed)
    {
        return children;
    }

    SuProject* project = projectManager->getByName(parentItem->project);
    if (!project || !project->isOpened())
    {
        return children;
    }

    QDir directory { directoryPath(parentItem) };
    if (!directory.exists())
    {
        return children;
    }

    // No resource is hidden by the model. ProjectView filtering will own visibility rules;
    // until that feature exists, show the complete directory contents, including hidden
    // entries and build output.
    const QFileInfoList entries = directory.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name);
    for (const QFileInfo& entry : entries)
    {
        const QString name = entry.fileName();

        auto childItem = new SuProjectItem();
        childItem->project = parentItem->project;
        childItem->name = name;
        childItem->path = parentItem->isProjectNode() ? name : parentItem->path + QLatin1Char('/') + name;
        // A symlinked directory is shown as a leaf: following it can create a cycle.
        childItem->isFile = entry.isFile() || entry.isSymLink();
        childItem->isVirtualNode = false;
        childItem->childrenLoaded = childItem->isFile;
        childItem->status = statusForItemPath(absolutePathForItem(childItem), childItem->isFile);
        children.append(childItem);
    }

    return children;
}

QString SuProjectModelPrivate::absolutePathForItem(const SuProjectItem* item) const
{
    if (!item || item->isVirtualNode)
    {
        return {};
    }

    SuProject* project = projectManager->getByName(item->project);
    if (!project)
    {
        return {};
    }

    const QString base = QDir::cleanPath(project->location());
    if (item->isProjectNode())
    {
        return base;
    }
    return QDir::cleanPath(QDir { base }.filePath(item->path));
}

SuVcsStatus SuProjectModelPrivate::statusForAbsolutePath(const QString& path) const
{
    SuVcsStatus result = SuVcsStatus::Untouched;
    qsizetype bestLength = -1;
    for (auto it = vcsStatuses.cbegin(); it != vcsStatuses.cend(); ++it)
    {
        const QString& root = it.key();
        if (root.isEmpty())
        {
            continue;
        }
        if (path == root || path.startsWith(root + QLatin1Char('/')))
        {
            if (root.size() > bestLength)
            {
                bestLength = root.size();
                result = it->value(path, SuVcsStatus::Untouched);
            }
        }
    }
    return result;
}

SuVcsStatus SuProjectModelPrivate::statusForItemPath(const QString& path, bool isFile) const
{
    if (path.isEmpty())
    {
        return SuVcsStatus::Untouched;
    }

    // A file carries its own state. A directory or project node is a summary of the whole
    // subtree, and the requested summary vocabulary has exactly one value for that: Modified.
    return isFile ? statusForAbsolutePath(path) :
                    (vcsSubtreeChanged(path) ? SuVcsStatus::Modified : SuVcsStatus::Untouched);
}

QString SuProjectModelPrivate::vcsBranchForAbsolutePath(const QString& path) const
{
    if (path.isEmpty())
    {
        return {};
    }

    QString result;
    qsizetype bestLength = -1;
    for (auto it = vcsBranches.cbegin(); it != vcsBranches.cend(); ++it)
    {
        const QString& root = it.key();
        if (root.isEmpty())
        {
            continue;
        }
        if (path == root || path.startsWith(root + QLatin1Char('/')))
        {
            if (root.size() > bestLength)
            {
                bestLength = root.size();
                const VcsBranchState state = it.value();
                QString label = state.branch;
                if (state.ahead > 0)
                {
                    label += QStringLiteral(" ↑%1").arg(state.ahead);
                }
                if (state.behind > 0)
                {
                    label += QStringLiteral(" ↓%1").arg(state.behind);
                }
                result = label;
            }
        }
    }
    return result;
}

bool SuProjectModelPrivate::vcsSubtreeChanged(const QString& path) const
{
    return !path.isEmpty() && vcsChangedPaths.contains(path);
}

void SuProjectModelPrivate::rebuildVcsChangedPaths()
{
    vcsChangedPaths.clear();
    for (auto repository = vcsStatuses.cbegin(); repository != vcsStatuses.cend(); ++repository)
    {
        for (auto status = repository->cbegin(); status != repository->cend(); ++status)
        {
            const QString& changedPath = status.key();
            if (changedPath.isEmpty())
            {
                continue;
            }

            vcsChangedPaths.insert(changedPath);
            QString ancestor = changedPath;
            qsizetype slash = ancestor.lastIndexOf(QLatin1Char('/'));
            while (slash > 0)
            {
                ancestor.truncate(slash);
                vcsChangedPaths.insert(ancestor);
                slash = ancestor.lastIndexOf(QLatin1Char('/'));
            }
        }
    }
}

void SuProjectModelPrivate::refreshProjectBranches()
{
    for (int row = 0; row < owner->rootItem()->childCount(); ++row)
    {
        auto* item = static_cast<SuProjectItem*>(owner->rootItem()->childAt(row));
        if (!item || !item->isProjectNode())
        {
            continue;
        }

        const QModelIndex index = owner->index(row, 0, QModelIndex());
        emit owner->dataChanged(index, index, { Qt::DisplayRole, SuProjectItemRoles::VcsBranchRole });
    }
}

void SuProjectModelPrivate::pruneVcsStatuses()
{
    QSet<QString> projectLocations;
    for (SuProject* project : projectManager->allProjects())
    {
        if (project && !project->location().isEmpty())
        {
            projectLocations.insert(QDir::cleanPath(project->location()));
        }
    }

    for (auto it = vcsStatuses.begin(); it != vcsStatuses.end();)
    {
        bool keep = false;
        for (const QString& location : projectLocations)
        {
            if (location == it.key() || location.startsWith(it.key() + QLatin1Char('/')) ||
                it.key().startsWith(location + QLatin1Char('/')))
            {
                keep = true;
                break;
            }
        }

        if (keep)
        {
            ++it;
        }
        else
        {
            it = vcsStatuses.erase(it);
        }
    }

    for (auto it = vcsBranches.begin(); it != vcsBranches.end();)
    {
        bool keep = false;
        for (const QString& location : projectLocations)
        {
            if (location == it.key() || location.startsWith(it.key() + QLatin1Char('/')) ||
                it.key().startsWith(location + QLatin1Char('/')))
            {
                keep = true;
                break;
            }
        }

        if (keep)
        {
            ++it;
        }
        else
        {
            it = vcsBranches.erase(it);
        }
    }

    rebuildVcsChangedPaths();
}

void SuProjectModelPrivate::followProjectManager()
{
    // Project state is global, so the tree follows it here once instead of once per view.
    QObject::connect(projectManager, &SuProjectManager::projectAdded, owner, &SuProjectModel::rebuild);
    QObject::connect(projectManager, &SuProjectManager::projectRemoved, owner, &SuProjectModel::rebuild);
    QObject::connect(projectManager, &SuProjectManager::projectOpened, owner, &SuProjectModel::rebuild);
    QObject::connect(projectManager, &SuProjectManager::projectClosed, owner, &SuProjectModel::rebuild);
    QObject::connect(projectManager, &SuProjectManager::projectRenamed, owner, &SuProjectModel::rebuild);
}

bool SuProjectModelPrivate::isProjectRoot(const QString& path) const
{
    if (path.isEmpty())
    {
        return false;
    }

    const QDir directory { QFileInfo { path }.absoluteFilePath() };
    for (const SuProject* project : projectManager->allProjects())
    {
        if (project && QDir { project->location() } == directory)
        {
            return true;
        }
    }

    return false;
}

void SuProjectModelPrivate::watchProjectRoots()
{
    const QStringList watched = watcher->directories();
    if (!watched.isEmpty())
    {
        watcher->removePaths(watched);
    }

    for (const SuProject* project : projectManager->allProjects())
    {
        if (project && project->isOpened())
        {
            watchDirectory(project->location());
        }
    }
}

void SuProjectModelPrivate::watchDirectory(const QString& path)
{
    if (path.isEmpty())
    {
        return;
    }

    const QFileInfo info { path };
    if (info.exists() && info.isDir() && !watcher->directories().contains(path))
    {
        watcher->addPath(path);
    }
}

void SuProjectModelPrivate::handleDirectoryChanged(const QString& path)
{
    // A generic file-system fact: the tree does not know what consumes it.
    emit owner->watchedDirectoryChanged(path);
    owner->refreshPath(path);
}

QT_END_NAMESPACE
