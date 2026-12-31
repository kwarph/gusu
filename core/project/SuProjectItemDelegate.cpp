// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectItemDelegate.h"

#include "SuProjectModelTypes.h"
#include "SuVcsStatusColors.h"

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QStyle>

QT_BEGIN_NAMESPACE

namespace
{

/// The reference IDE paints the branch decoration warm brown. Keep that hue, but pick a tone that reads
/// on the current palette: a light brown on dark themes (and on a dark selection highlight),
/// a dark brown on light themes. The colour is derived from the text colour's lightness, so a
/// seeded selected row follows the same rule.
QColor branchTextColor(const QStyleOptionViewItem& option)
{
    const QColor text = (option.state & QStyle::State_Selected) ? option.palette.color(QPalette::HighlightedText) :
                                                                  option.palette.color(QPalette::WindowText);
    return text.lightness() > 128 ? QColor { 0xd8, 0xa9, 0x70 } : QColor { 0x8a, 0x5a, 0x1a };
}

} // namespace

SuProjectItemDelegate::SuProjectItemDelegate(QObject* parent) :
    QcwFixedRowHeightItemDelegate { parent }
{
}

void SuProjectItemDelegate::setDropTargetIndex(const QModelIndex& index)
{
    mDropTargetIndex = QPersistentModelIndex { index };
}

void SuProjectItemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    QcwFixedRowHeightItemDelegate::paint(painter, option, index);

    if (mDropTargetIndex.isValid() && mDropTargetIndex == index)
    {
        QColor highlight = option.palette.color(QPalette::Highlight);
        highlight.setAlpha(80);
        painter->save();
        painter->fillRect(option.rect, highlight);
        painter->restore();
    }

    // The VCS branch is a separate role so it never becomes part of the node's name. Paint it
    // right after the project name; the name itself is still drawn by the base delegate.
    const QString branch = index.data(SuProjectItemRoles::VcsBranchRole).toString();
    if (!branch.isEmpty())
    {
        QStyleOptionViewItem opt { option };
        initStyleOption(&opt, index);
        const QString name = opt.text;
        opt.text.clear();

        QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();
        const QRect textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, opt.widget);

        const QFontMetrics nameMetrics { opt.font };
        const QString label = QStringLiteral("[%1]").arg(branch);
        constexpr int Gap = 6;
        // Leave room for the status dot in the trailing corner.
        constexpr int Trailing = 20;
        const int branchWidth = nameMetrics.horizontalAdvance(label);
        const int available = textRect.width() - nameMetrics.horizontalAdvance(name) - Gap - Trailing;
        if (!textRect.isEmpty() && available >= branchWidth)
        {
            painter->save();
            painter->setPen(branchTextColor(opt));
            painter->drawText(QRect { textRect.left() + nameMetrics.horizontalAdvance(name) + Gap, textRect.top(),
                                      branchWidth, textRect.height() },
                              Qt::AlignLeft | Qt::AlignVCenter, label);
            painter->restore();
        }
    }

    const auto status = static_cast<SuVcsStatus>(index.data(SuProjectItemRoles::VcsStatusRole).toInt());
    if (status == SuVcsStatus::Untouched)
    {
        return;
    }

    // The model owns the color; a different model falls back to the same shared VCS accents.
    QColor color = index.data(Qt::ForegroundRole).value<QColor>();
    if (!color.isValid())
    {
        color = SuVcsStatusColors::accent(status);
    }
    if (!color.isValid())
    {
        return;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    const QRect row = option.rect;
    // Match the breakpoint gutter's circle-filled codicon: an 8 px dot (radius 4). The old
    // radius was 7, i.e. a 14 px dot, which read much larger than a breakpoint.
    constexpr qreal Radius = 4.0;
    painter->drawEllipse(QPointF { qreal(row.right() - 10), qreal(row.center().y()) }, Radius, Radius);
    painter->restore();
}

QT_END_NAMESPACE
