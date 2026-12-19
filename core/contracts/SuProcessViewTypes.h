// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuProcessViewTypes
 * @brief Stable view type id of the active process list.
 */
struct SuProcessViewTypes
{
    static constexpr QLatin1String Processes { "gusu.SuProcessesView" };
};

QT_END_NAMESPACE
