// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTableView.h"

QT_BEGIN_NAMESPACE

class QAction;
class QTableView;
class QToolBar;
class SuProcessesModel;

/**
 * @class SuProcessesView
 * @brief Table of active gusu child processes with Stop and Kill commands.
 *
 * @details Build, Run, Debug adapters and language servers register themselves in
 * SuProcessRegistry; this view is a thin projection over that registry. Stop asks the producer
 * for graceful termination, Kill requests immediate termination.
 */
class SuProcessesView : public SuTableView
{
    Q_OBJECT
public:
    explicit SuProcessesView(QWidget* parent = nullptr);

    QToolBar* topRightToolBar() const override;
    QTableView* tableView() const;
    SuProcessesModel* processesModel() const;

protected:
    bool postSetupUi() override;
    void prepareExtraActions() override;
    void updateActionsState() override;
    void retranslateUi() override;

private:
    void stopSelected(bool force);
    void updateProcessActions();

    SuProcessesModel* mModel { nullptr };
    QToolBar* mToolBar { nullptr };
    QAction* mStopAction { nullptr };
    QAction* mKillAction { nullptr };
};

QT_END_NAMESPACE
