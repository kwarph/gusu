// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRegistersView.h"
#include "SuRegistersModel.h"
#include "SuDebugService.h"
#include "SuServices.h"

#include <QcwTableView.h>

#include <QHeaderView>

QT_BEGIN_NAMESPACE

SuRegistersView::SuRegistersView(QWidget* parent) :
    SuTableView { parent }
{
}

SuRegistersView::~SuRegistersView() = default;

bool SuRegistersView::postSetupUi()
{
    mModel = qobject_cast<SuRegistersModel*>(sourceModel());
    auto* view = internalView();
    if (!mModel || !view)
    {
        return false;
    }

    view->setObjectName(QStringLiteral("debugRegistersTable"));
    view->setFrameShape(QFrame::NoFrame);
    view->setShowGrid(false);
    view->setWordWrap(false);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->horizontalHeader()->setStretchLastSection(true);
    view->horizontalHeader()->setHighlightSections(false);
    view->setColumnWidth(0, 130);
    view->setColumnWidth(1, 150);

    attachService();
    return true;
}

void SuRegistersView::attachService()
{
    auto* service = SuServices::get<SuDebugService>();
    if (!service)
    {
        return;
    }
    if (service->isActive())
    {
        attachSession();
    }
    connect(service, &SuDebugService::sessionStarted, this, [this]()
    {
        attachSession();
    });
    connect(service, &SuDebugService::sessionEnded, this, [this]()
    {
        mModel->setSession(nullptr);
    });
    connect(service, &SuDebugService::activeChanged, this, [this](bool active)
    {
        if (!active)
        {
            mModel->setSession(nullptr);
        }
    });
}

void SuRegistersView::attachSession()
{
    auto* service = SuServices::get<SuDebugService>();
    mModel->setSession(service ? service->session() : nullptr);
}

void SuRegistersView::retranslateUi()
{
    SuTableView::retranslateUi();
    setWindowTitle(tr("Registers"));
    setAccessibleName(tr("Registers"));
    setAccessibleDescription(tr("Registers of the selected stack frame."));
}

QT_END_NAMESPACE
