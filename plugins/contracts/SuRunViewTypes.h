// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuRunViewTypes
 * @brief Stable view type ids of the Run feature.
 */
struct SuRunViewTypes
{
    static constexpr QLatin1String Executables { "gusu.SuExecutablesView" };
    static constexpr QLatin1String RunConsoleHost { "gusu.SuRunConsoleHost" };
};

QT_END_NAMESPACE
