// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuHtmlPreviewFind.h"

#include "SuFindBar.h"
#include "SuHtmlView.h"

#include <QTimer>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int MaxFindMatches = 20000;
constexpr int FindRefreshMs = 150;
} // namespace

SuHtmlPreviewFind::SuHtmlPreviewFind(SuHtmlView* viewer, SuFindBar* findBar, QObject* parent) :
    QObject { parent }, mViewer { viewer }, mFindBar { findBar }
{
    if (!mViewer || !mFindBar)
    {
        return;
    }

    mFindBar->setReplaceEnabled(false);
    mRefreshTimer = new QTimer { this };
    mRefreshTimer->setSingleShot(true);
    mRefreshTimer->setInterval(FindRefreshMs);
    connect(mRefreshTimer, &QTimer::timeout, this, &SuHtmlPreviewFind::updateMatches);

    connect(mFindBar, &SuFindBar::findNextRequested, this, &SuHtmlPreviewFind::findNext);
    connect(mFindBar, &SuFindBar::findPreviousRequested, this, &SuHtmlPreviewFind::findPrevious);
    connect(mFindBar, &SuFindBar::closeRequested, this, &SuHtmlPreviewFind::closeFindBar);
    connect(mFindBar, &SuFindBar::patternChanged, this, [this]()
    {
        if (mRefreshTimer)
        {
            mRefreshTimer->start();
        }
    });
}

SuHtmlPreviewFind::~SuHtmlPreviewFind() = default;

void SuHtmlPreviewFind::showFind()
{
    if (!mViewer || !mFindBar)
    {
        return;
    }
    seedFromSelection();
    mFindBar->setReplaceEnabled(false);
    mFindBar->showFind();
    updateMatches();
}

void SuHtmlPreviewFind::findNext()
{
    if (!mViewer || !mFindBar)
    {
        return;
    }
    const int count = matchCount();
    if (count == 0)
    {
        updateMatches();
        if (matchCount() == 0)
        {
            return;
        }
    }
    const int next = mCurrentMatch < 0 ? 0 : (mCurrentMatch + 1) % matchCount();
    selectMatch(next);
}

void SuHtmlPreviewFind::findPrevious()
{
    if (!mViewer || !mFindBar)
    {
        return;
    }
    const int count = matchCount();
    if (count == 0)
    {
        updateMatches();
        if (matchCount() == 0)
        {
            return;
        }
    }
    const int previous = mCurrentMatch < 0 ? matchCount() - 1 : (mCurrentMatch - 1 + matchCount()) % matchCount();
    selectMatch(previous);
}

void SuHtmlPreviewFind::updateMatches()
{
    if (!mViewer || !mFindBar)
    {
        return;
    }

    mCurrentMatch = -1;
    if (mFindBar->findText().isEmpty())
    {
        mViewer->clearFindMatches();
        mFindBar->setStatusText({});
        mFindBar->updateButtonsState(false);
        return;
    }

    const QRegularExpression expression = patternExpression();
    if (!expression.isValid())
    {
        mViewer->clearFindMatches();
        mFindBar->setStatusText(tr("Invalid regular expression"));
        mFindBar->updateButtonsState(false);
        return;
    }

    const int count = mViewer->findMatches(expression, mFindBar->wholeWords(), MaxFindMatches);
    if (count == 0)
    {
        mFindBar->setStatusText(tr("No results"));
    }
    else
    {
        mFindBar->setStatusText(tr("%1 matches").arg(count));
    }
    mFindBar->updateButtonsState(count > 0);
}

void SuHtmlPreviewFind::refreshIfVisible()
{
    if (mFindBar && mFindBar->isVisible() && mRefreshTimer)
    {
        mRefreshTimer->start();
    }
}

void SuHtmlPreviewFind::closeFindBar()
{
    if (mRefreshTimer)
    {
        mRefreshTimer->stop();
    }
    if (mFindBar)
    {
        mFindBar->hide();
    }
    if (mViewer)
    {
        mViewer->clearFindMatches();
        mViewer->setFocus(Qt::OtherFocusReason);
    }
    mCurrentMatch = -1;
}

int SuHtmlPreviewFind::matchCount() const
{
    return mViewer ? mViewer->findMatchCount() : 0;
}

int SuHtmlPreviewFind::currentMatchIndex() const
{
    return mCurrentMatch;
}

QRegularExpression SuHtmlPreviewFind::patternExpression() const
{
    if (!mFindBar)
    {
        return {};
    }
    const QString needle = mFindBar->findText();
    if (needle.isEmpty())
    {
        return {};
    }
    const QRegularExpression::PatternOptions options =
        mFindBar->caseSensitive() ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption;
    if (mFindBar->regex())
    {
        return QRegularExpression { needle, options };
    }
    return QRegularExpression { QRegularExpression::escape(needle), options };
}

void SuHtmlPreviewFind::selectMatch(int index)
{
    if (!mViewer || !mFindBar || index < 0 || index >= matchCount())
    {
        return;
    }
    mCurrentMatch = index;
    mViewer->setCurrentFindMatch(index);
    mFindBar->setStatusText(tr("%1 of %2").arg(index + 1).arg(matchCount()));
}

void SuHtmlPreviewFind::seedFromSelection()
{
    if (!mViewer || !mFindBar)
    {
        return;
    }
    const QString selected = mViewer->selectedText();
    if (!selected.isEmpty() && !selected.contains(QLatin1Char('\n')) && selected.size() < 200)
    {
        mFindBar->setFindText(selected);
    }
}

QT_END_NAMESPACE
