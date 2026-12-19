// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QList>
#include <QObject>
#include <QTextCursor>

QT_BEGIN_NAMESPACE

class SuFindBar;
class SuTextViewer;
class SuFindControllerPrivate;

/**
 * @class SuFindController
 * @brief The find behavior of one SuTextViewer: matching, next/previous and the status line.
 *
 * @details The bar is only the UI; this object owns the match list and talks to the document
 * through SuTextViewer, so any consumer that has a viewer and a bar gets the same behavior
 * (the console and the editor find bars). Matching is a literal substring search, or a
 * single-line regular expression when the bar's Regex option is on, with the bar's case and
 * whole-word options. Matches are recomputed 150 ms after the pattern or the document changes,
 * capped so a pathological pattern cannot build an unbounded cursor list.
 *
 * Replace uses the same pattern: literal text stays literal, and a regex replacement expands
 * `$0`/`$1`/`${n}`/`\1` like Find in Files. The bar's Preserve Case option adapts the
 * replacement to the matched text's case. Replace All uses one edit block.
 * Read-only viewers never see the replace row.
 */
class GUSU_EXPORT SuFindController : public QObject
{
    Q_OBJECT

public:
    SuFindController(SuTextViewer* viewer, SuFindBar* findBar, QObject* parent = nullptr);
    ~SuFindController() override;

    /// Shows the bar in find mode, seeds it from a single-line selection and recomputes.
    void showFind();

    /// Shows the bar in replace mode, seeded from a single-line selection like showFind().
    /// A read-only viewer falls back to find mode.
    void showReplace();

    /// Hides the bar and drops the match list.
    void closeFindBar();

    void findNext();
    void findPrevious();

    /// Replaces the selected match (or the tracked current match), or selects the first match
    /// when neither exists.
    void replaceCurrent();

    /// Replaces every match in one undo step.
    void replaceAll();

    /// Recomputes the matches from the viewer's document and the bar's options.
    void updateMatches();

    int matchCount() const;
    int currentMatchIndex() const;

private:
    SuFindControllerPrivate* impl;
};

QT_END_NAMESPACE
