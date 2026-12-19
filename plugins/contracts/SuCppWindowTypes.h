// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCppWindowTypes
 * @brief Stable ids of the C/C++ IDE profile.
 *
 * @details The application shell passes Window to SuWorkbench. Project-creation grouping labels
 * are display text and live with the creators, not in this contract.
 */
struct SuCppWindowTypes
{
    static constexpr QLatin1String Window { "gusu.SuCppWindow" };
};

QT_END_NAMESPACE
