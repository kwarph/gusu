// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QList>
#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuNavigationEntry
 * @brief One place in a file a history can return to.
 *
 * @details `line` and `column` are 1-based, the same convention `SuEditorService::openFileAt()`
 * uses, so an entry can be replayed without converting anything. `offset` is the 0-based
 * QTextDocument character offset when the producer knew it; the Back/Forward history only needs
 * line/column, while the edit history uses the offset for the reference IDE's proximity merge. `-1` means
 * "unknown". `isValid()` is the only precondition the history applies; an empty path is how
 * "nowhere" is spelled.
 *
 * Equality is the addressable location (path, line, column); `offset` may differ between two
 * entries that describe the same caret (one producer knows the offset, another does not).
 */
struct GUSU_EXPORT SuNavigationEntry
{
    QString path;
    int line { 1 };
    int column { 1 };
    int offset { -1 };

    bool isValid() const
    {
        return !path.isEmpty() && line > 0;
    }

    bool operator==(const SuNavigationEntry& other) const
    {
        return path == other.path && line == other.line && column == other.column;
    }

    bool operator!=(const SuNavigationEntry& other) const
    {
        return !(*this == other);
    }
};

/**
 * @class SuNavigationHistory
 * @brief The window's Back/Forward navigation history and its edit-location history.
 *
 * @details The two lists follow the reference IDE's text editors, not a generic undo stack:
 *
 * - **Navigation (Back/Forward).** A list of *locations* (path + caret), oldest first, with a
 *   cursor. Every significant location change is recorded: opening/switching an editor and a
 *   navigation inside one file both add an entry, so a file may appear several times at
 *   different positions. `recordNavigation()` first drops the entries ahead of the cursor (a
 *   new action after Back, exactly like the reference IDE's `removeForwardEntries()`), then appends the
 *   new location; recording the location that is already current is a no-op, which keeps the
 *   forward tail intact when the window observes a jump it just replayed. `goBack()` and
 *   `goForward()` only move the cursor and return the location to restore; the window updates
 *   the current entry to the caret it is leaving before moving. The list holds at most
 *   `VisitLimit` (50) locations, the reference IDE's workbench navigation-history capacity.
 *
 * - **Edit locations (Previous/Next Edit Location).** A linear, append-only list of at most
 *   `EditLimit` (15) edit positions, oldest first, with a browse anchor. The reference IDE's
 *   `HistoryTracker` semantics apply: a new edit is always appended at the newest end (it never
 *   truncates the entries ahead of the anchor), the anchor moves to the new edit, and existing
 *   entries within `EditProximity` (30 characters) of the new position are removed first, so a
 *   nearby edit moves an old location to the newest end instead of adding noise. Previous walks
 *   the anchor towards older locations; Next towards newer ones. At either end the action stays
 *   on the current location, and both actions are enabled whenever the list is not empty.
 *   `resetEditTraversal()` marks a plain cursor movement: the anchor stays where it is (the reference IDE
 *   keeps it for exploring that region), but the next Previous/Next starts from the anchor again
 *   instead of continuing in the previous direction.
 *
 * The class knows nothing about tabs, windows or editors: it stores paths, positions and
 * publishes `changed()` so the owner can refresh its actions and menus.
 *
 * @note The reference IDE keeps the edit history application-wide; gusu keeps it per window because
 *       `SuNavigationHistory` belongs to the window. The Back/Forward history is per window in
 *       both (the reference IDE's is per workbench page).
 *
 * @see SuNavigationEntry, SuWindow
 */
class GUSU_EXPORT SuNavigationHistory : public QObject
{
    Q_OBJECT
public:
    /// Navigation locations kept; the reference IDE's workbench navigation history capacity.
    static constexpr int VisitLimit = 50;

    /// Edit locations kept; the reference IDE's EDIT_LOCATION_HISTORY_SIZE.
    static constexpr int EditLimit = 15;

    /// The reference IDE's EditPosition::PROXIMITY_THRESHOLD, in UTF-16 characters.
    static constexpr int EditProximity = 30;

    explicit SuNavigationHistory(QObject* parent = nullptr);
    ~SuNavigationHistory() override;

    /**
     * @brief Records a navigation location, appending it after the active entry.
     * @details Drops the forward entries first (new action after Back), then appends. A call
     * that records the location already active is ignored, so the window can safely observe the
     * jump it just replayed.
     */
    void recordNavigation(const SuNavigationEntry& entry);

    /**
     * @brief Updates the active navigation entry to @p entry's position.
     * @details Used when the window leaves an editor: the reference IDE updates the current location to
     * the caret being left, so Forward later returns there. Silently ignores a different path.
     */
    void updateCurrentNavigation(const SuNavigationEntry& entry);

    bool canGoBack() const;
    bool canGoForward() const;

    /// Moves the navigation cursor @p steps locations and returns the one to restore; invalid
    /// at the ends. The default is the toolbar's one-step Back/Forward.
    SuNavigationEntry goBack(int steps = 1);
    SuNavigationEntry goForward(int steps = 1);

    /// The Back dropdown: entries before the cursor, nearest first (the reference IDE's restore order).
    QList<SuNavigationEntry> backwardEntries() const;

    /// The Forward dropdown: entries after the cursor, nearest first (the reference IDE's restore order).
    QList<SuNavigationEntry> forwardEntries() const;

    /// Records an edit location (appends at the newest end and merges nearby entries).
    void recordEdit(const SuNavigationEntry& entry);

    /// Both edit actions are enabled whenever there is at least one edit location.
    bool canGoToPreviousEdit() const;
    bool canGoToNextEdit() const;

    /// Moves the edit anchor and returns the location to reveal; invalid when the list is empty.
    SuNavigationEntry goToPreviousEdit();
    SuNavigationEntry goToNextEdit();

    /// A plain cursor move: keep the anchor but end the current traversal direction.
    void resetEditTraversal();

    /// The navigation locations, newest first (the menu's order).
    QList<SuNavigationEntry> visitedEntries() const;

    /// The edit locations, newest first (the menu's order).
    QList<SuNavigationEntry> editEntries() const;

    /// The navigation location the cursor points at; invalid before the first record.
    SuNavigationEntry currentEntry() const;

    void clear();

signals:
    /// The lists or their cursors changed; actions and menus must re-read them.
    void changed();

private:
    enum class EditTraversal
    {
        None,
        Backward,
        Forward
    };

    /// The reference IDE's EditPosition::areCoLocated(): the same file and caret centers less than
    /// EditProximity characters apart.
    static bool areCoLocated(const SuNavigationEntry& left, const SuNavigationEntry& right);
    void trimNavigations();

    QList<SuNavigationEntry> mNavigations; // oldest first
    int mNavigationIndex { 0 };
    QList<SuNavigationEntry> mEdits; // oldest first
    int mEditIndex { -1 };
    EditTraversal mEditTraversal { EditTraversal::None };
};

QT_END_NAMESPACE
