// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuOverviewRuler.h"

#include <QAbstractScrollArea>
#include <QCoreApplication>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int RulerWidth = 12;
constexpr int MarkHeight = 4;
constexpr int MarkSideMargin = 2;
/// How far from a mark's center a click or hover still counts as that mark.
constexpr int HitTolerance = 6;
/// A stale mark keeps its color but fades, matching the left gutter's hollow token.
constexpr int FadedAlpha = 90;
} // namespace

SuOverviewRuler::SuOverviewRuler(QWidget* parent) :
    QWidget { parent }
{
    setObjectName(QStringLiteral("suOverviewRuler"));
    setFixedWidth(RulerWidth);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
}

void SuOverviewRuler::setMarks(const QList<SuOverviewMark>& marks)
{
    mMarks = marks;
    std::sort(mMarks.begin(), mMarks.end(), [](const SuOverviewMark& left, const SuOverviewMark& right)
    {
        return left.block < right.block;
    });
    mHoveredBlock = -1;
    update();
}

QList<SuOverviewMark> SuOverviewRuler::marks() const
{
    return mMarks;
}

void SuOverviewRuler::setBlockCount(int blockCount)
{
    const int clamped = qMax(0, blockCount);
    if (mBlockCount == clamped)
    {
        return;
    }

    mBlockCount = clamped;
    update();
}

int SuOverviewRuler::blockCount() const
{
    return mBlockCount;
}

void SuOverviewRuler::setScrollArea(QAbstractScrollArea* area)
{
    mScrollArea = area;
}

int SuOverviewRuler::yForBlock(int block) const
{
    if (mBlockCount <= 1)
    {
        return 0;
    }

    // Proportional to the line number, so folding does not move a mark and a single-line
    // first/last block always lands on the rail's ends.
    const int span = qMax(0, height() - MarkHeight);
    const qreal ratio = qreal(qBound(0, block, mBlockCount - 1)) / qreal(mBlockCount - 1);
    return qBound(0, qRound(ratio * span), span);
}

int SuOverviewRuler::markIndexAt(int y) const
{
    int bestIndex = -1;
    int bestDistance = HitTolerance + 1;
    for (int index = 0; index < mMarks.size(); ++index)
    {
        const int center = yForBlock(mMarks.at(index).block) + MarkHeight / 2;
        const int distance = qAbs(center - y);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            bestIndex = index;
        }
    }
    return bestIndex;
}

int SuOverviewRuler::blockAtY(int y) const
{
    const int index = markIndexAt(y);
    return index >= 0 ? mMarks.at(index).block : -1;
}

void SuOverviewRuler::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)

    QPainter painter { this };
    // The rail continues the left gutter, so it uses the same background color; the theme's
    // AlternateBase slot now carries the stronger current-line tint and is not a surface color.
    painter.fillRect(rect(), palette().color(QPalette::Window));

    // The hovered bar gets a faint lane so the pointer's target is obvious without moving the
    // mark itself.
    if (mHoveredBlock >= 0)
    {
        QColor hover = palette().color(QPalette::Highlight);
        hover.setAlpha(45);
        painter.fillRect(QRect { 0, yForBlock(mHoveredBlock) - 1, width(), MarkHeight + 2 }, hover);
    }

    const int markWidth = qMax(1, width() - 2 * MarkSideMargin);
    for (const SuOverviewMark& mark : mMarks)
    {
        QColor color = mark.color.isValid() ? mark.color : palette().color(QPalette::Text);
        if (mark.faded)
        {
            color.setAlpha(qMin(color.alpha(), FadedAlpha));
        }
        painter.fillRect(QRect { MarkSideMargin, yForBlock(mark.block), markWidth, MarkHeight }, color);
    }
}

void SuOverviewRuler::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
    {
        QWidget::mousePressEvent(event);
        return;
    }

    const int index = markIndexAt(int(event->position().y()));
    if (index < 0)
    {
        event->accept();
        return;
    }

    const SuOverviewMark& mark = mMarks.at(index);
    emit markClicked(mark.block, mark.position);
    event->accept();
}

void SuOverviewRuler::mouseMoveEvent(QMouseEvent* event)
{
    const int index = markIndexAt(int(event->position().y()));
    const int hovered = index >= 0 ? mMarks.at(index).block : -1;
    setCursor(hovered >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (hovered != mHoveredBlock)
    {
        mHoveredBlock = hovered;
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void SuOverviewRuler::leaveEvent(QEvent* event)
{
    mHoveredBlock = -1;
    setCursor(Qt::ArrowCursor);
    update();
    QWidget::leaveEvent(event);
}

void SuOverviewRuler::wheelEvent(QWheelEvent* event)
{
    if (mScrollArea && mScrollArea->viewport())
    {
        // The viewport's wheel handler only reads the delta, so forwarding the event keeps the
        // text's own scroll step (including pixel scrolling from a touchpad).
        QCoreApplication::sendEvent(mScrollArea->viewport(), event);
        event->accept();
        return;
    }

    QWidget::wheelEvent(event);
}

bool SuOverviewRuler::event(QEvent* event)
{
    if (event->type() == QEvent::ToolTip)
    {
        auto* help = static_cast<QHelpEvent*>(event);
        const int index = markIndexAt(help->pos().y());
        if (index >= 0 && !mMarks.at(index).toolTip.isEmpty())
        {
            QToolTip::showText(help->globalPos(), mMarks.at(index).toolTip, this);
        }
        else
        {
            QToolTip::hideText();
        }
        return true;
    }

    return QWidget::event(event);
}

QT_END_NAMESPACE
