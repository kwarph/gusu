// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTableView.h"

#include <QcwLambdaCommandHandler.h>
#include <QcwSplitter.h>
#include <QcwTableView.h>
#include <QcwWindowActionIds.h>
#include <QcwTableModel.h>
#include <QcwTableProxyModel.h>

#include <QItemSelectionModel>
#include <QMenu>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

class SuTableViewPrivate
{
public:
    explicit SuTableViewPrivate(SuTableView* interface) :
        owner { interface }
    {
    }

    void connectSelectionModel();

public:
    SuTableView* owner;
    QVBoxLayout* mainLayout { nullptr };
    QcwSplitter* splitter { nullptr };
    QcwTableView* tableView { nullptr };
    QcwLambdaCommandHandler* copyHandler { nullptr };
    QMetaObject::Connection selectionConnection;
    QVariantMap pendingState;
    bool hasPendingState { false };
};

void SuTableViewPrivate::connectSelectionModel()
{
    QObject::disconnect(selectionConnection);
    selectionConnection = {};

    if (!tableView || !tableView->selectionModel())
    {
        return;
    }

    selectionConnection =
        QObject::connect(tableView->selectionModel(), &QItemSelectionModel::selectionChanged, owner, [this]
    {
        owner->updateActionsState();
    });
}

// -----------------------------------------------------------------------------

SuTableView::SuTableView(QWidget* parent) :
    QcwView { parent }, impl { new SuTableViewPrivate { this } }
{
    impl->copyHandler = new QcwLambdaCommandHandler { this };
    impl->copyHandler->onEnabled([this]
    {
        if (!impl->tableView)
        {
            return false;
        }

        auto* copy = impl->tableView->action(QcwTableActionIds::Copy);
        return copy && copy->isEnabled();
    });
    impl->copyHandler->onExecute([this](const QVariantMap&)
    {
        if (!impl->tableView)
        {
            return;
        }

        auto* copy = impl->tableView->action(QcwTableActionIds::Copy);
        if (copy && copy->isEnabled())
        {
            impl->tableView->copySelection();
        }
    });
}

SuTableView::~SuTableView()
{
    delete impl;
}

bool SuTableView::setupUi(QcwTableModel* sourceModel, QcwTableProxyModel* proxyModel, bool sortable, bool editable)
{
    if (!sourceModel || !proxyModel)
    {
        return false;
    }

    impl->mainLayout = new QVBoxLayout { this };
    impl->mainLayout->setSpacing(0);
    impl->mainLayout->setContentsMargins(0, 0, 0, 0);

    impl->splitter = new QcwSplitter { this };
    impl->splitter->setObjectName("splitter");
    impl->splitter->setFrameShape(QFrame::NoFrame);
    impl->splitter->setSizePolicy(QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Expanding);

    impl->tableView = new QcwTableView { impl->splitter };
    impl->tableView->setObjectName("tableView");

    impl->splitter->addWidget(impl->tableView);

    impl->mainLayout->addWidget(impl->splitter);

    setFocusProxy(impl->tableView);
    setFocusPolicy(Qt::StrongFocus);

    sourceModel->setEditable(editable);
    impl->tableView->setModels(sourceModel, proxyModel, sortable);

    // Standard actions keep their existing SuTableView/namedActions keys, so the derived views
    // and the tests that look one up continue to work.
    const auto mapAction = [this](const QLatin1String& key, const QLatin1String& actionId)
    {
        if (auto* action = impl->tableView->action(actionId))
        {
            namedActions().insert(key, action);
        }
    };

    mapAction(ConfigView, QcwTableActionIds::ConfigView);
    mapAction(AdjustColumnsWidth, QcwTableActionIds::AdjustColumnsWidth);
    mapAction(GotoLine, QcwTableActionIds::GotoLine);
    mapAction(FilterByColumn, QcwTableActionIds::FilterByColumn);
    mapAction(ClearFilterOnColumn, QcwTableActionIds::ClearFilterOnColumn);
    mapAction(ClearAllFilters, QcwTableActionIds::ClearAllFilters);
    mapAction(Copy, QcwTableActionIds::Copy);
    mapAction(ExportToCSV, QcwTableActionIds::ExportToCSV);
    mapAction(AdjustColumnWidthByHeader, QcwTableActionIds::AdjustColumnWidthByHeader);
    mapAction(FillTableWidth, QcwTableActionIds::FillTableWidth);
    mapAction(ShowLineNumber, QcwTableActionIds::ShowLineNumber);

    // Copy is a command now (QcwWindowActionIds::ActionCopy). The widget's local Ctrl+C would
    // duplicate the command action's shortcut, so the wrapper leaves the key to the command.
    if (auto* copy = impl->tableView->action(QcwTableActionIds::Copy))
    {
        copy->setShortcut(QKeySequence());
    }

    impl->connectSelectionModel();
    impl->tableView->updateActionStates();

    if (!postSetupUi())
    {
        return false;
    }

    // Derived views add their own entries through the QcwView context menu. Let the widget show
    // that menu instead of its own, so entries added after setup and its aboutToShow handlers
    // still apply. The widget appends its standard actions after the view-specific ones.
    prepareExtraActions();
    impl->tableView->setContextMenu(contextMenu());

    retranslateUi();
    updateActionsState();
    impl->tableView->updateActionStates();

    if (impl->hasPendingState)
    {
        const auto pending = impl->pendingState;
        impl->pendingState.clear();
        impl->hasPendingState = false;
        impl->tableView->restoreState(pending);
    }

    return true;
}

QcwTableView* SuTableView::internalView() const
{
    return impl->tableView;
}

QHash<QString, QcwCommandHandler*> SuTableView::commandHandlers() const
{
    return { { QString(QcwWindowActionIds::ActionCopy), impl->copyHandler } };
}

void SuTableView::saveExtraState(QVariantMap& state) const
{
    if (!impl->tableView)
    {
        return;
    }

    const auto tableState = impl->tableView->saveState();
    for (auto it = tableState.cbegin(); it != tableState.cend(); ++it)
    {
        state.insert(it.key(), it.value());
    }
}

void SuTableView::restoreExtraState(const QVariantMap& state)
{
    if (!impl->tableView)
    {
        impl->pendingState = state;
        impl->hasPendingState = true;
        return;
    }

    impl->tableView->restoreState(state);
}

void SuTableView::exportDataToCSV(const QString& filename) const
{
    if (impl->tableView)
    {
        impl->tableView->exportToCsv(filename);
    }
}

void SuTableView::setFillTableWidth(bool fill)
{
    if (impl->tableView)
    {
        impl->tableView->setFillTableWidth(fill);
    }
}

void SuTableView::adjustColumnsWidth()
{
    if (impl->tableView)
    {
        impl->tableView->adjustColumnsWidth();
    }
}

void SuTableView::retranslateUi()
{
    QcwView::retranslateUi();
}

void SuTableView::prepareExtraActions()
{
}

void SuTableView::updateActionsState()
{
}

bool SuTableView::postSetupUi()
{
    return true;
}

QcwTableModel* SuTableView::sourceModel() const
{
    return impl->tableView ? impl->tableView->sourceModel() : nullptr;
}

QcwTableProxyModel* SuTableView::proxyModel() const
{
    return impl->tableView ? impl->tableView->proxyModel() : nullptr;
}

QVBoxLayout* SuTableView::mainLayout() const
{
    return impl->mainLayout;
}

QSplitter* SuTableView::splitter() const
{
    return impl->splitter;
}

QT_END_NAMESPACE
