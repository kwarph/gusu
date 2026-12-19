// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebugTypes.h"
#include "QcwTableModel.h"

#include <QList>
#include <QMetaObject>

QT_BEGIN_NAMESPACE

class SuBreakpointManager;

/**
 * @class SuBreakpointsModel
 * @brief Flat table over the workspace breakpoints: one row per breakpoint.
 *
 * @details The first column merges the file and the line ("MyClass.cpp:10"), so the whole list
 * is countable at a glance instead of being folded under per-file parents. The file name is the
 * display text; the full path is the tooltip. Column 0 carries the enabled check state and the
 * breakpoint icon, so enabling a breakpoint is one click.
 *
 * The model is a projection of SuBreakpointManager (the single owner shared with the editor
 * gutter); it never stores breakpoints of its own beyond the snapshot it rebuilds on changed().
 */
class SuBreakpointsModel : public QcwTableModel
{
    Q_OBJECT
public:
    enum Role
    {
        PathRole = Qt::UserRole + 1,
        LineRole,
        BreakpointIdRole
    };

    enum Column
    {
        BreakpointColumn = 0,
        ConditionColumn,
        HitCountColumn
    };

    explicit SuBreakpointsModel(QObject* parent = nullptr);
    ~SuBreakpointsModel() override;

    void setManager(SuBreakpointManager* manager);
    SuBreakpointManager* manager() const;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;

    /// The row index of breakpoint @p id, or an invalid index.
    QModelIndex indexForBreakpoint(const QString& id) const;

protected:
    void clearExtraData() override;

private:
    void rebuild();
    /// Refreshes enabled/condition state in place when the breakpoint set itself is unchanged,
    /// so toggling a check box does not reset the table's selection; rebuilds otherwise.
    void refresh();
    bool sameBreakpoints(const QList<SuBreakpoint>& breakpoints) const;

private:
    SuBreakpointManager* mManager { nullptr };
    QMetaObject::Connection mChangedConnection;
    QList<SuBreakpoint> mBreakpoints;
};

QT_END_NAMESPACE
