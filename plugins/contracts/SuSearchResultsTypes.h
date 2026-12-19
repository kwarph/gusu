// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuSearchResultsTypes
 * @brief Stable view type of the generic Search Results panel.
 *
 * @details The type is written into saved layouts, so it must never change once shipped. The
 * panel (view + model) is provided by the `gssearchresultsview` plugin and receives its content
 * through SuSearchResultsService; the C++ perspectives pre-create it in the bottom folder.
 */
struct SuSearchResultsTypes
{
    static constexpr QLatin1String SearchResults { "gusu.SuSearchResultsView" };
};

QT_END_NAMESPACE
