// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuBuildActionIds
 * @brief Stable ids for build commands that IDE profile windows contribute.
 *
 * @details These ids are application-level because the build service is application/workspace
 * scoped. A profile still owns the menu that contributes them: the C++ window contributes the
 * Build menu, while a profile without build support contributes nothing.
 */
struct SuBuildActionIds
{
    /// Opens the active project's build settings (the same action as the main tool bar's gear).
    static constexpr QLatin1String Settings { "gusu/Build/settings" };
    static constexpr QLatin1String Configure { "gusu/Build/configure" };
    static constexpr QLatin1String Build { "gusu/Build/build" };
    static constexpr QLatin1String Rebuild { "gusu/Build/rebuild" };
    static constexpr QLatin1String Clean { "gusu/Build/clean" };
    static constexpr QLatin1String Stop { "gusu/Build/stop" };
    static constexpr QLatin1String BuildTarget { "gusu/Build/buildTarget" };
};

QT_END_NAMESPACE
