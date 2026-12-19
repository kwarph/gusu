// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuSelectionKeys
 * @brief The window-scope selection topic, kind and payload keys shared by editors and consumers.
 *
 * @details The current text editor publishes SelectionTopic through its window's QcwTopicService
 * while it is the window's currentView(), and publishes an empty payload when it stops being
 * current. The payload is a QVariantMap:
 *
 * - @c kind names the vocabulary (@c gusu/text);
 * - @c path is the absolute file path;
 * - @c position and @c anchor are zero-based QTextDocument character offsets;
 * - @c revision is QTextDocument::revision() at publication time. It is a best-effort stale
 *   marker, not an LSP document version and not a diagnostic version. A reload or a new
 *   document may reset it, so consumers that cache derived data must also compare the path.
 *
 * Consumers subscribe through QcwView::subscribeWindowTopic(), which follows attach, move and
 * teardown and replays the current payload; a view must not cache a QcwWindow or a
 * QcwTopicService. Publishing an empty payload (not clear()) is deliberate: clear() does not
 * notify subscribers, which would leave the Outline showing a stale page.
 *
 * @c CurrentEditorTopic is the activation-only companion: the editor publishes it when it
 * becomes the window's current view and when its path changes, but not on cursor moves or
 * edits. Its payload carries only @c path (an empty map while there is no current editor with
 * a file). The Project view uses it for "Link with Editor", which must not scroll on every
 * cursor move; the Outline keeps using SelectionTopic because it follows the cursor.
 *
 * @note These strings are published to plugins and written into subscriptions; keep them stable.
 */
struct SuSelectionKeys
{
    static constexpr QLatin1String SelectionTopic { "win/gusu/selection/text" };

    /// Published when a text editor becomes the window's current view (or its path changes);
    /// payload: @c path only. Not republished on cursor moves.
    static constexpr QLatin1String CurrentEditorTopic { "win/gusu/editor/current" };

    /**
     * @brief Published immediately before an editor moves the caret for navigation.
     * @details Go to Definition/Line, a problem or search hit, and the reveal helpers publish
     *          the location they are about to leave, with @c path, @c line and @c column
     *          (1-based). The window's `SuNavigationHistory` records this takeoff location, so
     *          Back returns exactly where the jump started, including a jump inside one file.
     *          The matching NavigationTopic then reports the arrival.
     */
    static constexpr QLatin1String NavigationStartTopic { "win/gusu/editor/navigationStarted" };

    /**
     * @brief Published when an editor has finished moving the caret for navigation.
     * @details Same payload as NavigationStartTopic, describing the arrived-at location. The
     *          window records it as the new current navigation location; a plain cursor move
     *          does not publish it.
     */
    static constexpr QLatin1String NavigationTopic { "win/gusu/editor/navigated" };

    /// Payload keys of NavigationStartTopic and NavigationTopic: 1-based line and column.
    static constexpr QLatin1String Line { "line" };
    static constexpr QLatin1String Column { "column" };

    static constexpr QLatin1String TextKind { "gusu/text" };

    static constexpr QLatin1String Kind { "kind" };
    static constexpr QLatin1String Path { "path" };
    static constexpr QLatin1String Position { "position" };
    static constexpr QLatin1String Anchor { "anchor" };
    static constexpr QLatin1String Revision { "revision" };
};

QT_END_NAMESPACE
