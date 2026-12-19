// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCppWindowActionIds
 * @brief Stable keys of the named menus and actions SuCppWindow offers to views.
 *
 * @details SuCppWindow registers its Build menu in QcwWindow's menu table under BuildMenu, and
 * QcwContribution fills it. A view looks the menu up through the owning window and decides what
 * to install. Build command ids themselves are in SuBuildActionIds.
 */
struct SuCppWindowActionIds
{
    /// The window's Build menu target. The key is shared by every IDE profile window and is
    /// defined by SuIdeWindowActionIds; it stays here as an alias for existing view code.
    static constexpr QLatin1String BuildMenu { "gusu/Build" };

    /// The window's Run menu target; see BuildMenu.
    static constexpr QLatin1String RunMenu { "gusu/Run" };

    // --- File > New ---------------------------------------------------------------------
    //
    // The generic File/Folder entries come from SuWindow; these three are the C++ ones, and the
    // C++ window registers them together with their window-scope handlers.

    /// Command that creates a C++ class pair (header and source).
    static constexpr QLatin1String NewCppClassCommand { "gusu/File/newCppClass" };

    /// Command that creates one C/C++ header file.
    static constexpr QLatin1String NewCppHeaderCommand { "gusu/File/newCppHeader" };

    /// Command that creates one C/C++ source file.
    static constexpr QLatin1String NewCppSourceCommand { "gusu/File/newCppSource" };

    /// Contribution ids that append the three commands to the File > New submenu.
    static constexpr QLatin1String NewCppClassContribution { "gusu/File/New/newCppClass" };
    static constexpr QLatin1String NewCppHeaderContribution { "gusu/File/New/newCppHeader" };
    static constexpr QLatin1String NewCppSourceContribution { "gusu/File/New/newCppSource" };
};

QT_END_NAMESPACE
