// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuRunActionIds
 * @brief Stable ids for the Run menu, the Executables view and profile current-file commands.
 */
struct SuRunActionIds
{
    static constexpr QLatin1String Run { "gusu/Run/run" };
    /// Debug the current source file through the language's direct DAP adapter.
    static constexpr QLatin1String DebugCurrentFile { "gusu/Run/debugCurrentFile" };
    static constexpr QLatin1String Stop { "gusu/Run/stop" };
    /// Opens the current profile's saved run configurations, when it has such a view.
    static constexpr QLatin1String RunConfigurations { "gusu/Run/runConfigurations" };
    static constexpr QLatin1String RefreshExecutables { "gusu/Run/refreshExecutables" };
    static constexpr QLatin1String ShowTests { "gusu/Run/showTests" };
    static constexpr QLatin1String OpenContainingFolder { "gusu/Run/openContainingFolder" };
    static constexpr QLatin1String CopyPath { "gusu/Run/copyPath" };
};

QT_END_NAMESPACE
