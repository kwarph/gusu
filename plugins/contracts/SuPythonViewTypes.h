// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuPythonViewTypes
 * @brief Stable view type ids the Python IDE profile provides.
 */
struct SuPythonViewTypes
{
    /// The Python project tree.
    static constexpr QLatin1String ProjectView { "gusu.SuPythonProjectView" };

    /// Saved Python run/debug configurations for the active project.
    static constexpr QLatin1String RunConfigurations { "gusu.SuPythonRunConfigurations" };
};

QT_END_NAMESPACE
