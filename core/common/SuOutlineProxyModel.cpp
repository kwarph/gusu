// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuOutlineProxyModel.h"

#include <QcwTopicService.h>

#include <functional>

QT_BEGIN_NAMESPACE

SuOutlineProxyModel::SuOutlineProxyModel(QObject* parent) :
    QcwTreeProxyModel { parent }
{
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString { SuOutlineFilterKeys::ChangedTopic }, this, [this](const QVariantMap&)
        {
            reloadFilterState();
            refilter();
        });
    }
}

QList<SuOutlineFilterItem> SuOutlineProxyModel::filterItems() const
{
    return mFilterItems;
}

void SuOutlineProxyModel::setFilterItems(const QList<SuOutlineFilterItem>& items)
{
    mFilterItems = items;
    reloadFilterState();
    refilter();
}

bool SuOutlineProxyModel::isFilterEnabled(const QString& settingKey) const
{
    return !mHiddenKeys.contains(settingKey);
}

void SuOutlineProxyModel::setFilterEnabled(const QString& settingKey, bool enabled)
{
    if (settingKey.isEmpty())
    {
        return;
    }

    setOutlineFilterEnabled(settingKey, enabled);
    if (enabled)
    {
        mHiddenKeys.remove(settingKey);
    }
    else
    {
        mHiddenKeys.insert(settingKey);
    }

    refilter();

    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->publish(QString { SuOutlineFilterKeys::ChangedTopic });
    }
}

QModelIndex SuOutlineProxyModel::indexForPosition(int position, int anchor) const
{
    if (!sourceModel() || position < 0)
    {
        return {};
    }

    QModelIndex sourceIndex = deepestIndexAt(position);
    if (!sourceIndex.isValid() && anchor >= 0 && anchor != position)
    {
        sourceIndex = deepestIndexAt(anchor);
    }

    return sourceIndex.isValid() ? mapFromSource(sourceIndex) : QModelIndex {};
}

int SuOutlineProxyModel::highlightEndForIndex(const QModelIndex& index) const
{
    if (!index.isValid())
    {
        return -1;
    }

    const QVariant value = index.data(SuOutlineRoles::HighlightEndRole);
    return value.isValid() ? value.toInt() : -1;
}

int SuOutlineProxyModel::positionForIndex(const QModelIndex& index) const
{
    if (!index.isValid())
    {
        return -1;
    }

    const QVariant value = index.data(SuOutlineRoles::PositionRole);
    return value.isValid() ? value.toInt() : -1;
}

void SuOutlineProxyModel::refresh()
{
    if (!mActive)
    {
        return;
    }

    doRefresh();
}

void SuOutlineProxyModel::setActive(bool active)
{
    if (mActive == active)
    {
        return;
    }

    mActive = active;
    if (active)
    {
        // Another window may have toggled a filter while this model was detached.
        reloadFilterState();
        refilter();
    }

    onActiveChanged(active);
}

bool SuOutlineProxyModel::isRowExcluded(const QModelIndex& sourceIndex) const
{
    const QStringList keys = sourceIndex.data(SuOutlineRoles::FilterKeysRole).toStringList();
    if (!keys.isEmpty())
    {
        for (const QString& key : keys)
        {
            if (mHiddenKeys.contains(key))
            {
                return true;
            }
        }
        return false;
    }

    const QString key = sourceIndex.data(SuOutlineRoles::FilterKeyRole).toString();
    return !key.isEmpty() && mHiddenKeys.contains(key);
}

void SuOutlineProxyModel::reloadFilterState()
{
    mHiddenKeys.clear();
    for (const SuOutlineFilterItem& item : mFilterItems)
    {
        const QString key = QString { item.settingKey };
        if (!key.isEmpty() && !isOutlineFilterEnabled(key))
        {
            mHiddenKeys.insert(key);
        }
    }
}

void SuOutlineProxyModel::refilter()
{
    if (!sourceModel())
    {
        return;
    }

    beginFilterChange();
    endFilterChange(Direction::Rows);
}

QModelIndex SuOutlineProxyModel::deepestIndexAt(int position) const
{
    QAbstractItemModel* model = sourceModel();
    if (!model)
    {
        return {};
    }

    const std::function<QModelIndex(const QModelIndex&)> find = [&](const QModelIndex& parent) -> QModelIndex
    {
        QModelIndex best;
        const int rows = model->rowCount(parent);
        for (int row = 0; row < rows; ++row)
        {
            const QModelIndex index = model->index(row, 0, parent);
            const QVariant startValue = index.data(SuOutlineRoles::RangeStartRole);
            const QVariant endValue = index.data(SuOutlineRoles::RangeEndRole);
            if (!startValue.isValid() || !endValue.isValid())
            {
                continue;
            }

            if (position < startValue.toInt() || position > endValue.toInt())
            {
                continue;
            }

            best = index;
            const QModelIndex deeper = find(index);
            if (deeper.isValid())
            {
                best = deeper;
            }
        }

        return best;
    };

    return find(QModelIndex {});
}

QT_END_NAMESPACE
