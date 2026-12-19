// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuItemViewDefaults.h"

#include <QAbstractItemView>
#include <QTreeView>
#include <QcwFixedRowHeightItemDelegate.h>
#include <QcwOverlayScrollBarUtils.h>
#include <QcwTreeView.h>

QT_BEGIN_NAMESPACE

void SuItemViewDefaults::apply(QAbstractItemView* view, QObject* owner)
{
    if (!view)
    {
        return;
    }

    view->setItemDelegate(new QcwFixedRowHeightItemDelegate { view });
    view->setIconSize(QSize(QcwFixedRowHeightItemDelegate::IconSize, QcwFixedRowHeightItemDelegate::IconSize));

    if (auto* tree = qobject_cast<QTreeView*>(view))
    {
        tree->setIndentation(QcwTreeView::Indentation);
        tree->setUniformRowHeights(true);
    }

    attachOverlayScrollBar(view, owner ? owner : view);
}

QT_END_NAMESPACE
