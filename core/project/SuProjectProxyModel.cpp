// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectProxyModel.h"

#include "SuProjectItem.h"
#include "SuProjectModel.h"
#include "SuProjectModelTypes.h"

#include <QAbstractItemModel>
#include <QString>

#include <utility>

QT_BEGIN_NAMESPACE

SuProjectProxyModel::SuProjectProxyModel(QObject* parent) :
    QcwTreeProxyModel { parent }, mFilters { new SuProjectFilterState { this } }
{
    followFilterState();
}

SuProjectProxyModel::SuProjectProxyModel(SuProjectFilterState* filters, QObject* parent) :
    QcwTreeProxyModel { parent }, mFilters { filters ? filters : new SuProjectFilterState { this } }
{
    followFilterState();
}

SuProjectFilterState* SuProjectProxyModel::filterState() const
{
    return mFilters;
}

void SuProjectProxyModel::followFilterState()
{
    if (!mFilters)
    {
        return;
    }

    QObject::connect(mFilters, &SuProjectFilterState::changed, this, [this]()
    {
        refilter();
    });
}

void SuProjectProxyModel::setSourceModel(QAbstractItemModel* model)
{
    if (model == sourceModel())
    {
        return;
    }

    for (const QMetaObject::Connection& connection : std::as_const(mSourceConnections))
    {
        QObject::disconnect(connection);
    }
    mSourceConnections.clear();
    mSourceMutating = false;
    mBatchingSourceUpdate = false;

    QcwTreeProxyModel::setSourceModel(model);
    if (!model)
    {
        return;
    }

    // QSortFilterProxyModel asks the filter gate about rows while it updates its mapping. A
    // source item that a rowsAboutToBeRemoved already took out of the tree is gone by the time
    // its index reaches the gate, so dereferencing it would read freed memory. The flag makes
    // the gate accept everything for that narrow window; rowsRemoved refilters afterwards.
    mSourceConnections.append(QObject::connect(model, &QAbstractItemModel::rowsAboutToBeRemoved, this, [this]()
    {
        mSourceMutating = true;
    }));
    mSourceConnections.append(QObject::connect(model, &QAbstractItemModel::rowsRemoved, this, [this]()
    {
        mSourceMutating = false;
        refilter();
    }));
    mSourceConnections.append(QObject::connect(model, &QAbstractItemModel::modelAboutToBeReset, this, [this]()
    {
        mSourceMutating = true;
    }));
    mSourceConnections.append(QObject::connect(model, &QAbstractItemModel::modelReset, this, [this]()
    {
        mSourceMutating = false;
        refilter();
    }));

    if (auto* projectModel = qobject_cast<SuProjectModel*>(model))
    {
        mSourceConnections.append(QObject::connect(projectModel, &SuProjectModel::directoryRefreshBatchStarted, this,
                                                   [this]()
        {
            mBatchingSourceUpdate = true;
        }));
        mSourceConnections.append(QObject::connect(projectModel, &SuProjectModel::directoryRefreshBatchFinished, this,
                                                   [this]()
        {
            mBatchingSourceUpdate = false;
            refilter();
        }));
    }
}

void SuProjectProxyModel::refilter()
{
    if (!sourceModel() || mBatchingSourceUpdate)
    {
        return;
    }

    beginFilterChange();
    endFilterChange(Direction::Rows);
}

bool SuProjectProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    // A watcher burst rewrites many directories at once. Accept the rows without consulting the
    // dynamic filter cache so QSortFilterProxyModel does not rebuild it per directory; the one
    // refilter at batch end applies the filter. Keeping the rows mapped during the batch also
    // lets the view's expansion restore find the refreshed subtree.
    if (mBatchingSourceUpdate && !filterText().isEmpty())
    {
        return true;
    }
    return QcwTreeProxyModel::filterAcceptsRow(sourceRow, sourceParent);
}

bool SuProjectProxyModel::lessThan(const QModelIndex& left, const QModelIndex& right) const
{
    if (left.column() != 0 || right.column() != 0)
    {
        return QcwTreeProxyModel::lessThan(left, right);
    }

    const bool leftIsFile = left.data(SuProjectItemRoles::NodeTypeRole).toBool();
    const bool rightIsFile = right.data(SuProjectItemRoles::NodeTypeRole).toBool();
    if (leftIsFile != rightIsFile)
    {
        return !leftIsFile;
    }

    // DisplayRole carries the VCS branch on a project row; sorting must stay by the project
    // name, so compare the editable name instead.
    const QString leftName = left.data(Qt::EditRole).toString();
    const QString rightName = right.data(Qt::EditRole).toString();
    const int comparison = QString::compare(leftName, rightName, Qt::CaseInsensitive);
    return comparison != 0 ? comparison < 0 : leftName < rightName;
}

bool SuProjectProxyModel::isRowExcluded(const QModelIndex& sourceIndex) const
{
    if (!mFilters || mSourceMutating || !sourceIndex.isValid() || sourceIndex.column() != 0)
    {
        return false;
    }

    const auto* projectModel = qobject_cast<const SuProjectModel*>(sourceModel());
    if (!projectModel)
    {
        return false;
    }

    const SuProjectItem* item = projectModel->itemFromIndex(sourceIndex);
    if (!item || item->isVirtualNode)
    {
        return false;
    }

    // A project row is a top-level row. It is never hidden by name, so a project called
    // "build" stays reachable; only the optional closed-project filter hides it.
    if (item->isProjectNode())
    {
        return item->isProjectClosed && mFilters->hidesClosedProjects();
    }

    return mFilters->matchesPath(item->path, item->name, item->isFile);
}

QT_END_NAMESPACE
