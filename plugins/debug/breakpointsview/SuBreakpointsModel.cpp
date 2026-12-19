// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBreakpointsModel.h"

#include "SuBreakpointManager.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuProjectManager.h"

#include <QColor>
#include <QFileInfo>

#include <algorithm>

namespace
{
/// The first column shows a workspace path, so the file name is the primary alphabetical key
/// and the line and full path keep same-name files stable.
void sortByFileNameLine(QList<SuBreakpoint>& breakpoints)
{
    std::sort(breakpoints.begin(), breakpoints.end(), [](const SuBreakpoint& left, const SuBreakpoint& right)
    {
        const int comparison = QString::compare(QFileInfo { left.path }.fileName(), QFileInfo { right.path }.fileName(),
                                                Qt::CaseInsensitive);
        if (comparison != 0)
        {
            return comparison < 0;
        }
        if (left.line != right.line)
        {
            return left.line < right.line;
        }
        return left.path < right.path;
    });
}
} // namespace

QT_BEGIN_NAMESPACE

SuBreakpointsModel::SuBreakpointsModel(QObject* parent) :
    QcwTableModel { parent }
{
    resetColumns({ tr("Breakpoint"), tr("Condition"), tr("Hit Count") },
                 { QcwTableDataType::String, QcwTableDataType::String, QcwTableDataType::String });
}

SuBreakpointsModel::~SuBreakpointsModel() = default;

void SuBreakpointsModel::setManager(SuBreakpointManager* manager)
{
    if (mManager == manager)
    {
        return;
    }
    if (mChangedConnection)
    {
        QObject::disconnect(mChangedConnection);
        mChangedConnection = {};
    }
    mManager = manager;
    if (mManager)
    {
        mChangedConnection = QObject::connect(mManager, &SuBreakpointManager::changed, this, [this]()
        {
            refresh();
        });
    }
    rebuild();
}

SuBreakpointManager* SuBreakpointsModel::manager() const
{
    return mManager;
}

bool SuBreakpointsModel::sameBreakpoints(const QList<SuBreakpoint>& breakpoints) const
{
    if (breakpoints.size() != mBreakpoints.size())
    {
        return false;
    }
    QHash<QString, QString> identities;
    for (const SuBreakpoint& breakpoint : mBreakpoints)
    {
        identities.insert(breakpoint.id, QStringLiteral("%1:%2").arg(breakpoint.path).arg(breakpoint.line));
    }
    for (const SuBreakpoint& breakpoint : breakpoints)
    {
        if (identities.value(breakpoint.id) != QStringLiteral("%1:%2").arg(breakpoint.path).arg(breakpoint.line))
        {
            return false;
        }
    }
    return true;
}

void SuBreakpointsModel::refresh()
{
    if (!mManager)
    {
        rebuild();
        return;
    }
    QList<SuBreakpoint> current = mManager->breakpoints();
    if (!sameBreakpoints(current))
    {
        rebuild();
        return;
    }

    // Only enabled/condition/hit condition changed: replace the snapshot and repaint the rows.
    // The table keeps its selection and scroll position.
    sortByFileNameLine(current);
    mBreakpoints = current;
    if (!mBreakpoints.isEmpty())
    {
        emit dataChanged(index(0, BreakpointColumn), index(static_cast<int>(mBreakpoints.size()) - 1, HitCountColumn),
                         { Qt::DisplayRole, Qt::DecorationRole, Qt::CheckStateRole, Qt::ToolTipRole });
    }
}

void SuBreakpointsModel::rebuild()
{
    beginResetModel();
    mBreakpoints.clear();
    if (mManager)
    {
        mBreakpoints = mManager->breakpoints();
        sortByFileNameLine(mBreakpoints);
    }
    endResetModel();
}

int SuBreakpointsModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(mBreakpoints.size());
}

QVariant SuBreakpointsModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= mBreakpoints.size())
    {
        return {};
    }
    const SuBreakpoint& breakpoint = mBreakpoints.at(index.row());

    switch (role)
    {
    case PathRole:
        return breakpoint.path;
    case LineRole:
        return breakpoint.line;
    case BreakpointIdRole:
        return breakpoint.id;

    case Qt::DisplayRole:
        switch (index.column())
        {
        case BreakpointColumn:
            // Workspace-scoped: start from the project name so same-named files in different
            // projects stay distinguishable. A file outside every project keeps its path.
            return QStringLiteral("%1:%2")
                .arg(SuProjectManager::instance()->displayPathFor(breakpoint.path))
                .arg(breakpoint.line);
        case ConditionColumn:
            return breakpoint.condition;
        case HitCountColumn:
            return breakpoint.hitCondition;
        default:
            return {};
        }

    case Qt::DecorationRole:
    {
        if (index.column() != BreakpointColumn)
        {
            return {};
        }
        const bool conditional = !breakpoint.condition.isEmpty() || !breakpoint.hitCondition.isEmpty();
        return SuIcons::icon(conditional ? SuIconNames::BreakpointConditional : SuIconNames::Breakpoint,
                             breakpoint.enabled ? QColor { 211, 58, 58 } : QColor { 150, 150, 150 });
    }

    case Qt::CheckStateRole:
        if (index.column() != BreakpointColumn)
        {
            return {};
        }
        return breakpoint.enabled ? Qt::Checked : Qt::Unchecked;

    case Qt::ToolTipRole:
        if (index.column() == BreakpointColumn)
        {
            return QStringLiteral("%1:%2").arg(breakpoint.path).arg(breakpoint.line);
        }
        if (index.column() == ConditionColumn && !breakpoint.condition.isEmpty())
        {
            return breakpoint.condition;
        }
        return {};

    default:
        return {};
    }
}

Qt::ItemFlags SuBreakpointsModel::flags(const QModelIndex& index) const
{
    Qt::ItemFlags result = QcwTableModel::flags(index);
    if (index.isValid() && index.column() == BreakpointColumn)
    {
        result |= Qt::ItemIsUserCheckable;
    }
    return result;
}

bool SuBreakpointsModel::setData(const QModelIndex& index, const QVariant& value, int role)
{
    if (!index.isValid() || role != Qt::CheckStateRole || index.column() != BreakpointColumn || !mManager ||
        index.row() >= mBreakpoints.size())
    {
        return false;
    }
    return mManager->setEnabled(mBreakpoints.at(index.row()).id, value.toInt() != Qt::Unchecked);
}

QModelIndex SuBreakpointsModel::indexForBreakpoint(const QString& id) const
{
    for (int row = 0; row < mBreakpoints.size(); ++row)
    {
        if (mBreakpoints.at(row).id == id)
        {
            return index(row, BreakpointColumn);
        }
    }
    return {};
}

void SuBreakpointsModel::clearExtraData()
{
    mBreakpoints.clear();
}

QT_END_NAMESPACE
