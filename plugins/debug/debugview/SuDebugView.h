// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeView.h"

class QcwTreeProxyModel;

QT_BEGIN_NAMESPACE

class QTreeView;
class SuDebugModel;
class SuDebugViewPrivate;

/**
 * @class SuDebugView
 * @brief The debug main control view: a single-column threads/frames tree plus run control.
 *
 * @details The view is a SuTreeView over SuDebugModel and a QcwTreeProxyModel, so the
 * filter bar, expand/collapse, column configuration and saved expansion state come from the
 * shared base. Threads are root rows; frames are children fetched when a thread row is expanded.
 * The tool bar keeps run control (continue, pause, step over/into/out, stop) plus Relaunch for
 * the last configuration.
 *
 * A stop, a step or a breakpoint hit opens the stopped source line in the editor and applies the
 * `debugExecution` decoration. Selecting another frame updates the decoration without stealing
 * the editor; double-clicking a frame always reveals its source.
 */
class SuDebugView : public SuTreeView
{
    Q_OBJECT
public:
    explicit SuDebugView(QWidget* parent = nullptr);
    ~SuDebugView() override;

    QToolBar* topRightToolBar() const override;
    QWidget* statusBarWidget() const override;

    QTreeView* treeView() const;
    SuDebugModel* threadsModel() const;

protected:
    bool postSetupUi() override;
    void retranslateUi() override;

private:
    friend class SuDebugViewPrivate;

    /// The proxy over SuDebugModel, for the pimpl's source-to-proxy mapping.
    QcwTreeProxyModel* treeProxy() const;

    SuDebugViewPrivate* impl;
};

QT_END_NAMESPACE
