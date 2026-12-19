// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>
#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCppEditorSettings
 * @brief Settings used by the C/C++ editor and by its Editor > C/C++ preferences page.
 *
 * @details Formatting style stays in the project's `.clang-format`; only the on-save switch
 * lives here. The key moved out of the generic editor page because it only affects the C/C++
 * editor (the formatter is clangd's).
 */
struct SuCppEditorSettings
{
    static constexpr QLatin1String FormatOnSaveKey { "gusu/editor/cpp/formatOnSave" };

    static bool formatOnSave()
    {
        return QcwSettings::get().value(FormatOnSaveKey, false).toBool();
    }
};

QT_END_NAMESPACE
