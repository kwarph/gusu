// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuOutlineTypes
 * @brief Stable view type of the language-neutral Outline host.
 *
 * @details The type is written into saved layouts, so it must never change once shipped. The
 * host lives in the `gsoutline` plugin; language editors provide the page it shows.
 */
struct SuOutlineTypes
{
    static constexpr QLatin1String Outline { "gusu.SuOutlineView" };
};

QT_END_NAMESPACE
