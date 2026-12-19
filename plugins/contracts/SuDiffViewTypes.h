// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuDiffViewTypes
 * @brief Stable view type of the generic diff view.
 *
 * @details The type is written into saved layouts, so it must never change once shipped. The
 * view is provided by the `gsdiffview` plugin and can be opened several times per window.
 */
struct SuDiffViewTypes
{
    static constexpr QLatin1String DiffView { "gusu.SuDiffView" };
};

QT_END_NAMESPACE
