// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsCommitFilesModel.h"

#include "SuVcsStatusColors.h"

#include <QcwTreeItem.h>

#include <QColor>
#include <QDir>
#include <QStringList>

QT_BEGIN_NAMESPACE

namespace
{

QString changeKindLetter(SuVcsChangeKind kind)
{
    switch (kind)
    {
    case SuVcsChangeKind::Added:
        return QStringLiteral("A");
    case SuVcsChangeKind::Deleted:
        return QStringLiteral("D");
    case SuVcsChangeKind::Renamed:
        return QStringLiteral("R");
    case SuVcsChangeKind::Copied:
        return QStringLiteral("C");
    case SuVcsChangeKind::TypeChanged:
        return QStringLiteral("T");
    case SuVcsChangeKind::Untracked:
        return QStringLiteral("?");
    case SuVcsChangeKind::Unmerged:
        return QStringLiteral("U");
    case SuVcsChangeKind::Modified:
    case SuVcsChangeKind::Untouched:
        break;
    }
    return QStringLiteral("M");
}

SuVcsSummaryStatus summaryStatusFor(SuVcsChangeKind kind)
{
    switch (kind)
    {
    case SuVcsChangeKind::Added:
    case SuVcsChangeKind::Untracked:
        return SuVcsSummaryStatus::New;
    case SuVcsChangeKind::Deleted:
        return SuVcsSummaryStatus::Deleted;
    case SuVcsChangeKind::Renamed:
    case SuVcsChangeKind::Copied:
        return SuVcsSummaryStatus::Renamed;
    case SuVcsChangeKind::Unmerged:
        return SuVcsSummaryStatus::Conflicted;
    case SuVcsChangeKind::Modified:
    case SuVcsChangeKind::TypeChanged:
        return SuVcsSummaryStatus::Modified;
    case SuVcsChangeKind::Untouched:
        break;
    }
    return SuVcsSummaryStatus::Untouched;
}

QString changeKindName(SuVcsChangeKind kind)
{
    switch (kind)
    {
    case SuVcsChangeKind::Added:
        return SuVcsCommitFilesModel::tr("Added");
    case SuVcsChangeKind::Deleted:
        return SuVcsCommitFilesModel::tr("Deleted");
    case SuVcsChangeKind::Renamed:
        return SuVcsCommitFilesModel::tr("Renamed");
    case SuVcsChangeKind::Copied:
        return SuVcsCommitFilesModel::tr("Copied");
    case SuVcsChangeKind::TypeChanged:
        return SuVcsCommitFilesModel::tr("Type changed");
    case SuVcsChangeKind::Untracked:
        return SuVcsCommitFilesModel::tr("Untracked");
    case SuVcsChangeKind::Unmerged:
        return SuVcsCommitFilesModel::tr("Unmerged");
    case SuVcsChangeKind::Modified:
    case SuVcsChangeKind::Untouched:
        break;
    }
    return SuVcsCommitFilesModel::tr("Modified");
}

class SuVcsCommitFileItem final : public QcwTreeItem
{
public:
    using QcwTreeItem::QcwTreeItem;

    SuVcsCommitFile file;
};

} // namespace

SuVcsCommitFilesModel::SuVcsCommitFilesModel(QObject* parent) :
    QcwTreeModel { parent }
{
    retranslate();
}

void SuVcsCommitFilesModel::retranslate()
{
    mColumnLabels = { tr("File") };
}

void SuVcsCommitFilesModel::setFiles(const QList<SuVcsCommitFile>& files)
{
    beginResetModel();
    rootItem()->clearChildren();
    for (const SuVcsCommitFile& file : files)
    {
        auto* item = static_cast<SuVcsCommitFileItem*>(createItem());
        item->file = file;
        rootItem()->addChild(item);
    }
    endResetModel();
}

void SuVcsCommitFilesModel::setRepositoryRoot(const QString& root)
{
    mRepositoryRoot = root;
}

void SuVcsCommitFilesModel::clearFiles()
{
    if (rootItem()->childCount() == 0)
    {
        return;
    }
    beginResetModel();
    rootItem()->clearChildren();
    endResetModel();
}

QVariant SuVcsCommitFilesModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.column() < 0 || index.column() >= ColumnCount)
    {
        return {};
    }

    const auto* item = static_cast<const SuVcsCommitFileItem*>(itemForIndex(index));
    if (!item)
    {
        return {};
    }

    const SuVcsCommitFile& file = item->file;
    switch (role)
    {
    case Qt::DisplayRole:
    case Qt::EditRole:
        // The same shape the Changes panel uses for a file row: "M  <relative path>".
        if (index.column() == File)
        {
            return changeKindLetter(file.kind) + QStringLiteral("  ") + file.path;
        }
        break;
    case Qt::ForegroundRole:
    {
        const QColor accent = SuVcsStatusColors::accent(summaryStatusFor(file.kind));
        return accent.isValid() ? QVariant { accent } : QVariant {};
    }
    case Qt::ToolTipRole:
        if (index.column() == File)
        {
            const auto absolutePath = [this](const QString& relative)
            {
                return mRepositoryRoot.isEmpty() ? relative :
                                                   QDir { mRepositoryRoot }.absoluteFilePath(relative);
            };

            QStringList lines;
            lines.append(QDir::toNativeSeparators(absolutePath(file.path)));
            lines.append(changeKindName(file.kind));
            if (!file.originalPath.isEmpty())
            {
                lines.append(tr("Original: %1").arg(
                    QDir::toNativeSeparators(absolutePath(file.originalPath))));
            }
            return lines.join(QLatin1Char('\n'));
        }
        break;
    case SuVcsCommitFileRoles::FilePathRole:
        return file.path;
    case SuVcsCommitFileRoles::OriginalPathRole:
        return file.originalPath;
    case SuVcsCommitFileRoles::ChangeKindRole:
        return static_cast<int>(file.kind);
    case SuVcsCommitFileRoles::FileIndexRole:
        return index.row();
    default:
        break;
    }

    return {};
}

const SuVcsCommitFile* SuVcsCommitFilesModel::fileAt(int row) const
{
    const QcwTreeItem* item = rootItem()->childAt(row);
    if (!item)
    {
        return nullptr;
    }
    return &static_cast<const SuVcsCommitFileItem*>(item)->file;
}

int SuVcsCommitFilesModel::rowOfPath(const QString& relativePath) const
{
    if (relativePath.isEmpty())
    {
        return -1;
    }
    const int rows = rootItem()->childCount();
    for (int row = 0; row < rows; ++row)
    {
        const auto* item = static_cast<const SuVcsCommitFileItem*>(rootItem()->childAt(row));
        if (item && item->file.path == relativePath)
        {
            return row;
        }
    }
    return -1;
}

int SuVcsCommitFilesModel::count() const
{
    return rootItem()->childCount();
}

QcwTreeItem* SuVcsCommitFilesModel::createItem() const
{
    return new SuVcsCommitFileItem;
}

const QStringList& SuVcsCommitFilesModel::columnLabels() const
{
    return mColumnLabels;
}

void SuVcsCommitFilesModel::clearExtraData()
{
    // The rows own the SuVcsCommitFile values; dropping the items drops them.
}

QT_END_NAMESPACE
