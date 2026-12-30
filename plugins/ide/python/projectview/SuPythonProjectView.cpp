// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonProjectView.h"

#include "SuIdeWindowActionIds.h"

#include <QcwWindow.h>

#include <QAction>
#include <QMenu>

QT_BEGIN_NAMESPACE

SuPythonProjectView::SuPythonProjectView(QWidget* parent) :
    SuProjectView { parent }
{
    // The view pulls the window's build actions when it first shows its context menu. The
    // window no longer pushes them into a view, and the actions stay the window's own objects,
    // so their enabled state is the same in the Build menu and here.
    connect(contextMenu(), &QMenu::aboutToShow, this, [this]
    {
        installBuildActions();
    });
}

void SuPythonProjectView::installBuildActions()
{
    if (mBuildActionsInstalled)
    {
        return;
    }

    QcwWindow* window = owningWindow();
    QMenu* buildMenu = window ? window->menu(QString(SuIdeWindowActionIds::BuildMenu)) : nullptr;
    if (!buildMenu)
    {
        return;
    }

    QList<QAction*> actions;
    for (QAction* action : buildMenu->actions())
    {
        if (!action->isSeparator())
        {
            actions.append(action);
        }
    }

    if (actions.isEmpty())
    {
        return;
    }

    insertContextMenuSection(true, SuProjectView::OpenProjects, QString(), actions);
    mBuildActionsInstalled = true;
}

QT_END_NAMESPACE
