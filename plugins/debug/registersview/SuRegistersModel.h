// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebugSession.h"
#include "SuGlobal.h"

#include "QcwTableModel.h"

#include <QMetaObject>

#include <vector>

QT_BEGIN_NAMESPACE

/**
 * @class SuRegistersModel
 * @brief Flat table of the register scope: `name | value | type`.
 *
 * @details Registers form a flat list, so the view is a SuTableView rather than a tree. The
 * model projects the adapter's register scope exactly like SuVariablesModel projects the
 * locals, but without children: an adapter that exposes vector registers as child lists shows
 * the register's summary value here.
 */
class SuRegistersModel : public QcwTableModel
{
    Q_OBJECT
public:
    explicit SuRegistersModel(QObject* parent = nullptr);
    ~SuRegistersModel() override;

    void setSession(SuDebugSession* session);
    SuDebugSession* session() const;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

protected:
    void clearExtraData() override;

private:
    void rebuild();

private:
    SuDebugSession* mSession { nullptr };
    QList<int> mScopeReferences;
    QList<SuDebugVariable> mRows;
    std::vector<QMetaObject::Connection> mConnections;
};

QT_END_NAMESPACE
