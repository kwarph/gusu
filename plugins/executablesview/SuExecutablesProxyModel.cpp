// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuExecutablesProxyModel.h"

#include "SuExecutablesModel.h"

QT_BEGIN_NAMESPACE

SuExecutablesProxyModel::SuExecutablesProxyModel(QObject* parent) :
    QcwTreeProxyModel { parent }
{
}

void SuExecutablesProxyModel::setSourceModel(QAbstractItemModel* model)
{
    for (const QMetaObject::Connection& connection : mModelConnections)
    {
        QObject::disconnect(connection);
    }
    mModelConnections.clear();

    QcwTreeProxyModel::setSourceModel(model);
    if (!model)
    {
        return;
    }

    // A group's own accepted state can depend on whether its children are visible (a
    // configuration whose only test rows are hidden). QSortFilterProxyModel does not
    // necessarily re-ask the parent when a child changes, so refilter on structural edits.
    mModelConnections.append(connect(model, &QAbstractItemModel::rowsInserted, this, [this]()
    {
        refilter();
    }));
    mModelConnections.append(connect(model, &QAbstractItemModel::rowsRemoved, this, [this]()
    {
        refilter();
    }));
    mModelConnections.append(connect(model, &QAbstractItemModel::modelReset, this, [this]()
    {
        refilter();
    }));
}

void SuExecutablesProxyModel::refilter()
{
    if (!sourceModel())
    {
        return;
    }
    beginFilterChange();
    endFilterChange(Direction::Rows);
}

bool SuExecutablesProxyModel::showTests() const
{
    return mShowTests;
}

void SuExecutablesProxyModel::setShowTests(bool show)
{
    if (mShowTests == show)
    {
        return;
    }

    beginFilterChange();
    mShowTests = show;
    endFilterChange(Direction::Rows);
}

bool SuExecutablesProxyModel::isRowExcluded(const QModelIndex& sourceIndex) const
{
    if (mShowTests || !sourceIndex.isValid())
    {
        return false;
    }

    return sourceIndex.data(SuExecutablesModel::IsTestRole).toBool() ||
           sourceIndex.data(SuExecutablesModel::IsTestsGroupRole).toBool();
}

bool SuExecutablesProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    const QModelIndex sourceIndex = sourceModel()->index(sourceRow, 0, sourceParent);
    if (!sourceIndex.isValid() || isRowExcluded(sourceIndex))
    {
        return false;
    }

    if (!QcwTreeProxyModel::filterAcceptsRow(sourceRow, sourceParent))
    {
        return false;
    }

    // With no search text the base accepts every non-excluded group even when its children are
    // all hidden. Keep a configuration/project only when at least one visible row remains.
    if (filterText().isEmpty() && sourceModel()->rowCount(sourceIndex) > 0)
    {
        return hasVisibleChild(sourceIndex);
    }

    return true;
}

bool SuExecutablesProxyModel::matchesAdditionalConditions(const QModelIndex& sourceIndex,
                                                          const QString& filterText) const
{
    return sourceIndex.data(SuExecutablesModel::PathRole).toString().contains(filterText, filterCaseSensitivity());
}

bool SuExecutablesProxyModel::hasVisibleChild(const QModelIndex& sourceIndex) const
{
    const QAbstractItemModel* model = sourceModel();
    const int rows = model->rowCount(sourceIndex);
    for (int row = 0; row < rows; ++row)
    {
        const QModelIndex child = model->index(row, 0, sourceIndex);
        if (!child.isValid() || isRowExcluded(child))
        {
            continue;
        }
        if (model->rowCount(child) == 0 || hasVisibleChild(child))
        {
            return true;
        }
    }
    return false;
}

QT_END_NAMESPACE
