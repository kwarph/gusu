// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTreeView.h"

#include "QcwSplitter.h"
#include "QcwTreeProxyModel.h"
#include "QcwTreeView.h"

#include <QFrame>
#include <QItemSelectionModel>
#include <QMenu>
#include <QSizePolicy>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

class SuTreeViewPrivate
{
public:
    explicit SuTreeViewPrivate(SuTreeView* interface) :
        owner { interface }
    {
    }

    void connectSelectionModel();

public:
    SuTreeView* owner;
    QcwTreeView* treeView { nullptr };
    QcwSplitter* splitter { nullptr };
    QVBoxLayout* mainLayout { nullptr };
    QMetaObject::Connection selectionConnection;
    QVariantMap pendingState;
    bool hasPendingState { false };
    bool filterBarAtTop { true };
};

void SuTreeViewPrivate::connectSelectionModel()
{
    QObject::disconnect(selectionConnection);
    selectionConnection = {};

    if (!treeView || !treeView->selectionModel())
    {
        return;
    }

    selectionConnection =
        QObject::connect(treeView->selectionModel(), &QItemSelectionModel::selectionChanged, owner, [this]
    {
        owner->updateActionsState();
    });
}

// -----------------------------------------------------------------------------

SuTreeView::SuTreeView(QWidget* parent) :
    QcwView { parent }, impl { new SuTreeViewPrivate { this } }
{
}

SuTreeView::~SuTreeView()
{
    delete impl;
}

bool SuTreeView::setupUi(QAbstractItemModel* sourceModel,
                         QcwTreeProxyModel* proxyModel,
                         bool showFilterBar,
                         bool filterBarAtTop,
                         bool sortable)
{
    if (!sourceModel || !proxyModel)
    {
        return false;
    }

    if (!impl->treeView)
    {
        impl->treeView = new QcwTreeView;

        impl->splitter = new QcwSplitter { Qt::Vertical, this };
        impl->splitter->setObjectName(QStringLiteral("splitter"));
        impl->splitter->setFrameShape(QFrame::NoFrame);
        impl->splitter->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        impl->splitter->addWidget(impl->treeView);

        impl->mainLayout = new QVBoxLayout { this };
        impl->mainLayout->setSpacing(0);
        impl->mainLayout->setContentsMargins(0, 0, 0, 0);
        impl->mainLayout->addWidget(impl->splitter);

        setFocusProxy(impl->treeView);
        setFocusPolicy(Qt::StrongFocus);

        // The widget's Filter action runs the wrapper's excludeRows(), so the derived views'
        // overrides keep deciding which rows are hidden.
        impl->treeView->setFilterHandler([this]
        {
            this->excludeRows();
        });
    }

    impl->filterBarAtTop = filterBarAtTop;
    impl->treeView->setModels(sourceModel, proxyModel);
    impl->treeView->setSortable(sortable);
    if (!sortable)
    {
        // QcwTreeView starts with sorting enabled and Qt therefore sorts column 0 descending.
        // setSortingEnabled(false) only disables the header clicks; it leaves that proxy sort in
        // place, which would reorder the Debug frames (and the Variables/Outline rows) even
        // though their models append in a meaningful order. Clear the proxy sort explicitly.
        impl->treeView->sortByColumn(-1, Qt::AscendingOrder);
    }

    // Standard actions keep the SuTreeView/namedActions keys the derived views and tests use.
    const auto mapAction = [this](const QLatin1String& key, const QLatin1String& actionId)
    {
        if (auto* action = impl->treeView->action(actionId))
        {
            namedActions().insert(key, action);
        }
    };

    mapAction(ExpandAll, QcwTreeActionIds::ExpandAll);
    mapAction(CollapseAll, QcwTreeActionIds::CollapseAll);
    mapAction(Filter, QcwTreeActionIds::Filter);
    mapAction(ShowFilterBar, QcwTreeActionIds::ShowFilterBar);

    impl->connectSelectionModel();

    if (!postSetupUi())
    {
        return false;
    }

    impl->treeView->setFilterBarVisible(showFilterBar);

    // Derived views add their extra entries to the QcwView context menu. Let the widget show
    // that menu instead of its own: the view keeps adding entries to it later (the Build and Git
    // sections), and its aboutToShow handlers must run before the menu pops up. The widget
    // appends its standard actions after the view-specific ones, which is the order the views
    // had before they composed it.
    prepareExtraActions();
    impl->treeView->setContextMenu(contextMenu());

    retranslateUi();
    updateActionsState();
    impl->treeView->updateActionStates();

    if (impl->hasPendingState)
    {
        const auto pending = impl->pendingState;
        impl->pendingState.clear();
        impl->hasPendingState = false;
        impl->treeView->restoreState(pending);
    }

    return true;
}

QTreeView* SuTreeView::internalView() const
{
    return impl->treeView;
}

QcwTreeView* SuTreeView::treeView() const
{
    return impl->treeView;
}

bool SuTreeView::setModels(QAbstractItemModel* sourceModel, QcwTreeProxyModel* proxyModel)
{
    if (!impl->treeView || !sourceModel || !proxyModel)
    {
        return false;
    }

    const bool installed = impl->treeView->setModels(sourceModel, proxyModel);
    if (installed)
    {
        impl->connectSelectionModel();
        updateActionsState();
    }

    return installed;
}

bool SuTreeView::setModel(QcwTreeProxyModel* proxyModel)
{
    return proxyModel && setModels(proxyModel->sourceModel(), proxyModel);
}

void SuTreeView::saveExtraState(QVariantMap& state) const
{
    if (!impl->treeView)
    {
        return;
    }

    const auto treeState = impl->treeView->saveState();
    for (auto it = treeState.cbegin(); it != treeState.cend(); ++it)
    {
        state.insert(it.key(), it.value());
    }
}

void SuTreeView::restoreExtraState(const QVariantMap& state)
{
    if (!impl->treeView)
    {
        impl->pendingState = state;
        impl->hasPendingState = true;
        return;
    }

    impl->treeView->restoreState(state);
}

void SuTreeView::retranslateUi()
{
    QcwView::retranslateUi();
}

void SuTreeView::prepareExtraActions()
{
}

void SuTreeView::updateActionsState()
{
}

bool SuTreeView::postSetupUi()
{
    return true;
}

QAbstractItemModel* SuTreeView::sourceModel() const
{
    return impl->treeView ? impl->treeView->sourceModel() : nullptr;
}

QcwTreeProxyModel* SuTreeView::proxyModel() const
{
    return impl->treeView ? impl->treeView->proxyModel() : nullptr;
}

QVBoxLayout* SuTreeView::mainLayout() const
{
    return impl->mainLayout;
}

QcwSplitter* SuTreeView::splitter() const
{
    return impl->splitter;
}

bool SuTreeView::isFilterBarAtTop() const
{
    return impl->filterBarAtTop;
}

void SuTreeView::excludeRows()
{
}

QT_END_NAMESPACE
