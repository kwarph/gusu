// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSplitToolButton.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QAction>
#include <QHBoxLayout>
#include <QMenu>
#include <QToolButton>

QT_BEGIN_NAMESPACE

SuSplitToolButton::SuSplitToolButton(QWidget* parent) :
    QWidget { parent }
{
    auto* layout = new QHBoxLayout { this };
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    mActionButton = new QToolButton { this };
    mActionButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mActionButton->setIconSize(QSize { 16, 16 });
    layout->addWidget(mActionButton);

    mMenuButton = new QToolButton { this };
    mMenuButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mMenuButton->setIconSize(QSize { MenuIconSize, MenuIconSize });
    mMenuButton->setIcon(SuIcons::icon(SuIconNames::ChevronDown));
    // The chevron is narrower than an action icon; a fixed arrow box keeps the split compact
    // without letting the theme stretch it to the action button's width.
    mMenuButton->setFixedWidth(16);
    // InstantPopup draws the style's own menu indicator next to the chevron; the chevron is the
    // indicator here, so the built-in one is hidden.
    mMenuButton->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0px; height: 0px; }"));
    mMenuButton->setPopupMode(QToolButton::InstantPopup);
    layout->addWidget(mMenuButton);
}

void SuSplitToolButton::setAction(QAction* action, QMenu* menu)
{
    mActionButton->setDefaultAction(action);
    mMenuButton->setMenu(menu);
    mMenuButton->setToolTip(menu ? menu->title() : QString());
}

QToolButton* SuSplitToolButton::actionButton() const
{
    return mActionButton;
}

QToolButton* SuSplitToolButton::menuButton() const
{
    return mMenuButton;
}

QT_END_NAMESPACE
