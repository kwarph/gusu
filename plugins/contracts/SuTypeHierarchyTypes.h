// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuTypeHierarchyTypes
 * @brief Stable view type and command topic of the Type Hierarchy view.
 *
 * @details An editor that has a language service publishes the cursor position on
 * @c RequestTopic after revealing the view; the view asks the language service for the type at
 * that position. @c Line and @c Character are zero-based LSP positions, matching the language
 * service contract.
 */
struct SuTypeHierarchyTypes
{
    static constexpr QLatin1String View { "gusu.SuTypeHierarchyView" };

    /// Window topic: an editor asks the view to show the hierarchy at a cursor position.
    static constexpr QLatin1String RequestTopic { "win/gusu/typehierarchy/request" };

    static constexpr QLatin1String Path { "path" };
    static constexpr QLatin1String Line { "line" };
    static constexpr QLatin1String Character { "character" };
};

QT_END_NAMESPACE
