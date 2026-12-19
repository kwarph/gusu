// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProcessRegistry.h"

#include <QcwTableModel.h>

QT_BEGIN_NAMESPACE

/**
 * @class SuProcessesModel
 * @brief Flat table over the active SuProcessRegistry entries.
 *
 * @details The registry is the only owner; the model rebuilds its small snapshot on every
 * added/removed/change signal. Rows are ordered by start time, so a new build/run appears at
 * the bottom and disappears when it exits.
 */
class SuProcessesModel : public QcwTableModel
{
    Q_OBJECT
public:
    enum Column
    {
        ProcessColumn = 0,
        KindColumn,
        PidColumn,
        StartedColumn
    };

    explicit SuProcessesModel(QObject* parent = nullptr);

    void setRegistry(SuProcessRegistry* registry);
    SuProcessRegistry* registry() const;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    /// The process at source row @p row, or a default info when the row is invalid.
    SuProcessInfo infoAt(int row) const;

protected:
    void clearExtraData() override;

private:
    void rebuild();

    SuProcessRegistry* mRegistry { nullptr };
    QList<SuProcessInfo> mProcesses;
    QList<QMetaObject::Connection> mConnections;
};

QT_END_NAMESPACE
