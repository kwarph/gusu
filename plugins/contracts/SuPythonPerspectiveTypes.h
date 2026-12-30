// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuPythonPerspectiveTypes
 * @brief Stable perspective ids of the Python IDE product.
 */
struct SuPythonPerspectiveTypes
{
    /// The Python main perspective.
    static constexpr QLatin1String Python { "gusu.SuPythonPerspective" };

    /// The Python debug perspective.
    static constexpr QLatin1String PythonDebug { "gusu.SuPythonDebugPerspective" };
};

QT_END_NAMESPACE
