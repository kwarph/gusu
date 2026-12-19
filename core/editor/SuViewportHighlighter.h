// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QObject>
#include <QPointer>

QT_BEGIN_NAMESPACE

class QTimer;
class SuHighlighter;
class SuTextViewer;

/**
 * @class SuViewportHighlighter
 * @brief Keeps a large document's syntax formatting limited to the visible block range.
 *
 * @details The highlighter still computes its lexer state across the whole document on the
 * first pass (multi-line comments/strings must stay correct), but only blocks in the viewport
 * get QTextCharFormat ranges. The coordinator listens to the viewer's viewport changes and
 * asks for a refresh, coalescing several scroll events into one. The highlighter's per-block
 * cache means only blocks not formatted for the current theme and text are rehighlighted; the
 * coordinator owns no document and never edits it.
 */
class GUSU_EXPORT SuViewportHighlighter : public QObject
{
    Q_OBJECT
public:
    SuViewportHighlighter(SuHighlighter* highlighter, SuTextViewer* viewer, QObject* parent = nullptr);

    /// Extra blocks above and below the viewport kept formatted for smooth scrolling.
    void setMargin(int blocks);
    int margin() const;

    /// Sets the current viewport range without re-applying formats (used before the first pass).
    void updateRangeNow();

    /// Schedules a refresh of the visible blocks; repeated viewport changes coalesce.
    void scheduleRefresh();

    /// Applies the current range and re-applies its formats immediately.
    void refreshNow();

private:
    void applyRange();

    QPointer<SuHighlighter> mHighlighter;
    QPointer<SuTextViewer> mViewer;
    QTimer* mTimer { nullptr };
    int mMargin { 80 };
};

QT_END_NAMESPACE
