// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuOutlineModel.h"

#include <QcwTreeItem.h>

QT_BEGIN_NAMESPACE

namespace
{
/**
 * The row of SuOutlineModel: the base item's place in the tree plus the entry's data.
 *
 * The model owns it like any other QcwTreeItem; nothing outside the model sees the type, and
 * removeRows()/clearData() delete it with its subtree.
 */
class SuOutlineItem : public QcwTreeItem
{
public:
    using QcwTreeItem::QcwTreeItem;

    SuOutlineEntry entry;
};
} // namespace

SuOutlineModel::SuOutlineModel(QObject* parent) :
    QcwTreeModel { parent }, mColumnLabels { tr("Name") }
{
}

void SuOutlineModel::clearRows()
{
    clearData();
}

QModelIndex SuOutlineModel::addEntry(const SuOutlineEntry& entry, const QModelIndex& parent)
{
    if (parent.isValid() && parent.column() != 0)
    {
        return {};
    }

    QcwTreeItem* parentItem = itemForIndex(parent);
    if (!parentItem)
    {
        return {};
    }

    const int row = parentItem->childCount();
    auto* item = new SuOutlineItem;
    item->entry = entry;

    beginInsertRows(parent, row, row);
    parentItem->addChild(item);
    endInsertRows();

    return index(row, 0, parent);
}

QVariant SuOutlineModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.column() != 0)
    {
        return {};
    }

    const auto* item = static_cast<const SuOutlineItem*>(itemForIndex(index));
    if (!item)
    {
        return {};
    }

    switch (role)
    {
    case Qt::DisplayRole:
        return item->entry.display.isEmpty() ? item->entry.name : item->entry.display;

    case Qt::DecorationRole:
        return item->entry.icon.isNull() ? QVariant {} : QVariant { item->entry.icon };

    case Qt::ToolTipRole:
        // The row text is often elided in a narrow Outline panel; the tooltip repeats the full
        // display text so the complete signature is reachable on hover. The raw language detail
        // stays in SuOutlineEntry for models that need it, but it is not the tooltip.
        return item->entry.display.isEmpty() ? QVariant { item->entry.name } : QVariant { item->entry.display };

    case SuOutlineRoles::FilterKeyRole:
        return item->entry.filterKey.isEmpty() ? QVariant {} : QVariant { QString { item->entry.filterKey } };

    case SuOutlineRoles::FilterKeysRole:
    {
        QStringList keys;
        if (!item->entry.filterKey.isEmpty())
        {
            keys.append(QString { item->entry.filterKey });
        }
        keys.append(item->entry.filterKeys);
        keys.removeDuplicates();
        return keys.isEmpty() ? QVariant {} : QVariant { keys };
    }

    case SuOutlineRoles::PositionRole:
        return item->entry.position >= 0 ? QVariant { item->entry.position } : QVariant {};

    case SuOutlineRoles::RangeStartRole:
        return item->entry.rangeStart >= 0 ? QVariant { item->entry.rangeStart } : QVariant {};

    case SuOutlineRoles::RangeEndRole:
        return item->entry.rangeEnd >= 0 ? QVariant { item->entry.rangeEnd } : QVariant {};

    case SuOutlineRoles::HighlightEndRole:
        return item->entry.highlightEnd >= 0 ? QVariant { item->entry.highlightEnd } : QVariant {};

    default:
        return {};
    }
}

QcwTreeItem* SuOutlineModel::createItem() const
{
    return new SuOutlineItem;
}

const QStringList& SuOutlineModel::columnLabels() const
{
    return mColumnLabels;
}

void SuOutlineModel::clearExtraData()
{
}

QT_END_NAMESPACE
