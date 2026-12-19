// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include <QcwFixedRowHeightItemDelegate.h>

#include <QPersistentModelIndex>

QT_BEGIN_NAMESPACE

class GUSU_EXPORT SuProjectItemDelegate : public QcwFixedRowHeightItemDelegate
{
    Q_OBJECT
public:
    explicit SuProjectItemDelegate(QObject* parent = nullptr);

    /// Marks the row a drag currently hovers; the paint pass draws a soft drop highlight.
    void setDropTargetIndex(const QModelIndex& index);

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;

private:
    QPersistentModelIndex mDropTargetIndex;
};

QT_END_NAMESPACE
