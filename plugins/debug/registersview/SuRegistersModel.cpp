// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRegistersModel.h"

#include "SuIconNames.h"
#include "SuIcons.h"

QT_BEGIN_NAMESPACE

SuRegistersModel::SuRegistersModel(QObject* parent) :
    QcwTableModel { parent }
{
    resetColumns({ tr("Name"), tr("Value"), tr("Type") },
                 { QcwTableDataType::String, QcwTableDataType::String, QcwTableDataType::String });
}

SuRegistersModel::~SuRegistersModel() = default;

void SuRegistersModel::setSession(SuDebugSession* session)
{
    if (mSession == session)
    {
        return;
    }
    for (const QMetaObject::Connection& connection : mConnections)
    {
        QObject::disconnect(connection);
    }
    mConnections.clear();

    mSession = session;
    if (mSession)
    {
        mConnections.push_back(QObject::connect(mSession, &SuDebugSession::scopesChanged, this, [this]()
        {
            rebuild();
        }));
        mConnections.push_back(QObject::connect(mSession, &SuDebugSession::variablesLoaded, this,
                                                [this](int reference, const QList<SuDebugVariable>&)
        {
            if (mScopeReferences.contains(reference))
            {
                rebuild();
            }
        }));
    }
    rebuild();
}

SuDebugSession* SuRegistersModel::session() const
{
    return mSession;
}

void SuRegistersModel::rebuild()
{
    beginResetModel();
    mRows.clear();
    mScopeReferences.clear();
    QList<int> pending;
    if (mSession)
    {
        for (const SuDebugScope& scope : mSession->scopes())
        {
            if (!scope.registers)
            {
                continue;
            }
            mScopeReferences.append(scope.variablesReference);
            if (mSession->hasVariables(scope.variablesReference))
            {
                mRows.append(mSession->variables(scope.variablesReference));
            }
            else
            {
                pending.append(scope.variablesReference);
            }
        }
    }
    endResetModel();

    for (const int reference : std::as_const(pending))
    {
        mSession->requestVariables(reference);
    }
}

int SuRegistersModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(mRows.size());
}

QVariant SuRegistersModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= mRows.size())
    {
        return {};
    }
    const SuDebugVariable& variable = mRows.at(index.row());

    switch (role)
    {
    case Qt::DisplayRole:
        switch (index.column())
        {
        case 0:
            return variable.name;
        case 1:
            return QString { variable.value }.replace(QLatin1Char { '\n' }, QLatin1Char { ' ' });
        case 2:
            return variable.type;
        default:
            return {};
        }

    case Qt::DecorationRole:
        return index.column() == 0 ? SuIcons::icon(SuIconNames::SymbolVariable) : QVariant {};

    case Qt::ToolTipRole:
        if (index.column() == 1 && !variable.type.isEmpty())
        {
            return QStringLiteral("%1 : %2").arg(variable.value, variable.type);
        }
        return {};

    default:
        return {};
    }
}

void SuRegistersModel::clearExtraData()
{
    mRows.clear();
    mScopeReferences.clear();
}

QT_END_NAMESPACE
