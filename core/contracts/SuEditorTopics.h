// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuEditorTopics
 * @brief Application topics an editor publishes, and the payload key they carry.
 *
 * @details The payload is a QVariantMap with SuEditorTopics::PathKey set to the absolute path
 * the topic is about. Consumers (Project, Problems, the window) subscribe through
 * QcwTopicService::forApplication() and never reach for an editor object.
 *
 * @note These strings are published to plugins and written into subscriptions; keep them stable.
 */
struct SuEditorTopics
{
    /// A document was loaded into an editor tab.
    static constexpr QLatin1String Opened { "app/gusu/editor/opened" };

    /// An editor tab is going away (the document was replaced or the view is destroyed).
    static constexpr QLatin1String Closed { "app/gusu/editor/closed" };

    /// A document was written to disk.
    static constexpr QLatin1String Saved { "app/gusu/editor/saved" };

    /// A saved document moved to another path (Save As, or a project rename).
    static constexpr QLatin1String PathChanged { "app/gusu/editor/pathChanged" };

    /// Payload key shared by every editor topic: the absolute path.
    static constexpr QLatin1String PathKey { "path" };
};

QT_END_NAMESPACE
