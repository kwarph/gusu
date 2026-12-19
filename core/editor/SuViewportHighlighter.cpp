// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuViewportHighlighter.h"

#include "SuHighlighter.h"
#include "SuTextViewer.h"

#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>

#include <algorithm>

QT_BEGIN_NAMESPACE

SuViewportHighlighter::SuViewportHighlighter(SuHighlighter* highlighter, SuTextViewer* viewer, QObject* parent) :
    QObject { parent }, mHighlighter { highlighter }, mViewer { viewer }, mTimer { new QTimer { this } }
{
    mTimer->setSingleShot(true);
    mTimer->setInterval(0);
    connect(mTimer, &QTimer::timeout, this, &SuViewportHighlighter::refreshNow);
    if (mViewer)
    {
        connect(mViewer, &SuTextViewer::viewportChanged, this, &SuViewportHighlighter::scheduleRefresh);
    }
}

void SuViewportHighlighter::setMargin(int blocks)
{
    mMargin = qMax(0, blocks);
}

int SuViewportHighlighter::margin() const
{
    return mMargin;
}

void SuViewportHighlighter::applyRange()
{
    if (!mHighlighter || !mViewer)
    {
        return;
    }
    QTextDocument* document = mHighlighter->document();
    if (!document || document->blockCount() <= 0)
    {
        return;
    }

    QPair<int, int> range = mViewer->visibleBlockRange();
    const bool hasViewport = range.first >= 0 && range.second >= range.first;
    const int first = hasViewport ? range.first : 0;
    const int last = hasViewport ? range.second : 0;
    const int viewportFirst = qMax(0, first - mMargin);
    const int viewportLast = qMin(document->blockCount() - 1, last + mMargin);
    mHighlighter->setViewportBlockRange(viewportFirst, viewportLast);
}

void SuViewportHighlighter::updateRangeNow()
{
    applyRange();
}

void SuViewportHighlighter::scheduleRefresh()
{
    if (mTimer && !mTimer->isActive())
    {
        mTimer->start();
    }
}

void SuViewportHighlighter::refreshNow()
{
    if (mTimer)
    {
        mTimer->stop();
    }
    applyRange();
    if (mHighlighter)
    {
        mHighlighter->refreshVisibleBlocks();
    }
}

QT_END_NAMESPACE
