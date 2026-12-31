// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuNavigationHistory.h"

#include <QtGlobal>

QT_BEGIN_NAMESPACE

SuNavigationHistory::SuNavigationHistory(QObject* parent) :
    QObject { parent }
{
}

SuNavigationHistory::~SuNavigationHistory() = default;

void SuNavigationHistory::recordNavigation(const SuNavigationEntry& entry)
{
    if (!entry.isValid())
    {
        return;
    }

    // Recording the location that is already active must not truncate the forward tail: the
    // window observes the jump it just replayed (Back opens the tab, which changes the current
    // view), and that observation is not a new navigation.
    if (mNavigationIndex >= 0 && mNavigationIndex < mNavigations.size() && mNavigations.at(mNavigationIndex) == entry)
    {
        return;
    }

    // A new navigation after Back drops the forward tail, like a new action after undo. The
    // list is oldest-first, so the forward entries are the ones after the cursor.
    while (mNavigations.size() > mNavigationIndex + 1)
    {
        mNavigations.removeLast();
    }

    mNavigations.append(entry);
    trimNavigations();
    mNavigationIndex = mNavigations.size() - 1;
    emit changed();
}

void SuNavigationHistory::updateCurrentNavigation(const SuNavigationEntry& entry)
{
    if (!entry.isValid() || mNavigationIndex < 0 || mNavigationIndex >= mNavigations.size())
    {
        return;
    }

    if (mNavigations.at(mNavigationIndex).path != entry.path)
    {
        return;
    }

    if (mNavigations.at(mNavigationIndex) == entry)
    {
        mNavigations[mNavigationIndex].offset = entry.offset;
        return;
    }

    mNavigations[mNavigationIndex] = entry;
    emit changed();
}

bool SuNavigationHistory::canGoBack() const
{
    return mNavigationIndex > 0;
}

bool SuNavigationHistory::canGoForward() const
{
    return mNavigationIndex >= 0 && mNavigationIndex + 1 < mNavigations.size();
}

SuNavigationEntry SuNavigationHistory::goBack(int steps)
{
    if (steps <= 0 || !canGoBack())
    {
        return {};
    }

    mNavigationIndex = qMax(0, mNavigationIndex - steps);
    emit changed();
    return mNavigations.at(mNavigationIndex);
}

SuNavigationEntry SuNavigationHistory::goForward(int steps)
{
    if (steps <= 0 || !canGoForward())
    {
        return {};
    }

    mNavigationIndex = qMin(mNavigations.size() - 1, mNavigationIndex + steps);
    emit changed();
    return mNavigations.at(mNavigationIndex);
}

QList<SuNavigationEntry> SuNavigationHistory::backwardEntries() const
{
    QList<SuNavigationEntry> result;
    for (int index = mNavigationIndex - 1; index >= 0; --index)
    {
        result.append(mNavigations.at(index));
    }
    return result;
}

QList<SuNavigationEntry> SuNavigationHistory::forwardEntries() const
{
    QList<SuNavigationEntry> result;
    for (int index = mNavigationIndex + 1; index < mNavigations.size(); ++index)
    {
        result.append(mNavigations.at(index));
    }
    return result;
}

void SuNavigationHistory::recordEdit(const SuNavigationEntry& entry)
{
    if (!entry.isValid())
    {
        return;
    }

    // The reference IDE's addOrReplace() removes every co-located entry (not only the newest one), then
    // appends the new location. Editing near an old location moves that location to the newest
    // end, so the bounded list stays a set of distinct regions.
    for (int index = mEdits.size() - 1; index >= 0; --index)
    {
        if (areCoLocated(mEdits.at(index), entry))
        {
            mEdits.removeAt(index);
        }
    }

    mEdits.append(entry);
    while (mEdits.size() > EditLimit)
    {
        mEdits.removeFirst();
    }

    // A new edit is always the newest location and resets the anchor there. The reference IDE does the
    // same in HistoryTracker::addLast().
    mEditIndex = mEdits.size() - 1;
    mEditTraversal = EditTraversal::None;
    emit changed();
}

bool SuNavigationHistory::canGoToPreviousEdit() const
{
    return !mEdits.isEmpty();
}

bool SuNavigationHistory::canGoToNextEdit() const
{
    return !mEdits.isEmpty();
}

SuNavigationEntry SuNavigationHistory::goToPreviousEdit()
{
    if (mEdits.isEmpty())
    {
        return {};
    }

    if (mEditIndex < 0)
    {
        mEditIndex = mEdits.size() - 1;
    }

    // The first Previous after an edit anchors on the newest edit; only a second press in the
    // same traversal direction walks towards older locations.
    if (mEditTraversal == EditTraversal::Backward && mEditIndex > 0)
    {
        --mEditIndex;
    }

    mEditTraversal = EditTraversal::Backward;
    emit changed();
    return mEdits.at(mEditIndex);
}

SuNavigationEntry SuNavigationHistory::goToNextEdit()
{
    if (mEdits.isEmpty())
    {
        return {};
    }

    if (mEditIndex < 0)
    {
        mEditIndex = mEdits.size() - 1;
    }

    if (mEditIndex + 1 < mEdits.size())
    {
        ++mEditIndex;
    }

    mEditTraversal = EditTraversal::Forward;
    emit changed();
    return mEdits.at(mEditIndex);
}

void SuNavigationHistory::resetEditTraversal()
{
    mEditTraversal = EditTraversal::None;
}

QList<SuNavigationEntry> SuNavigationHistory::visitedEntries() const
{
    QList<SuNavigationEntry> result;
    result.reserve(mNavigations.size());
    for (int index = mNavigations.size() - 1; index >= 0; --index)
    {
        result.append(mNavigations.at(index));
    }
    return result;
}

QList<SuNavigationEntry> SuNavigationHistory::editEntries() const
{
    QList<SuNavigationEntry> result;
    result.reserve(mEdits.size());
    for (int index = mEdits.size() - 1; index >= 0; --index)
    {
        result.append(mEdits.at(index));
    }
    return result;
}

SuNavigationEntry SuNavigationHistory::currentEntry() const
{
    return mNavigationIndex >= 0 && mNavigationIndex < mNavigations.size() ? mNavigations.at(mNavigationIndex) :
                                                                             SuNavigationEntry {};
}

void SuNavigationHistory::clear()
{
    const bool hadState = !mNavigations.isEmpty() || !mEdits.isEmpty();
    mNavigations.clear();
    mNavigationIndex = 0;
    mEdits.clear();
    mEditIndex = -1;
    mEditTraversal = EditTraversal::None;
    if (hadState)
    {
        emit changed();
    }
}

bool SuNavigationHistory::areCoLocated(const SuNavigationEntry& left, const SuNavigationEntry& right)
{
    if (left.path != right.path)
    {
        return false;
    }

    // The producer normally records the QTextDocument offset. When it does not (unit tests and
    // editors without a text viewer), fall back to the line/column pair, which is precise enough
    // for the same-line typing case.
    if (left.offset >= 0 && right.offset >= 0)
    {
        return qAbs(left.offset - right.offset) < EditProximity;
    }

    return left.line == right.line && qAbs(left.column - right.column) < EditProximity;
}

void SuNavigationHistory::trimNavigations()
{
    while (mNavigations.size() > VisitLimit)
    {
        mNavigations.removeFirst();
        if (mNavigationIndex > 0)
        {
            --mNavigationIndex;
        }
    }
}

QT_END_NAMESPACE
