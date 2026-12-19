// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProcessesView.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuProcessRegistry.h"
#include "SuProcessesModel.h"
#include "SuToolBar.h"

#include <QcwTableProxyModel.h>
#include <QcwTableView.h>

#include <QAction>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMenu>
#include <QToolBar>

QT_BEGIN_NAMESPACE

SuProcessesView::SuProcessesView(QWidget* parent) :
    SuTableView { parent }
{
    mToolBar = new SuToolBar { this };
    mToolBar->setObjectName(QStringLiteral("processesToolBar"));
    mToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mToolBar->setMovable(false);
    mToolBar->setFloatable(false);

    mStopAction = new QAction { tr("Stop"), this };
    mStopAction->setObjectName(QStringLiteral("processesStop"));
    mStopAction->setIcon(SuIcons::icon(SuIconNames::Stop));
    connect(mStopAction, &QAction::triggered, this, [this]()
    {
        stopSelected(false);
    });

    mKillAction = new QAction { tr("Kill"), this };
    mKillAction->setObjectName(QStringLiteral("processesKill"));
    mKillAction->setIcon(SuIcons::icon(SuIconNames::Trash));
    connect(mKillAction, &QAction::triggered, this, [this]()
    {
        stopSelected(true);
    });

    mToolBar->addAction(mStopAction);
    mToolBar->addAction(mKillAction);
    updateProcessActions();
}

bool SuProcessesView::postSetupUi()
{
    mModel = qobject_cast<SuProcessesModel*>(sourceModel());
    auto* view = internalView();
    if (!mModel || !view)
    {
        return false;
    }

    view->setObjectName(QStringLiteral("processesTable"));
    view->setAccessibleName(tr("Processes"));
    view->setAccessibleDescription(tr("Active processes started by gusu. Stop or kill one to intervene."));
    view->setFrameShape(QFrame::NoFrame);
    view->setShowGrid(false);
    view->setWordWrap(false);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    view->horizontalHeader()->setStretchLastSection(true);
    view->horizontalHeader()->setHighlightSections(false);
    view->setColumnWidth(SuProcessesModel::ProcessColumn, 300);
    view->setColumnWidth(SuProcessesModel::KindColumn, 110);
    view->setColumnWidth(SuProcessesModel::PidColumn, 80);
    view->sortByColumn(-1, Qt::AscendingOrder);

    connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]()
    {
        updateProcessActions();
    });

    mModel->setRegistry(SuProcessRegistry::instance());
    connect(SuProcessRegistry::instance(), &SuProcessRegistry::processAdded, this, [this]()
    {
        updateProcessActions();
    });
    connect(SuProcessRegistry::instance(), &SuProcessRegistry::processRemoved, this, [this]()
    {
        updateProcessActions();
    });
    connect(SuProcessRegistry::instance(), &SuProcessRegistry::processChanged, this, [this]()
    {
        updateProcessActions();
    });

    updateProcessActions();
    return true;
}

QToolBar* SuProcessesView::topRightToolBar() const
{
    return mToolBar;
}

QTableView* SuProcessesView::tableView() const
{
    return internalView();
}

SuProcessesModel* SuProcessesView::processesModel() const
{
    return mModel;
}

void SuProcessesView::prepareExtraActions()
{
    contextMenu()->addSeparator();
    contextMenu()->addAction(mStopAction);
    contextMenu()->addAction(mKillAction);
}

void SuProcessesView::updateActionsState()
{
    updateProcessActions();
}

void SuProcessesView::retranslateUi()
{
    SuTableView::retranslateUi();
    if (mStopAction)
    {
        mStopAction->setText(tr("Stop"));
    }
    if (mKillAction)
    {
        mKillAction->setText(tr("Kill"));
    }
}

void SuProcessesView::stopSelected(bool force)
{
    const QModelIndex proxyIndex = internalView()->currentIndex();
    if (!proxyIndex.isValid() || !mModel)
    {
        return;
    }
    const QModelIndex sourceIndex = proxyModel()->mapToSource(proxyIndex);
    const SuProcessInfo info = mModel->infoAt(sourceIndex.row());
    if (info.id.isEmpty())
    {
        return;
    }
    SuProcessRegistry::instance()->requestStop(info.id, force);
}

void SuProcessesView::updateProcessActions()
{
    const QModelIndex proxyIndex = internalView() ? internalView()->currentIndex() : QModelIndex {};
    bool selected = false;
    if (proxyIndex.isValid() && mModel)
    {
        const QModelIndex sourceIndex = proxyModel()->mapToSource(proxyIndex);
        selected = !mModel->infoAt(sourceIndex.row()).id.isEmpty();
    }
    if (mStopAction)
    {
        mStopAction->setEnabled(selected);
    }
    if (mKillAction)
    {
        mKillAction->setEnabled(selected);
    }
}

QT_END_NAMESPACE
