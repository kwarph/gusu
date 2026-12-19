// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCppViewTypes
 * @brief Stable view type ids of the C/C++ IDE profile.
 *
 * @details A perspective lays a view out by asking QcwPerspective::getOrCreateView() for its
 * QcwViewCreator type. Sharing that id through this contract keeps the perspective plugin and
 * the view plugin independent: neither links nor includes the other.
 */
struct SuCppViewTypes
{
    static constexpr QLatin1String ProjectView { "gusu.SuCppProjectView" };
};

QT_END_NAMESPACE
