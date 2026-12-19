// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuDebugViewTypes
 * @brief Stable view types of the debug tool views.
 *
 * @details The main control view (threads/frames and run control) is `gusu.SuDebugView`; the
 * four tool views have their own types. Saved layouts identify each view by its type.
 */
struct SuDebugViewTypes
{
    static constexpr QLatin1String DebugView { "gusu.SuDebugView" };
    static constexpr QLatin1String Variables { "gusu.SuVariablesView" };
    static constexpr QLatin1String Registers { "gusu.SuRegistersView" };
    static constexpr QLatin1String Breakpoints { "gusu.SuBreakPointsView" };
    static constexpr QLatin1String DebuggerConsole { "gusu.SuDebuggerConsole" };
};

QT_END_NAMESPACE
