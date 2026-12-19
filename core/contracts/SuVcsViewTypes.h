// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuVcsViewTypes
 * @brief Stable view type ids of the VCS module.
 *
 * @details The ids are written into saved layouts, so they must never change once shipped.
 * The Changes panel is provided by the `gsvcschangesview` plugin; the C++ perspectives
 * pre-create it in the bottom folder next to Problems and Search Results. The diff view is
 * provided by `gsvcsdiffview` and created on demand by the Changes creator (or restored as a
 * shared-folder tab); it can have several instances, one per compared file. The history view
 * is provided by `gsvcshistoryview`, is one per window and is pre-created in the bottom folder;
 * the Log command retargets it. The VCS service plugin (`gsvcsservice`) does not know this
 * header, and no view plugin links another. The console is provided by `gsvcsconsole` and shows
 * live fetch/pull/push output; it is one per window in the bottom folder.
 */
struct SuVcsViewTypes
{
    static constexpr QLatin1String Changes { "gusu.SuVcsChangesView" };
    static constexpr QLatin1String DiffView { "gusu.SuVcsDiffView" };
    static constexpr QLatin1String History { "gusu.SuVcsHistoryView" };
    static constexpr QLatin1String Console { "gusu.SuVcsConsole" };
};

QT_END_NAMESPACE
