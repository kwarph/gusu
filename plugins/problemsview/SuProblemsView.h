// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTableView.h"

QT_BEGIN_NAMESPACE

class QAction;
class QToolBar;
class SuProblemsModel;

/**
 * @class SuProblemsView
 * @brief Problems table over the creator-owned SuProblemsModel.
 *
 * @details The view is only a projection: it never owns diagnostics or the model. The view
 * creator owns one shared SuProblemsModel per process; every view uses its own proxy and
 * sort/filter state over it.
 */
class GUSU_EXPORT SuProblemsView : public SuTableView
{
    Q_OBJECT
public:
    explicit SuProblemsView(QWidget* parent = nullptr);

    QToolBar* topRightToolBar() const override;

signals:
    void problemActivated(const QString& path, int line, int column);

    /// Clear all diagnostics from the shared Problems store. Producers refill only on their
    /// next update; the model itself does not republish anything.
    void clearRequested();

protected:
    void prepareExtraActions() override;
    bool postSetupUi() override;
    void retranslateUi() override;

private:
    void activateProblem(const QModelIndex& proxyIndex);
    void populateToolBar();

    SuProblemsModel* mModel { nullptr };
    QToolBar* mToolBar { nullptr };
    QAction* mMergeAction { nullptr };
    QAction* mClearAction { nullptr };
};

QT_END_NAMESPACE
