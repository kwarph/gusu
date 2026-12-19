// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuRustPerspectiveTypes
 * @brief Stable perspective ids of the Rust IDE product.
 */
struct SuRustPerspectiveTypes
{
    /// The Rust main perspective.
    static constexpr QLatin1String Rust { "gusu.SuRustPerspective" };

    /// The Rust debug perspective (Debug/Variables/Break Points over the Rust project view).
    static constexpr QLatin1String RustDebug { "gusu.SuRustDebugPerspective" };
};

QT_END_NAMESPACE
