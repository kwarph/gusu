// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuConsoleTypes
 * @brief Stable view type of the generic build/process console.
 */
struct SuConsoleTypes
{
    /// The id stays "gusu.SuConsoleView": it is written into saved layouts, and the view is
    /// the same Console tab, now with build output as its content.
    static constexpr QLatin1String BuildConsole { "gusu.SuConsoleView" };
};

QT_END_NAMESPACE
