// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuRustWindowTypes
 * @brief Stable window and project-category ids of the Rust IDE product.
 *
 * @details `apps/gusu_rust` passes Window to SuWorkbench, so the workbench creates the Rust
 * window creator and nothing from another product. The ids are persisted in window state and
 * must never change.
 */
struct SuRustWindowTypes
{
    /// The main window type of the Rust IDE product.
    static constexpr QLatin1String Window { "gusu.SuRustWindow" };

    /// Stable machine id of the Rust product.
    static constexpr QLatin1String ProductId { "rust" };

    /// User-visible language name used in product copy.
    static constexpr QLatin1String LanguageName { "Rust" };

    /// The project category Rust project creators report.
    static constexpr QLatin1String ProjectCategory { "Rust" };
};

QT_END_NAMESPACE
