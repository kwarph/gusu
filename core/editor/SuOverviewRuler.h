// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuTextViewer.h"

#include <QList>
#include <QWidget>

QT_BEGIN_NAMESPACE

class QAbstractScrollArea;
class QEvent;
class QMouseEvent;
class QPaintEvent;
class QWheelEvent;

/**
 * @class SuOverviewRuler
 * @brief The narrow rail on the editor's right edge that maps a whole file to one strip.
 *
 * @details The ruler is presentation only. It receives the already-merged marks from the
 * view (SuPlainTextViewer merges the owners by kind priority), places each one at its line's
 * proportional position — not at its pixel position, so folding and scrolling never move a
 * mark — and reports clicks. It has no document and no theme: a mark's color is chosen by
 * its owner.
 *
 * A mark is a 2 px bar. Clicks within a few pixels of a bar jump to its line; clicks on empty
 * rail do nothing. Hovering the rail shows the tooltip the owner supplied (already aggregated
 * across owners for that line) and highlights the bar under the pointer. Wheel events are
 * forwarded to the scroll area so scrolling over the rail behaves like scrolling over the
 * text.
 */
class GUSU_EXPORT SuOverviewRuler : public QWidget
{
    Q_OBJECT
public:
    explicit SuOverviewRuler(QWidget* parent = nullptr);

    /// Replaces the displayed marks; duplicates for one block keep the first mark.
    void setMarks(const QList<SuOverviewMark>& marks);

    QList<SuOverviewMark> marks() const;

    /// The document's block count, which defines the rail's line scale.
    void setBlockCount(int blockCount);
    int blockCount() const;

    /// The block of the nearest mark at @p y, or -1 when no mark is within reach.
    int blockAtY(int y) const;

    /// The scroll area that wheel events are forwarded to.
    void setScrollArea(QAbstractScrollArea* area);

signals:
    /// A mark was clicked; @p block is its QTextBlock number and @p position the character
    /// offset the owner supplied for navigation (-1 when it supplied none).
    void markClicked(int block, int position);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    bool event(QEvent* event) override;

private:
    int yForBlock(int block) const;
    int markIndexAt(int y) const;

    QList<SuOverviewMark> mMarks;
    QAbstractScrollArea* mScrollArea { nullptr };
    int mBlockCount { 0 };
    int mHoveredBlock { -1 };
};

QT_END_NAMESPACE
