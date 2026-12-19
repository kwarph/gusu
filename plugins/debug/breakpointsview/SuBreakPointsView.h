// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTableView.h"

QT_BEGIN_NAMESPACE

class QAction;
class QTableView;
class QToolBar;
class SuBreakpointsModel;

/**
 * @class SuBreakPointsView
 * @brief Flat table of the workspace breakpoints: one `file:line` row each.
 *
 * @details A table keeps the whole list countable at a glance. Both this view and the editor
 * gutter edit the same SuBreakpointManager, so a breakpoint toggled in one place appears in the
 * other immediately. Column 0 has the enabled check box and the breakpoint icon; double-click
 * (or Enter) navigates to the breakpoint's line.
 *
 * The view is a SuTableView over SuBreakpointsModel and a QcwTableProxyModel, matching the
 * Problems view: the base supplies Copy, Export to CSV, Adjust Columns and the per-column
 * filters, and the view adds only the breakpoint-specific actions to the toolbar and the
 * context menu. The model and proxy are created by the view creator.
 */
class SuBreakPointsView : public SuTableView
{
    Q_OBJECT
public:
    explicit SuBreakPointsView(QWidget* parent = nullptr);
    ~SuBreakPointsView() override;

    QToolBar* topRightToolBar() const override;

    QTableView* tableView() const;
    SuBreakpointsModel* breakpointsModel() const;

protected:
    bool postSetupUi() override;
    void prepareExtraActions() override;
    void updateActionsState() override;
    void retranslateUi() override;

private:
    void attachService();
    void populateToolBar();
    void updateBreakpointActions();
    void removeSelected();
    void removeAll();
    void toggleSelected();
    void editBreakpoint();
    void openIndex(const QModelIndex& index);

private:
    SuBreakpointsModel* mModel { nullptr };
    QToolBar* mToolBar { nullptr };
    QAction* mRemoveAction { nullptr };
    QAction* mRemoveAllAction { nullptr };
    QAction* mToggleAction { nullptr };
    QAction* mEditAction { nullptr };
};

QT_END_NAMESPACE
