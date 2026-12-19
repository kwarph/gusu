// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsChangesModel.h"

#include "SuVcsStatusColors.h"

#include <QcwTreeItem.h>

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSet>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{

enum class ChangesRowKind
{
    Repository,
    Group,
    File,
    Note
};

enum ChangesNote
{
    ErrorNote = 0,
    TruncatedNote = 1
};

/// The branch/head facts a repository row displays. Kept apart from the full snapshot because
/// the row does not need the file list once the group rows own it.
struct ChangesRepoInfo
{
    QString name;
    QString branch;
    QString head;
    QString upstream;
    bool detached { false };
    bool unborn { false };
    int ahead { 0 };
    int behind { 0 };
    SuVcsOperation operation { SuVcsOperation::None };
};

class ChangesItem final : public QcwTreeItem
{
public:
    using QcwTreeItem::QcwTreeItem;

    ChangesRowKind rowKind { ChangesRowKind::Repository };
    int note { -1 };
    int area { -1 };
    QString repositoryRoot;
    ChangesRepoInfo repo;
    QString display;
    QString tooltip;
    QString path;
    QString originalPath;
    QString relativePath;
    int status { int(SuVcsChangeKind::Untouched) };
    int summary { int(SuVcsSummaryStatus::Untouched) };
    bool directory { false };
};

/// One file row the model wants in a group, derived from the service snapshot.
struct DesiredFile
{
    SuVcsFileStatus file;
    QString relativePath;
    SuVcsChangeKind kind { SuVcsChangeKind::Untouched };
};

QString cleanRoot(const QString& root)
{
    return QDir::cleanPath(root);
}

QString absoluteFor(const QString& root, const QString& relative)
{
    if (root.isEmpty() || relative.isEmpty())
    {
        return {};
    }
    return QDir::cleanPath(QDir { root }.absoluteFilePath(relative));
}

QString changeLetter(SuVcsChangeKind kind)
{
    switch (kind)
    {
    case SuVcsChangeKind::Untracked:
        return QStringLiteral("U");
    case SuVcsChangeKind::Added:
        return QStringLiteral("A");
    case SuVcsChangeKind::Modified:
        return QStringLiteral("M");
    case SuVcsChangeKind::Deleted:
        return QStringLiteral("D");
    case SuVcsChangeKind::Renamed:
        return QStringLiteral("R");
    case SuVcsChangeKind::Copied:
        return QStringLiteral("C");
    case SuVcsChangeKind::TypeChanged:
        return QStringLiteral("T");
    case SuVcsChangeKind::Unmerged:
        return QStringLiteral("!");
    case SuVcsChangeKind::Untouched:
        break;
    }
    return QStringLiteral(" ");
}

QString changeKindName(SuVcsChangeKind kind)
{
    switch (kind)
    {
    case SuVcsChangeKind::Untracked:
        return SuVcsChangesModel::tr("untracked");
    case SuVcsChangeKind::Added:
        return SuVcsChangesModel::tr("added");
    case SuVcsChangeKind::Modified:
        return SuVcsChangesModel::tr("modified");
    case SuVcsChangeKind::Deleted:
        return SuVcsChangesModel::tr("deleted");
    case SuVcsChangeKind::Renamed:
        return SuVcsChangesModel::tr("renamed");
    case SuVcsChangeKind::Copied:
        return SuVcsChangesModel::tr("copied");
    case SuVcsChangeKind::TypeChanged:
        return SuVcsChangesModel::tr("type changed");
    case SuVcsChangeKind::Unmerged:
        return SuVcsChangesModel::tr("unmerged");
    case SuVcsChangeKind::Untouched:
        break;
    }
    return {};
}

QString repositoryName(const ChangesRepoInfo& info, const QString& root)
{
    if (!info.name.isEmpty())
    {
        return info.name;
    }
    const QString fromPath = QFileInfo { root }.fileName();
    return fromPath.isEmpty() ? root : fromPath;
}

QString repositoryBranchText(const ChangesRepoInfo& info)
{
    QString text;
    if (info.unborn)
    {
        text = SuVcsChangesModel::tr("no commits");
    }
    else if (info.detached)
    {
        text = info.head.isEmpty() ? SuVcsChangesModel::tr("detached") :
                                     SuVcsChangesModel::tr("detached at %1").arg(info.head.left(7));
    }
    else
    {
        text = info.branch.isEmpty() ? SuVcsChangesModel::tr("HEAD") : info.branch;
    }

    if (!info.detached && !info.unborn && !info.upstream.isEmpty())
    {
        text += QStringLiteral(" → ") + info.upstream;
    }
    if (info.ahead > 0)
    {
        text += QStringLiteral(" ↑%1").arg(info.ahead);
    }
    if (info.behind > 0)
    {
        text += QStringLiteral(" ↓%1").arg(info.behind);
    }
    return text;
}

QString operationName(SuVcsOperation operation)
{
    switch (operation)
    {
    case SuVcsOperation::Merge:
        return SuVcsChangesModel::tr("Merge");
    case SuVcsOperation::Rebase:
        return SuVcsChangesModel::tr("Rebase");
    case SuVcsOperation::CherryPick:
        return SuVcsChangesModel::tr("Cherry-pick");
    case SuVcsOperation::Revert:
        return SuVcsChangesModel::tr("Revert");
    case SuVcsOperation::Bisect:
        return SuVcsChangesModel::tr("Bisect");
    case SuVcsOperation::None:
        break;
    }
    return {};
}

QString repositoryLabel(const ChangesRepoInfo& info, const QString& root)
{
    const QString name = repositoryName(info, root);
    const QString branch = repositoryBranchText(info);
    QString label = branch.isEmpty() ? name : name + QStringLiteral(" — ") + branch;
    if (info.operation != SuVcsOperation::None)
    {
        label += QStringLiteral(" · ") + operationName(info.operation) + SuVcsChangesModel::tr(" in progress");
    }
    return label;
}

QString repositoryToolTip(const ChangesRepoInfo& info, const QString& root)
{
    QStringList lines;
    lines.append(root);
    const QString branch = repositoryBranchText(info);
    if (!branch.isEmpty())
    {
        lines.append(SuVcsChangesModel::tr("Branch: %1").arg(branch));
    }
    if (info.operation != SuVcsOperation::None)
    {
        lines.append(SuVcsChangesModel::tr("Operation: %1 in progress").arg(operationName(info.operation)));
    }
    return lines.join(QLatin1Char('\n'));
}

bool repositoryLess(const ChangesRepoInfo& left,
                    const QString& leftRoot,
                    const ChangesRepoInfo& right,
                    const QString& rightRoot)
{
    const int nameOrder =
        QString::compare(repositoryName(left, leftRoot), repositoryName(right, rightRoot), Qt::CaseInsensitive);
    if (nameOrder != 0)
    {
        return nameOrder < 0;
    }
    return leftRoot < rightRoot;
}

bool fileBefore(const DesiredFile& left, const DesiredFile& right)
{
    const int lowerOrder =
        QString::compare(left.relativePath.toLower(), right.relativePath.toLower(), Qt::CaseSensitive);
    if (lowerOrder != 0)
    {
        return lowerOrder < 0;
    }
    return left.relativePath < right.relativePath;
}

QList<DesiredFile> desiredFiles(const SuVcsRepositoryStatus& status, SuVcsChangesArea area)
{
    QList<DesiredFile> result;
    QSet<QString> seen;
    for (const SuVcsFileStatus& file : status.files)
    {
        if (file.path.isEmpty() || seen.contains(file.path))
        {
            continue;
        }

        const bool conflict =
            file.conflict || file.staged == SuVcsChangeKind::Unmerged || file.unstaged == SuVcsChangeKind::Unmerged;

        DesiredFile desired;
        switch (area)
        {
        case SuVcsChangesArea::Conflict:
            if (!conflict)
            {
                continue;
            }
            desired.kind = SuVcsChangeKind::Unmerged;
            break;
        case SuVcsChangesArea::Staged:
            if (conflict || !file.hasStagedChange())
            {
                continue;
            }
            desired.kind = file.staged;
            break;
        case SuVcsChangesArea::Unstaged:
            if (conflict || !file.hasUnstagedChange())
            {
                continue;
            }
            desired.kind = file.unstaged;
            break;
        }

        seen.insert(file.path);
        desired.file = file;
        desired.relativePath = file.path;
        result.append(desired);
    }

    std::sort(result.begin(), result.end(), fileBefore);
    return result;
}

bool conflictFile(const SuVcsFileStatus& file)
{
    return file.conflict || file.staged == SuVcsChangeKind::Unmerged || file.unstaged == SuVcsChangeKind::Unmerged;
}

QString groupLabel(SuVcsChangesArea area, int count)
{
    switch (area)
    {
    case SuVcsChangesArea::Conflict:
        return SuVcsChangesModel::tr("Merge Conflicts (%1)").arg(count);
    case SuVcsChangesArea::Staged:
        return SuVcsChangesModel::tr("Staged Changes (%1)").arg(count);
    case SuVcsChangesArea::Unstaged:
        break;
    }
    return SuVcsChangesModel::tr("Changes (%1)").arg(count);
}

QString fileDisplay(const DesiredFile& file)
{
    QString name = file.relativePath;
    if (file.file.directory && !name.endsWith(QLatin1Char('/')))
    {
        name += QLatin1Char('/');
    }
    return changeLetter(file.kind) + QStringLiteral("  ") + name;
}

QString fileToolTip(const DesiredFile& file, const ChangesRepoInfo& info, const QString& root)
{
    const QString absolute = absoluteFor(root, file.relativePath);
    const QString original = absoluteFor(root, file.file.originalPath);

    QStringList lines;
    lines.append(absolute);
    if (conflictFile(file.file))
    {
        lines.append(SuVcsChangesModel::tr("Conflict"));
    }
    if (file.file.staged != SuVcsChangeKind::Untouched)
    {
        lines.append(SuVcsChangesModel::tr("Staged: %1").arg(changeKindName(file.file.staged)));
    }
    if (file.file.unstaged != SuVcsChangeKind::Untouched)
    {
        lines.append(SuVcsChangesModel::tr("Unstaged: %1").arg(changeKindName(file.file.unstaged)));
    }
    if (file.file.directory)
    {
        lines.append(SuVcsChangesModel::tr("Untracked directory"));
    }
    if (file.file.submodule)
    {
        lines.append(SuVcsChangesModel::tr("Submodule"));
    }
    if (!original.isEmpty())
    {
        lines.append(SuVcsChangesModel::tr("Original: %1").arg(original));
    }

    const QString branch = repositoryBranchText(info);
    if (!branch.isEmpty())
    {
        lines.append(SuVcsChangesModel::tr("Branch: %1").arg(branch));
    }
    if (info.operation != SuVcsOperation::None)
    {
        lines.append(SuVcsChangesModel::tr("Operation: %1 in progress").arg(operationName(info.operation)));
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace

// -----------------------------------------------------------------------------

class SuVcsChangesModelPrivate
{
public:
    explicit SuVcsChangesModelPrivate(SuVcsChangesModel* interface);

    void applyStatus(const SuVcsRepositoryStatus& status);
    void applyRepositories(const QList<SuVcsRepository>& repositories);
    void removeRepositoryRow(const QString& root, bool forget);

    QcwTreeItem* insertRepositoryRow(const SuVcsRepositoryStatus& status);
    void updateRepositoryRow(QcwTreeItem* row, const SuVcsRepositoryStatus& status);
    void updateRepositoryChildren(QcwTreeItem* repository, const SuVcsRepositoryStatus& status);
    void syncNote(QcwTreeItem* repository, int note, const QString& display, const QString& tooltip);
    void syncGroup(QcwTreeItem* repository, SuVcsChangesArea area, const QList<DesiredFile>& files);
    void syncFiles(QcwTreeItem* group, const QList<DesiredFile>& files);
    void setFileItem(QcwTreeItem* item, const DesiredFile& file);
    bool updateFileItem(QcwTreeItem* item, const DesiredFile& file);
    void moveRepository(QcwTreeItem* row);
    void moveChild(QcwTreeItem* parent, QcwTreeItem* child, int target);
    void removeChildRow(QcwTreeItem* parent, QcwTreeItem* child);

    int childRowForArea(QcwTreeItem* repository, SuVcsChangesArea area) const;
    int noteRow(QcwTreeItem* repository, int note) const;
    QcwTreeItem* childWithKey(QcwTreeItem* parent, ChangesRowKind kind, int key) const;
    QModelIndex indexOfChild(QcwTreeItem* parent) const;

    void refreshCounts();
    void resetCounts();

    static ChangesItem* item(QcwTreeItem* row)
    {
        return static_cast<ChangesItem*>(row);
    }
    static const ChangesItem* item(const QcwTreeItem* row)
    {
        return static_cast<const ChangesItem*>(row);
    }

public:
    SuVcsChangesModel* owner;
    QList<QcwTreeItem*> repositories;
    QHash<QString, QcwTreeItem*> repositoryByRoot;
    QSet<QString> knownRoots;
    QStringList columnLabels { SuVcsChangesModel::tr("Resource") };
    int changeCount { 0 };
    int conflictCount { 0 };
    int errorCount { 0 };
    int truncatedCount { 0 };
};

SuVcsChangesModelPrivate::SuVcsChangesModelPrivate(SuVcsChangesModel* interface) :
    owner { interface }
{
}

void SuVcsChangesModelPrivate::applyStatus(const SuVcsRepositoryStatus& status)
{
    const QString root = cleanRoot(status.root);
    if (root.isEmpty())
    {
        return;
    }

    knownRoots.insert(root);
    const bool visible = !status.files.isEmpty() || !status.error.isEmpty() || status.truncated;
    const auto known = repositoryByRoot.constFind(root);
    if (!visible)
    {
        if (known != repositoryByRoot.constEnd())
        {
            removeRepositoryRow(root, false);
            refreshCounts();
        }
        return;
    }

    QcwTreeItem* repository = nullptr;
    if (known == repositoryByRoot.constEnd())
    {
        repository = insertRepositoryRow(status);
    }
    else
    {
        repository = known.value();
        updateRepositoryRow(repository, status);
    }

    updateRepositoryChildren(repository, status);
    refreshCounts();
}

void SuVcsChangesModelPrivate::applyRepositories(const QList<SuVcsRepository>& knownRepositories)
{
    QSet<QString> roots;
    roots.reserve(knownRepositories.size());
    for (const SuVcsRepository& repository : knownRepositories)
    {
        const QString root = cleanRoot(repository.root);
        if (!root.isEmpty())
        {
            roots.insert(root);
        }
    }
    knownRoots = roots;

    const QList<QString> applied = repositoryByRoot.keys();
    for (const QString& root : applied)
    {
        if (!roots.contains(root))
        {
            removeRepositoryRow(root, false);
        }
    }

    for (const SuVcsRepository& repository : knownRepositories)
    {
        const QString root = cleanRoot(repository.root);
        const auto known = repositoryByRoot.constFind(root);
        if (known == repositoryByRoot.constEnd())
        {
            continue;
        }

        auto* row = item(known.value());
        if (row->repo.name == repository.name)
        {
            continue;
        }

        row->repo.name = repository.name;
        const QString label = repositoryLabel(row->repo, root);
        if (row->display != label)
        {
            const int index = repositories.indexOf(known.value());
            row->display = label;
            owner->dataChanged(owner->index(index, 0), owner->index(index, 0), { Qt::DisplayRole, Qt::ToolTipRole });
            moveRepository(known.value());
        }
    }

    refreshCounts();
}

void SuVcsChangesModelPrivate::removeRepositoryRow(const QString& root, bool forget)
{
    const QString cleaned = cleanRoot(root);
    const auto known = repositoryByRoot.find(cleaned);
    if (known == repositoryByRoot.end())
    {
        if (forget)
        {
            knownRoots.remove(cleaned);
        }
        return;
    }

    QcwTreeItem* row = known.value();
    const int index = repositories.indexOf(row);
    if (index >= 0)
    {
        owner->beginRemoveRows(QModelIndex(), index, index);
        delete owner->rootItem()->takeChild(index);
        owner->endRemoveRows();
        repositories.removeAt(index);
    }
    repositoryByRoot.erase(known);
    if (forget)
    {
        knownRoots.remove(cleaned);
    }
}

QcwTreeItem* SuVcsChangesModelPrivate::insertRepositoryRow(const SuVcsRepositoryStatus& status)
{
    const QString root = cleanRoot(status.root);
    ChangesRepoInfo info;
    info.name = status.name;
    info.branch = status.branch;
    info.head = status.head;
    info.upstream = status.upstream;
    info.detached = status.detached;
    info.unborn = status.unborn;
    info.ahead = status.ahead;
    info.behind = status.behind;
    info.operation = status.operation;

    int row = repositories.size();
    for (int index = 0; index < repositories.size(); ++index)
    {
        const auto* existing = item(repositories.at(index));
        if (repositoryLess(info, root, existing->repo, existing->repositoryRoot))
        {
            row = index;
            break;
        }
    }

    auto* inserted = new ChangesItem { nullptr };
    owner->beginInsertRows(QModelIndex(), row, row);
    owner->rootItem()->insertChild(row, inserted);
    auto* repository = item(inserted);
    repository->rowKind = ChangesRowKind::Repository;
    repository->repositoryRoot = root;
    repository->repo = info;
    repository->display = repositoryLabel(info, root);
    repository->tooltip = repositoryToolTip(info, root);
    repositories.insert(row, inserted);
    repositoryByRoot.insert(root, inserted);
    owner->endInsertRows();
    return inserted;
}

void SuVcsChangesModelPrivate::updateRepositoryRow(QcwTreeItem* row, const SuVcsRepositoryStatus& status)
{
    auto* repository = item(row);
    const QString root = cleanRoot(status.root);

    ChangesRepoInfo info;
    info.name = status.name.isEmpty() ? repository->repo.name : status.name;
    info.branch = status.branch;
    info.head = status.head;
    info.upstream = status.upstream;
    info.detached = status.detached;
    info.unborn = status.unborn;
    info.ahead = status.ahead;
    info.behind = status.behind;
    info.operation = status.operation;

    const QString label = repositoryLabel(info, root);
    const QString toolTip = repositoryToolTip(info, root);
    const bool labelChanged = repository->display != label || repository->tooltip != toolTip;
    repository->repo = info;
    if (labelChanged)
    {
        repository->display = label;
        repository->tooltip = toolTip;
        const int index = repositories.indexOf(row);
        owner->dataChanged(owner->index(index, 0), owner->index(index, 0), { Qt::DisplayRole, Qt::ToolTipRole });
        moveRepository(row);
    }
}

void SuVcsChangesModelPrivate::updateRepositoryChildren(QcwTreeItem* repository, const SuVcsRepositoryStatus& status)
{
    const QString root = item(repository)->repositoryRoot;

    if (status.error.isEmpty())
    {
        syncNote(repository, ErrorNote, {}, {});
    }
    else
    {
        QString firstLine = status.error.section(QLatin1Char('\n'), 0, 0).trimmed();
        if (firstLine.isEmpty())
        {
            firstLine = SuVcsChangesModel::tr("Unknown error");
        }
        syncNote(repository, ErrorNote, SuVcsChangesModel::tr("Error: %1").arg(firstLine), status.error);
    }

    if (status.truncated)
    {
        const QString text = SuVcsChangesModel::tr("Status truncated; some changes are not shown.");
        syncNote(repository, TruncatedNote, text, text);
    }
    else
    {
        syncNote(repository, TruncatedNote, {}, {});
    }

    syncGroup(repository, SuVcsChangesArea::Conflict, desiredFiles(status, SuVcsChangesArea::Conflict));
    syncGroup(repository, SuVcsChangesArea::Staged, desiredFiles(status, SuVcsChangesArea::Staged));
    syncGroup(repository, SuVcsChangesArea::Unstaged, desiredFiles(status, SuVcsChangesArea::Unstaged));
}

void SuVcsChangesModelPrivate::syncNote(QcwTreeItem* repository,
                                        int note,
                                        const QString& display,
                                        const QString& tooltip)
{
    ChangesItem* existing = static_cast<ChangesItem*>(childWithKey(repository, ChangesRowKind::Note, note));
    if (display.isEmpty())
    {
        if (existing)
        {
            removeChildRow(repository, existing);
        }
        return;
    }

    if (!existing)
    {
        const int target = noteRow(repository, note);
        const QModelIndex parent = indexOfChild(repository);
        auto* inserted = new ChangesItem { nullptr };
        owner->beginInsertRows(parent, target, target);
        repository->insertChild(target, inserted);
        inserted->rowKind = ChangesRowKind::Note;
        inserted->note = note;
        inserted->repositoryRoot = item(repository)->repositoryRoot;
        inserted->display = display;
        inserted->tooltip = tooltip;
        owner->endInsertRows();
        return;
    }

    int row = repository->rowOfChild(existing);
    const int target = noteRow(repository, note);
    if (row != target)
    {
        moveChild(repository, existing, target);
        row = repository->rowOfChild(existing);
    }

    if (existing->display == display && existing->tooltip == tooltip)
    {
        return;
    }
    existing->display = display;
    existing->tooltip = tooltip;
    const QModelIndex parent = indexOfChild(repository);
    owner->dataChanged(owner->index(row, 0, parent), owner->index(row, 0, parent),
                       { Qt::DisplayRole, Qt::ToolTipRole });
}

void SuVcsChangesModelPrivate::syncGroup(QcwTreeItem* repository,
                                         SuVcsChangesArea area,
                                         const QList<DesiredFile>& files)
{
    ChangesItem* group = static_cast<ChangesItem*>(childWithKey(repository, ChangesRowKind::Group, int(area)));
    if (files.isEmpty())
    {
        if (group)
        {
            removeChildRow(repository, group);
        }
        return;
    }

    if (!group)
    {
        const int target = childRowForArea(repository, area);
        const QModelIndex parent = indexOfChild(repository);
        auto* inserted = new ChangesItem { nullptr };
        owner->beginInsertRows(parent, target, target);
        repository->insertChild(target, inserted);
        inserted->rowKind = ChangesRowKind::Group;
        inserted->area = int(area);
        inserted->repositoryRoot = item(repository)->repositoryRoot;
        inserted->display = groupLabel(area, files.size());
        inserted->tooltip = item(repository)->repositoryRoot;
        owner->endInsertRows();
        group = inserted;
    }
    else
    {
        int row = repository->rowOfChild(group);
        const int target = childRowForArea(repository, area);
        if (row != target)
        {
            moveChild(repository, group, target);
            row = repository->rowOfChild(group);
        }

        const QString label = groupLabel(area, files.size());
        if (group->display != label)
        {
            group->display = label;
            const QModelIndex parent = indexOfChild(repository);
            owner->dataChanged(owner->index(row, 0, parent), owner->index(row, 0, parent), { Qt::DisplayRole });
        }
    }

    syncFiles(group, files);
}

void SuVcsChangesModelPrivate::syncFiles(QcwTreeItem* group, const QList<DesiredFile>& files)
{
    QSet<QString> wanted;
    wanted.reserve(files.size());
    for (const DesiredFile& file : files)
    {
        wanted.insert(file.relativePath);
    }

    QcwTreeItem* repository = group->parent();
    const QModelIndex groupIndex = owner->index(repository->rowOfChild(group), 0, indexOfChild(repository));

    for (int row = group->childCount() - 1; row >= 0; --row)
    {
        const auto* existing = item(group->childAt(row));
        if (!wanted.contains(existing->relativePath))
        {
            owner->beginRemoveRows(groupIndex, row, row);
            delete group->takeChild(row);
            owner->endRemoveRows();
        }
    }

    for (int row = 0; row < files.size(); ++row)
    {
        const DesiredFile& file = files.at(row);
        QcwTreeItem* existing = group->childAt(row);
        if (existing && item(existing)->relativePath == file.relativePath)
        {
            if (updateFileItem(existing, file))
            {
                owner->dataChanged(owner->index(row, 0, groupIndex), owner->index(row, 0, groupIndex),
                                   { Qt::DisplayRole, Qt::ToolTipRole, SuVcsChangesRoles::StatusRole,
                                     SuVcsChangesRoles::OriginalPathRole, SuVcsChangesRoles::IsDirectoryRole });
            }
            continue;
        }

        auto* inserted = new ChangesItem { nullptr };
        owner->beginInsertRows(groupIndex, row, row);
        group->insertChild(row, inserted);
        setFileItem(inserted, file);
        owner->endInsertRows();
    }
}

void SuVcsChangesModelPrivate::setFileItem(QcwTreeItem* row, const DesiredFile& file)
{
    auto* existing = item(row);
    const auto* repository = item(row->parent()->parent());
    existing->rowKind = ChangesRowKind::File;
    existing->area = item(row->parent())->area;
    existing->repositoryRoot = repository->repositoryRoot;
    existing->relativePath = file.relativePath;
    existing->path = absoluteFor(repository->repositoryRoot, file.relativePath);
    existing->originalPath = absoluteFor(repository->repositoryRoot, file.file.originalPath);
    existing->status = int(file.kind);
    existing->summary = int(file.file.summary());
    existing->directory = file.file.directory;
    existing->display = fileDisplay(file);
    existing->tooltip = fileToolTip(file, repository->repo, repository->repositoryRoot);
}

bool SuVcsChangesModelPrivate::updateFileItem(QcwTreeItem* row, const DesiredFile& file)
{
    auto* existing = item(row);
    const auto* repository = item(row->parent()->parent());

    const QString display = fileDisplay(file);
    const QString tooltip = fileToolTip(file, repository->repo, repository->repositoryRoot);
    const QString path = absoluteFor(repository->repositoryRoot, file.relativePath);
    const QString original = absoluteFor(repository->repositoryRoot, file.file.originalPath);

    const bool changed = existing->display != display || existing->tooltip != tooltip ||
                         existing->status != int(file.kind) || existing->originalPath != original ||
                         existing->directory != file.file.directory;
    existing->display = display;
    existing->tooltip = tooltip;
    existing->path = path;
    existing->originalPath = original;
    existing->status = int(file.kind);
    existing->summary = int(file.file.summary());
    existing->directory = file.file.directory;
    return changed;
}

void SuVcsChangesModelPrivate::moveRepository(QcwTreeItem* row)
{
    const int current = repositories.indexOf(row);
    if (current < 0)
    {
        return;
    }

    const auto* moving = item(row);
    int target = 0;
    for (int index = 0; index < repositories.size(); ++index)
    {
        if (index == current)
        {
            continue;
        }
        const auto* other = item(repositories.at(index));
        if (repositoryLess(other->repo, other->repositoryRoot, moving->repo, moving->repositoryRoot))
        {
            ++target;
        }
    }

    if (target == current)
    {
        return;
    }

    moveChild(owner->rootItem(), row, target);
    repositories.move(current, target);
}

void SuVcsChangesModelPrivate::moveChild(QcwTreeItem* parent, QcwTreeItem* child, int target)
{
    const int row = parent->rowOfChild(child);
    if (row < 0 || row == target)
    {
        return;
    }

    const QModelIndex parentIndex = indexOfChild(parent);
    // beginMoveRows() counts the destination in the numbering from before the row is taken
    // out, so moving down names the row it steps over rather than the row it lands on.
    const int destination = target > row ? target + 1 : target;
    owner->beginMoveRows(parentIndex, row, row, parentIndex, destination);
    QcwTreeItem* moved = parent->takeChild(row);
    parent->insertChild(target, moved);
    owner->endMoveRows();
}

void SuVcsChangesModelPrivate::removeChildRow(QcwTreeItem* parent, QcwTreeItem* child)
{
    const int row = parent->rowOfChild(child);
    if (row < 0)
    {
        return;
    }

    const QModelIndex parentIndex = indexOfChild(parent);
    owner->beginRemoveRows(parentIndex, row, row);
    delete parent->takeChild(row);
    owner->endRemoveRows();
}

int SuVcsChangesModelPrivate::childRowForArea(QcwTreeItem* repository, SuVcsChangesArea area) const
{
    int row = 0;
    if (childWithKey(repository, ChangesRowKind::Note, ErrorNote))
    {
        ++row;
    }
    if (childWithKey(repository, ChangesRowKind::Note, TruncatedNote))
    {
        ++row;
    }
    for (int earlier = int(SuVcsChangesArea::Conflict); earlier < int(area); ++earlier)
    {
        if (childWithKey(repository, ChangesRowKind::Group, earlier))
        {
            ++row;
        }
    }
    return row;
}

int SuVcsChangesModelPrivate::noteRow(QcwTreeItem* repository, int note) const
{
    if (note == ErrorNote)
    {
        return 0;
    }
    return childWithKey(repository, ChangesRowKind::Note, ErrorNote) ? 1 : 0;
}

QcwTreeItem* SuVcsChangesModelPrivate::childWithKey(QcwTreeItem* parent, ChangesRowKind kind, int key) const
{
    if (!parent)
    {
        return nullptr;
    }
    for (int row = 0; row < parent->childCount(); ++row)
    {
        QcwTreeItem* child = parent->childAt(row);
        const auto* existing = item(child);
        if (existing->rowKind != kind)
        {
            continue;
        }
        if (kind == ChangesRowKind::Note && existing->note != key)
        {
            continue;
        }
        if (kind == ChangesRowKind::Group && existing->area != key)
        {
            continue;
        }
        return child;
    }
    return nullptr;
}

QModelIndex SuVcsChangesModelPrivate::indexOfChild(QcwTreeItem* parent) const
{
    if (!parent)
    {
        return {};
    }
    if (parent->parent() == owner->rootItem())
    {
        return owner->index(repositories.indexOf(parent), 0);
    }
    QcwTreeItem* repository = parent->parent();
    if (!repository)
    {
        return {};
    }
    return owner->index(repository->rowOfChild(parent), 0, owner->index(repositories.indexOf(repository), 0));
}

void SuVcsChangesModelPrivate::refreshCounts()
{
    int changes = 0;
    int conflicts = 0;
    int errors = 0;
    int truncated = 0;
    QSet<QString> changedPaths;
    QSet<QString> conflictPaths;

    for (QcwTreeItem* repository : repositories)
    {
        for (int row = 0; row < repository->childCount(); ++row)
        {
            const auto* child = item(repository->childAt(row));
            if (child->rowKind == ChangesRowKind::Note)
            {
                if (child->note == ErrorNote)
                {
                    ++errors;
                }
                else if (child->note == TruncatedNote)
                {
                    ++truncated;
                }
                continue;
            }
            if (child->rowKind != ChangesRowKind::Group)
            {
                continue;
            }

            if (child->area == int(SuVcsChangesArea::Conflict))
            {
                conflicts += repository->childAt(row)->childCount();
            }
            else
            {
                QcwTreeItem* group = repository->childAt(row);
                for (int file = 0; file < group->childCount(); ++file)
                {
                    changedPaths.insert(child->repositoryRoot + QLatin1Char('\n') +
                                        item(group->childAt(file))->relativePath);
                }
            }
        }
    }

    conflictCount = conflicts;
    changeCount = changedPaths.size();
    errorCount = errors;
    truncatedCount = truncated;
}

void SuVcsChangesModelPrivate::resetCounts()
{
    changeCount = 0;
    conflictCount = 0;
    errorCount = 0;
    truncatedCount = 0;
}

// -----------------------------------------------------------------------------

SuVcsChangesModel::SuVcsChangesModel(QObject* parent) :
    QcwTreeModel { parent }, impl { new SuVcsChangesModelPrivate { this } }
{
}

SuVcsChangesModel::~SuVcsChangesModel()
{
    delete impl;
}

void SuVcsChangesModel::setRepositories(const QList<SuVcsRepository>& repositories)
{
    impl->applyRepositories(repositories);
    emit changed();
}

void SuVcsChangesModel::setStatus(const SuVcsRepositoryStatus& status)
{
    impl->applyStatus(status);
    emit changed();
}

void SuVcsChangesModel::removeRepository(const QString& root)
{
    impl->removeRepositoryRow(root, true);
    impl->refreshCounts();
    emit changed();
}

void SuVcsChangesModel::clear()
{
    clearData();
    impl->knownRoots.clear();
    emit changed();
}

int SuVcsChangesModel::repositoryCount() const
{
    return impl->repositories.size();
}

int SuVcsChangesModel::knownRepositoryCount() const
{
    return impl->knownRoots.size();
}

int SuVcsChangesModel::changeCount() const
{
    return impl->changeCount;
}

int SuVcsChangesModel::conflictCount() const
{
    return impl->conflictCount;
}

int SuVcsChangesModel::errorCount() const
{
    return impl->errorCount;
}

int SuVcsChangesModel::truncatedCount() const
{
    return impl->truncatedCount;
}

QString SuVcsChangesModel::operationSummary() const
{
    QStringList names;
    for (const QcwTreeItem* row : std::as_const(impl->repositories))
    {
        const auto* item = static_cast<const ChangesItem*>(row);
        if (!item || item->repo.operation == SuVcsOperation::None)
        {
            continue;
        }
        const QString name = operationName(item->repo.operation);
        if (!names.contains(name))
        {
            names.append(name);
        }
    }
    return names.isEmpty() ? QString {} : tr("%1 in progress").arg(names.join(QStringLiteral(", ")));
}

bool SuVcsChangesModel::isGroup(const QModelIndex& index) const
{
    if (!index.isValid() || index.column() != 0)
    {
        return false;
    }
    const QcwTreeItem* row = itemForIndex(index);
    return row && static_cast<const ChangesItem*>(row)->rowKind == ChangesRowKind::Group;
}

QVariant SuVcsChangesModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.column() != 0)
    {
        return {};
    }

    const QcwTreeItem* row = itemForIndex(index);
    if (!row)
    {
        return {};
    }
    const auto* item = static_cast<const ChangesItem*>(row);

    switch (role)
    {
    case Qt::DisplayRole:
        return item->display;
    case Qt::ForegroundRole:
        if (item->rowKind == ChangesRowKind::File)
        {
            return SuVcsStatusColors::accent(static_cast<SuVcsSummaryStatus>(item->summary));
        }
        return {};
    case Qt::ToolTipRole:
    case SuVcsChangesRoles::ToolTipRole:
        return item->tooltip;
    case SuVcsChangesRoles::IsGroupRole:
        return item->rowKind == ChangesRowKind::Group;
    case SuVcsChangesRoles::RepositoryRootRole:
        return item->repositoryRoot;
    case SuVcsChangesRoles::AreaRole:
        return item->area;
    case SuVcsChangesRoles::PathRole:
        return item->path;
    case SuVcsChangesRoles::OriginalPathRole:
        return item->originalPath;
    case SuVcsChangesRoles::StatusRole:
        return item->status;
    case SuVcsChangesRoles::IsDirectoryRole:
        return item->rowKind == ChangesRowKind::File && item->directory;
    default:
        break;
    }
    return {};
}

QcwTreeItem* SuVcsChangesModel::createItem() const
{
    return new ChangesItem { nullptr };
}

const QStringList& SuVcsChangesModel::columnLabels() const
{
    return impl->columnLabels;
}

void SuVcsChangesModel::clearExtraData()
{
    impl->repositories.clear();
    impl->repositoryByRoot.clear();
    impl->resetCounts();
}

QT_END_NAMESPACE
