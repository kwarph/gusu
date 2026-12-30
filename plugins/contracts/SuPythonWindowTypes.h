// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuPythonWindowTypes
 * @brief Stable window and project-category ids of the Python IDE product.
 */
struct SuPythonWindowTypes
{
    /// The main window type of the Python IDE product.
    static constexpr QLatin1String Window { "gusu.SuPythonWindow" };

    /// The project category Python project creators report.
    static constexpr QLatin1String ProjectCategory { "Python" };
};

QT_END_NAMESPACE
