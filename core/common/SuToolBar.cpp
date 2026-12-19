// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuToolBar.h"

QT_BEGIN_NAMESPACE

SuToolBar::SuToolBar(QWidget* parent) :
    QToolBar { parent }
{
    setIconSize(QSize { IconSize, IconSize });
}

SuToolBar::SuToolBar(const QString& title, QWidget* parent) :
    QToolBar { title, parent }
{
    setIconSize(QSize { IconSize, IconSize });
}

QT_END_NAMESPACE
