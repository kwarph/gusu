// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuIdeWindowActionIds
 * @brief Stable keys of the named menus every IDE profile window offers to views.
 *
 * @details The Build and Run menus are language-neutral: their entries come from
 * SuBuildService and SuRunService, so a C/C++ and a Rust window can publish the same menu
 * targets and let plugins contribute to whichever product is running. Commands themselves stay
 * in SuBuildActionIds/SuRunActionIds; only the menu target keys live here.
 */
struct SuIdeWindowActionIds
{
    /// The window's Build menu target, registered under this key.
    static constexpr QLatin1String BuildMenu { "gusu/Build" };

    /// The window's Run menu target, registered under this key.
    static constexpr QLatin1String RunMenu { "gusu/Run" };
};

QT_END_NAMESPACE
