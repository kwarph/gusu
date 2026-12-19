// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuRustViewTypes
 * @brief Stable view type ids the Rust IDE profile provides.
 *
 * @details The Rust product has its own project-view id even though both project views show
 * the same generic tree: the id maps to the creator the product actually loads, and saving a
 * session in one product must never recreate a view from the other product's plugin.
 */
struct SuRustViewTypes
{
    /// The Rust project tree.
    static constexpr QLatin1String ProjectView { "gusu.SuRustProjectView" };
};

QT_END_NAMESPACE
