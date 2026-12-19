// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QcwView.h>

QT_BEGIN_NAMESPACE

class QVBoxLayout;
class QAbstractItemModel;
class QTreeView;
class QcwSplitter;
class QcwTreeProxyModel;
class QcwTreeView;
class SuTreeViewPrivate;

class GUSU_EXPORT SuTreeView : public QcwView
{
    Q_OBJECT

public: // The part of contracts
    static constexpr QLatin1String ExpandAll { "SuTreeView/expandAll" };
    static constexpr QLatin1String CollapseAll { "SuTreeView/collapseAll" };
    static constexpr QLatin1String Filter { "SuTreeView/filter" };
    static constexpr QLatin1String ShowFilterBar { "SuTreeView/showFilterBar" };

public:
    explicit SuTreeView(QWidget* parent = nullptr);
    ~SuTreeView() override;

    // setupUi() does not change the parent of the sourceModel
    bool setupUi(QAbstractItemModel* sourceModel,
                 QcwTreeProxyModel* proxyModel,
                 bool showFilterBar = false,
                 bool filterBarAtTop = true,
                 bool sortable = true);

    /**
     * @brief Replaces the model pair of a view built with setupUi().
     *
     * @details A view whose rows follow the current editor (the Outline) re-sets its models
     * whenever that editor changes. Calling QTreeView::setModel() from the view is not enough:
     * the filter bar, the expand-to-match helper, the saved expansion state and the actions'
     * selection tracking all point at the old proxy, and the view keeps the selection model of
     * the old model alive. This method swaps the pair and re-wires all of that.
     *
     * The old selection model is released with deleteLater() once the new model has replaced it,
     * the filter text is cleared (a filter typed for the previous tree must not hide rows of the
     * new one) and the actions are re-evaluated.
     *
     * @param sourceModel The rows; a null value or a null @p proxyModel is refused.
     * @param proxyModel The filtering proxy over @p sourceModel.
     * @return True when the pair was installed.
     * @note The expanded rows are not carried over; QTreeView::setModel() resets them.
     */
    bool setModels(QAbstractItemModel* sourceModel, QcwTreeProxyModel* proxyModel);

    /// setModels() with the source model taken from @p proxyModel->sourceModel().
    bool setModel(QcwTreeProxyModel* proxyModel);

    QTreeView* internalView() const;
    QcwTreeView* treeView() const;

    void saveExtraState(QVariantMap& state) const override;
    void restoreExtraState(const QVariantMap& state) override;

protected:
    void retranslateUi() override;

    virtual void prepareExtraActions();
    virtual void updateActionsState();
    virtual bool postSetupUi();

    QAbstractItemModel* sourceModel() const;
    QcwTreeProxyModel* proxyModel() const;

    QVBoxLayout* mainLayout() const;
    QcwSplitter* splitter() const;
    bool isFilterBarAtTop() const;

private:
    virtual void excludeRows();

private:
    SuTreeViewPrivate* impl;
    friend class SuTreeViewPrivate;
};

QT_END_NAMESPACE
