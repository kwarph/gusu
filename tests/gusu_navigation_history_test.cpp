// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuNavigationHistory: the reference IDE's position-based Back/Forward list (one entry per recorded
// location, forward tail dropped by a new navigation) and its append-only edit-location list
// (15 entries, proximity merge, anchor reset by a new edit, Previous/Next traversal).

#include "SuNavigationHistory.h"

#include <QCoreApplication>
#include <QTextStream>

namespace
{

int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

SuNavigationEntry entry(const QString& path, int line, int column = 1, int offset = -1)
{
    SuNavigationEntry value;
    value.path = path;
    value.line = line;
    value.column = column;
    value.offset = offset;
    return value;
}

QStringList paths(const QList<SuNavigationEntry>& entries)
{
    QStringList result;
    for (const SuNavigationEntry& item : entries)
    {
        result.append(item.path);
    }
    return result;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    // --- Navigation: locations, not files -----------------------------------------------
    SuNavigationHistory history;
    int changes = 0;
    QObject::connect(&history, &SuNavigationHistory::changed, [&changes]()
    {
        ++changes;
    });

    check(!history.canGoBack() && !history.canGoForward(),
          QStringLiteral("an empty history can neither go back nor forward"));
    check(!history.currentEntry().isValid(), QStringLiteral("an empty history has no current entry"));

    history.recordNavigation(entry(QStringLiteral("/a.cpp"), 1));
    check(!history.canGoBack(), QStringLiteral("the first location has nothing behind it"));
    check(history.currentEntry() == entry(QStringLiteral("/a.cpp"), 1),
          QStringLiteral("the first location becomes the current entry"));

    history.recordNavigation(entry(QStringLiteral("/b.cpp"), 10, 4));
    history.recordNavigation(entry(QStringLiteral("/c.cpp"), 3));
    check(history.canGoBack(), QStringLiteral("three locations can go back"));
    check(paths(history.visitedEntries()) == QStringList({ "/c.cpp", "/b.cpp", "/a.cpp" }),
          QStringLiteral("the location list is newest first"));
    check(history.visitedEntries().constFirst() == entry(QStringLiteral("/c.cpp"), 3),
          QStringLiteral("the entry keeps the position it was recorded with"));

    check(history.goBack() == entry(QStringLiteral("/b.cpp"), 10, 4),
          QStringLiteral("Back returns to the previous location"));
    check(history.goBack() == entry(QStringLiteral("/a.cpp"), 1), QStringLiteral("Back reaches the first location"));
    check(!history.goBack().isValid(), QStringLiteral("Back stops at the oldest location"));
    check(history.canGoForward(), QStringLiteral("going back makes Forward available"));

    check(history.goForward() == entry(QStringLiteral("/b.cpp"), 10, 4),
          QStringLiteral("Forward returns the location Back left"));
    check(history.goForward() == entry(QStringLiteral("/c.cpp"), 3),
          QStringLiteral("Forward reaches the newest location"));
    check(!history.goForward().isValid(), QStringLiteral("Forward stops at the newest location"));

    // Recording the location that is already active (the window observes the jump it just
    // replayed) must not drop the forward tail.
    history.goBack();
    const int entriesBeforeRepeat = history.visitedEntries().size();
    history.recordNavigation(entry(QStringLiteral("/b.cpp"), 10, 4));
    check(history.visitedEntries().size() == entriesBeforeRepeat,
          QStringLiteral("re-recording the active location adds nothing"));
    check(history.canGoForward(), QStringLiteral("Forward survives the active location being recorded again"));
    check(history.goForward() == entry(QStringLiteral("/c.cpp"), 3),
          QStringLiteral("Forward still reaches the newer location"));

    // The Back/Forward pulldowns are the trail in each direction, nearest first.
    SuNavigationHistory trail;
    trail.recordNavigation(entry(QStringLiteral("/a.cpp"), 1));
    trail.recordNavigation(entry(QStringLiteral("/b.cpp"), 2));
    trail.recordNavigation(entry(QStringLiteral("/c.cpp"), 3));
    trail.recordNavigation(entry(QStringLiteral("/d.cpp"), 4));
    check(paths(trail.backwardEntries()) == QStringList({ "/c.cpp", "/b.cpp", "/a.cpp" }),
          QStringLiteral("the Back trail lists the older locations nearest first"));
    check(trail.forwardEntries().isEmpty(), QStringLiteral("the Forward trail is empty at the newest location"));
    check(trail.goBack(2) == entry(QStringLiteral("/b.cpp"), 2),
          QStringLiteral("a pulldown item can jump several locations back"));
    check(paths(trail.backwardEntries()) == QStringList({ "/a.cpp" }),
          QStringLiteral("the Back trail shrinks after jumping back"));
    check(paths(trail.forwardEntries()) == QStringList({ "/c.cpp", "/d.cpp" }),
          QStringLiteral("the Forward trail lists the newer locations nearest first"));
    check(trail.goForward(2) == entry(QStringLiteral("/d.cpp"), 4),
          QStringLiteral("a pulldown item can jump several locations forward"));
    check(trail.goBack(100) == entry(QStringLiteral("/a.cpp"), 1),
          QStringLiteral("a long Back jump stops at the oldest location"));
    check(trail.goForward(100) == entry(QStringLiteral("/d.cpp"), 4),
          QStringLiteral("a long Forward jump stops at the newest location"));
    check(!trail.goBack(0).isValid() && trail.currentEntry() == entry(QStringLiteral("/d.cpp"), 4),
          QStringLiteral("a zero-step jump is a no-op"));
    trail.recordNavigation(entry(QStringLiteral("/e.cpp"), 5));
    check(trail.forwardEntries().isEmpty(), QStringLiteral("a new navigation clears the Forward trail"));

    // A navigation inside one file is its own location: the same file may appear several times.
    SuNavigationHistory sameFile;
    sameFile.recordNavigation(entry(QStringLiteral("/a.cpp"), 1));
    sameFile.recordNavigation(entry(QStringLiteral("/a.cpp"), 5));
    sameFile.recordNavigation(entry(QStringLiteral("/b.cpp"), 2));
    check(paths(sameFile.visitedEntries()) == QStringList({ "/b.cpp", "/a.cpp", "/a.cpp" }),
          QStringLiteral("one file may hold several navigation locations"));
    check(sameFile.goBack() == entry(QStringLiteral("/a.cpp"), 5),
          QStringLiteral("Back returns to the previous location inside the same file"));
    check(sameFile.goBack() == entry(QStringLiteral("/a.cpp"), 1),
          QStringLiteral("Back reaches the older location of that file"));

    // A new navigation after Back drops the forward tail; a different position is a new entry.
    SuNavigationHistory truncated;
    truncated.recordNavigation(entry(QStringLiteral("/a.cpp"), 1));
    truncated.recordNavigation(entry(QStringLiteral("/b.cpp"), 2));
    truncated.recordNavigation(entry(QStringLiteral("/c.cpp"), 3));
    truncated.goBack();
    truncated.recordNavigation(entry(QStringLiteral("/d.cpp"), 9));
    check(truncated.visitedEntries().size() == 3,
          QStringLiteral("a new navigation after Back drops the forward locations"));
    check(paths(truncated.visitedEntries()) == QStringList({ "/d.cpp", "/b.cpp", "/a.cpp" }),
          QStringLiteral("the list keeps only the branch that is walked"));

    // The caret of the active entry is updated when the user leaves it.
    SuNavigationHistory updated;
    updated.recordNavigation(entry(QStringLiteral("/a.cpp"), 1));
    updated.recordNavigation(entry(QStringLiteral("/b.cpp"), 2));
    updated.updateCurrentNavigation(entry(QStringLiteral("/b.cpp"), 7, 3));
    check(updated.currentEntry() == entry(QStringLiteral("/b.cpp"), 7, 3),
          QStringLiteral("leaving an editor updates its active location"));
    updated.updateCurrentNavigation(entry(QStringLiteral("/other.cpp"), 4));
    check(updated.currentEntry() == entry(QStringLiteral("/b.cpp"), 7, 3),
          QStringLiteral("an entry for another file does not overwrite the active location"));

    // --- Navigation limit --------------------------------------------------------------
    SuNavigationHistory capped;
    for (int index = 0; index < SuNavigationHistory::VisitLimit + 10; ++index)
    {
        capped.recordNavigation(entry(QStringLiteral("/f%1.cpp").arg(index), index + 1));
    }
    check(capped.visitedEntries().size() == SuNavigationHistory::VisitLimit,
          QStringLiteral("the navigation list keeps at most VisitLimit locations"));
    check(capped.visitedEntries().constFirst() == entry(QStringLiteral("/f59.cpp"), 60),
          QStringLiteral("the newest location survives trimming"));

    // --- Edits: append-only, proximity merge, anchor -----------------------------------
    SuNavigationHistory editHistory;
    check(!editHistory.canGoToPreviousEdit() && !editHistory.canGoToNextEdit(),
          QStringLiteral("an empty edit list has nowhere to walk"));
    check(!editHistory.goToPreviousEdit().isValid() && !editHistory.goToNextEdit().isValid(),
          QStringLiteral("walking an empty edit list returns nothing"));

    editHistory.recordEdit(entry(QStringLiteral("/a.cpp"), 1, 1, 0));
    check(editHistory.canGoToPreviousEdit() && editHistory.canGoToNextEdit(),
          QStringLiteral("both edit actions are available with one location"));
    check(editHistory.goToPreviousEdit() == entry(QStringLiteral("/a.cpp"), 1, 1, 0),
          QStringLiteral("the first Previous anchors on the newest edit"));

    // Typing along one line stays one location: the positions are within the 30-character
    // proximity threshold and the later edit replaces the earlier one at the newest end.
    for (int column = 2; column <= 6; ++column)
    {
        editHistory.recordEdit(entry(QStringLiteral("/a.cpp"), 1, column, column - 1));
    }
    check(editHistory.editEntries().size() == 1, QStringLiteral("typing along one line keeps a single edit location"));
    check(editHistory.editEntries().constFirst() == entry(QStringLiteral("/a.cpp"), 1, 6, 5),
          QStringLiteral("the location follows the caret to the end of the word"));

    editHistory.recordEdit(entry(QStringLiteral("/a.cpp"), 1, 40, 39));
    check(editHistory.editEntries().size() == 2, QStringLiteral("an edit far from the previous one adds a location"));

    editHistory.recordEdit(entry(QStringLiteral("/b.cpp"), 1, 1, 0));
    check(editHistory.editEntries().size() == 3, QStringLiteral("an edit in another file adds a location"));
    check(editHistory.editEntries().constFirst() == entry(QStringLiteral("/b.cpp"), 1, 1, 0),
          QStringLiteral("the edit list is newest first"));

    // Newest-first history is [b, a@40, a@6]. The first Previous goes to the newest edit, the
    // next ones walk towards older locations.
    check(editHistory.goToPreviousEdit() == entry(QStringLiteral("/b.cpp"), 1, 1, 0),
          QStringLiteral("the first Previous after an edit returns the newest location"));
    check(editHistory.goToPreviousEdit() == entry(QStringLiteral("/a.cpp"), 1, 40, 39),
          QStringLiteral("the second Previous moves to the older location"));
    check(editHistory.goToPreviousEdit() == entry(QStringLiteral("/a.cpp"), 1, 6, 5),
          QStringLiteral("Previous reaches the oldest location"));
    check(editHistory.goToPreviousEdit() == entry(QStringLiteral("/a.cpp"), 1, 6, 5),
          QStringLiteral("Previous stays on the oldest location"));
    check(editHistory.goToNextEdit() == entry(QStringLiteral("/a.cpp"), 1, 40, 39),
          QStringLiteral("Next moves towards the newer location"));
    check(editHistory.goToNextEdit() == entry(QStringLiteral("/b.cpp"), 1, 1, 0),
          QStringLiteral("Next reaches the newest location"));
    check(editHistory.goToNextEdit() == entry(QStringLiteral("/b.cpp"), 1, 1, 0),
          QStringLiteral("Next stays on the newest location"));

    // A new edit never truncates the historical locations: it is appended at the newest end and
    // resets the anchor there.
    editHistory.goToPreviousEdit();
    editHistory.goToPreviousEdit();
    const int editsBeforeNew = editHistory.editEntries().size();
    editHistory.recordEdit(entry(QStringLiteral("/c.cpp"), 2, 1, 0));
    check(editHistory.editEntries().size() == editsBeforeNew + 1,
          QStringLiteral("an edit after Previous keeps the newer locations"));
    check(editHistory.editEntries().constFirst() == entry(QStringLiteral("/c.cpp"), 2, 1, 0),
          QStringLiteral("the new edit is appended at the newest end"));
    check(editHistory.goToPreviousEdit() == entry(QStringLiteral("/c.cpp"), 2, 1, 0),
          QStringLiteral("the new edit resets the Previous anchor to the newest location"));

    // resetEditTraversal keeps the anchor but ends the traversal: the next Previous does not
    // walk further back until it is pressed again.
    SuNavigationHistory traversal;
    traversal.recordEdit(entry(QStringLiteral("/a.cpp"), 1, 1, 0));
    traversal.recordEdit(entry(QStringLiteral("/b.cpp"), 1, 1, 0));
    traversal.recordEdit(entry(QStringLiteral("/c.cpp"), 1, 1, 0));
    traversal.goToPreviousEdit();
    traversal.goToPreviousEdit();
    check(traversal.goToPreviousEdit() == entry(QStringLiteral("/a.cpp"), 1, 1, 0),
          QStringLiteral("two Previous presses reach the oldest edit"));
    traversal.resetEditTraversal();
    check(traversal.goToPreviousEdit() == entry(QStringLiteral("/a.cpp"), 1, 1, 0),
          QStringLiteral("a plain cursor move anchors on the current location"));
    check(traversal.goToPreviousEdit() == entry(QStringLiteral("/a.cpp"), 1, 1, 0),
          QStringLiteral("Previous continues to stay at the oldest location"));

    // --- Proximity uses the document offset when known ----------------------------------
    SuNavigationHistory proximity;
    proximity.recordEdit(entry(QStringLiteral("/a.cpp"), 1, 1, 0));
    proximity.recordEdit(entry(QStringLiteral("/a.cpp"), 1, 20, 100));
    check(proximity.editEntries().size() == 2, QStringLiteral("edits farther apart than the threshold are distinct"));
    proximity.recordEdit(entry(QStringLiteral("/a.cpp"), 1, 25, 110));
    check(proximity.editEntries().size() == 2,
          QStringLiteral("an edit within the threshold replaces the nearby location"));
    check(proximity.editEntries().constFirst() == entry(QStringLiteral("/a.cpp"), 1, 25, 110),
          QStringLiteral("the replacement location moves to the newest end"));
    proximity.recordEdit(entry(QStringLiteral("/a.cpp"), 1, 3, 10));
    check(proximity.editEntries().size() == 2, QStringLiteral("the older nearby location is replaced too"));
    check(proximity.editEntries().constLast() == entry(QStringLiteral("/a.cpp"), 1, 25, 110) &&
              proximity.editEntries().constFirst() == entry(QStringLiteral("/a.cpp"), 1, 3, 10),
          QStringLiteral("the historical ordering is preserved"));

    // --- Edit limit ---------------------------------------------------------------------
    SuNavigationHistory cappedEdits;
    for (int index = 0; index < SuNavigationHistory::EditLimit + 5; ++index)
    {
        cappedEdits.recordEdit(entry(QStringLiteral("/e%1.cpp").arg(index), index + 1, 1, index * 100));
    }
    check(cappedEdits.editEntries().size() == SuNavigationHistory::EditLimit,
          QStringLiteral("the edit list keeps at most EditLimit locations"));
    check(cappedEdits.editEntries().constFirst() == entry(QStringLiteral("/e19.cpp"), 20, 1, 1900),
          QStringLiteral("the newest edit survives trimming"));

    // --- Invalid entries and clear ------------------------------------------------------
    SuNavigationHistory invalid;
    invalid.recordNavigation({});
    invalid.recordEdit({});
    invalid.updateCurrentNavigation({});
    check(!invalid.canGoBack() && !invalid.canGoForward(), QStringLiteral("an invalid navigation is ignored"));
    check(invalid.editEntries().isEmpty(), QStringLiteral("an invalid edit is ignored"));

    SuNavigationHistory cleared;
    int clearedChanges = 0;
    QObject::connect(&cleared, &SuNavigationHistory::changed, [&clearedChanges]()
    {
        ++clearedChanges;
    });
    cleared.recordNavigation(entry(QStringLiteral("/a.cpp"), 1));
    cleared.recordEdit(entry(QStringLiteral("/a.cpp"), 3));
    cleared.clear();
    check(!cleared.canGoBack() && cleared.editEntries().isEmpty(), QStringLiteral("clear empties both lists"));
    check(!cleared.currentEntry().isValid(), QStringLiteral("clear leaves no current entry"));
    check(clearedChanges > 0, QStringLiteral("clear announces the change"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
