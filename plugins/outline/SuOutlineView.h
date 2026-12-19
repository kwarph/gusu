// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeView.h"

#include <QMetaObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>

QT_BEGIN_NAMESPACE

class QcwTreeProxyModel;
class QToolBar;
class SuEditor;
class SuOutlineFilterDialog;
class SuOutlineProxyModel;

/**
 * @class SuOutlineView
 * @brief The shared Outline panel: it shows the current editor's SuOutlineProxyModel.
 *
 * @details The host owns no document and asks no language server. It follows the window's text
 * selection topic only to learn which editor is current, resolves that editor through
 * SuEditorService, takes its outlineModel(), and installs the proxy and the proxy's source model
 * through SuTreeView::setModels(). The tree, the filter bar, the expand/collapse/filter actions
 * and the saved expansion state all come from SuTreeView.
 *
 * The model belongs to the editor. On every editor switch the view detaches the previous model
 * (setActive(false)), attaches the new one, and asks it for fresh symbols; when the editor has no
 * outline model, or the editor is gone, the view falls back to the empty model the creator
 * installed at setup time.
 *
 * Cursor following and navigation stay in the view: the proxy maps a document offset to a row and
 * back, so the view only selects and scrolls, and a row activation reveals the row's offset in the
 * editor.
 */
class SuOutlineView : public SuTreeView
{
    Q_OBJECT

public:
    explicit SuOutlineView(QWidget* parent = nullptr);
    ~SuOutlineView() override;

    QToolBar* topRightToolBar() const override;

public slots:
    /// Applies one selection payload; public so tests can drive the view without a window.
    void followSelection(const QVariantMap& selection);

protected:
    bool postSetupUi() override;
    void retranslateUi() override;
    void updateActionsState() override;
    void excludeRows() override;

private:
    void adoptModel(SuOutlineProxyModel* model, SuEditor* editor);
    void showEmptyState();
    void applySelection();
    void connectModel();
    void disconnectModel();
    void connectSelectionModel();
    void scheduleRestore();
    void closeFilterDialog();
    void populateToolBar();
    void navigateTo(const QModelIndex& index);

    QPointer<SuOutlineProxyModel> mModel;
    QPointer<SuEditor> mEditor;
    QPointer<SuOutlineFilterDialog> mFilterDialog;
    QcwTreeProxyModel* mEmptyProxy { nullptr };
    QMetaObject::Connection mResetConnection;
    QMetaObject::Connection mInsertConnection;
    QMetaObject::Connection mDestroyedConnection;
    QMetaObject::Connection mCurrentConnection;
    bool mRestoreScheduled { false };
    bool mApplyingSelection { false };
    QToolBar* mToolBar { nullptr };
    int mPosition { -1 };
    int mAnchor { -1 };
};

QT_END_NAMESPACE
