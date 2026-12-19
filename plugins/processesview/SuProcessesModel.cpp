// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProcessesModel.h"

#include <QCoreApplication>

#include <QStringList>

QT_BEGIN_NAMESPACE

namespace
{
QString kindLabel(SuProcessKind kind)
{
    switch (kind)
    {
    case SuProcessKind::Build:
        return QCoreApplication::translate("SuProcessesModel", "Build");
    case SuProcessKind::Run:
        return QCoreApplication::translate("SuProcessesModel", "Run");
    case SuProcessKind::Debug:
        return QCoreApplication::translate("SuProcessesModel", "Debug");
    case SuProcessKind::LanguageServer:
        return QCoreApplication::translate("SuProcessesModel", "Language Server");
    case SuProcessKind::Other:
        break;
    }
    return QCoreApplication::translate("SuProcessesModel", "Other");
}
} // namespace

SuProcessesModel::SuProcessesModel(QObject* parent) :
    QcwTableModel { parent }
{
    resetColumns(QStringList { tr("Process"), tr("Type"), tr("PID"), tr("Started") },
                 QList<int> { static_cast<int>(QcwTableDataType::String), static_cast<int>(QcwTableDataType::String),
                              static_cast<int>(QcwTableDataType::Long), static_cast<int>(QcwTableDataType::String) });
    setEditable(false);
}

void SuProcessesModel::setRegistry(SuProcessRegistry* registry)
{
    if (mRegistry == registry)
    {
        return;
    }

    for (const QMetaObject::Connection& connection : std::as_const(mConnections))
    {
        QObject::disconnect(connection);
    }
    mConnections.clear();
    mRegistry = registry;
    if (mRegistry)
    {
        mConnections.append(connect(mRegistry, &SuProcessRegistry::processAdded, this, &SuProcessesModel::rebuild));
        mConnections.append(connect(mRegistry, &SuProcessRegistry::processChanged, this, &SuProcessesModel::rebuild));
        mConnections.append(connect(mRegistry, &SuProcessRegistry::processRemoved, this, &SuProcessesModel::rebuild));
    }
    rebuild();
}

SuProcessRegistry* SuProcessesModel::registry() const
{
    return mRegistry;
}

int SuProcessesModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(mProcesses.size());
}

QVariant SuProcessesModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= mProcesses.size())
    {
        return {};
    }

    const SuProcessInfo& info = mProcesses.at(index.row());
    switch (role)
    {
    case Qt::DisplayRole:
        switch (index.column())
        {
        case ProcessColumn:
            return info.label;
        case KindColumn:
            return kindLabel(info.kind);
        case PidColumn:
            return info.pid > 0 ? QString::number(info.pid) : QStringLiteral("—");
        case StartedColumn:
            return info.startedAt.toLocalTime().toString(QStringLiteral("HH:mm:ss"));
        default:
            break;
        }
        break;
    case Qt::ToolTipRole:
    {
        QStringList lines { info.label };
        if (!info.program.isEmpty())
        {
            lines.append(info.program + (info.arguments.isEmpty() ?
                                             QString {} :
                                             QLatin1Char { ' ' } + info.arguments.join(QLatin1Char { ' ' })));
        }
        if (!info.workingDirectory.isEmpty())
        {
            lines.append(info.workingDirectory);
        }
        return lines.join(QLatin1Char { '\n' });
    }
    case Qt::TextAlignmentRole:
        return index.column() == PidColumn ? QVariant { Qt::AlignRight | Qt::AlignVCenter } : QVariant {};
    default:
        break;
    }
    return {};
}

SuProcessInfo SuProcessesModel::infoAt(int row) const
{
    return row >= 0 && row < mProcesses.size() ? mProcesses.at(row) : SuProcessInfo {};
}

void SuProcessesModel::clearExtraData()
{
    mProcesses.clear();
}

void SuProcessesModel::rebuild()
{
    beginResetModel();
    mProcesses = mRegistry ? mRegistry->processes() : QList<SuProcessInfo> {};
    endResetModel();
}

QT_END_NAMESPACE
