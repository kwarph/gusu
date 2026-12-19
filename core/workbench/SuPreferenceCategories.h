// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

QT_BEGIN_NAMESPACE

/**
 * @brief Registers the gusu preferences tree's category titles and sibling order.
 *
 * @details QCW labels a page-less group with its raw key and orders siblings by key. The
 * product tree needs titles such as `C/C++` for `cpp` and an order that does not follow the
 * alphabet, so gusu registers a label and an order for each category once, before any
 * preferences window opens. A group that has a page keeps the page's own name().
 *
 * The function is idempotent; calling it again simply replaces the same registrations.
 */
GUSU_EXPORT void registerGusuPreferenceCategories();

/**
 * @brief The description shown on a page-less category's overview page.
 * @return A translated description, or an empty string when the group has none.
 */
GUSU_EXPORT QString preferenceOverviewDescription(const QString& group);

/**
 * @brief Gives every page-less preferences category an overview page.
 *
 * @details The preferences tree contains intermediate groups (`cpp/build`,
 * `rust/build/systems`, ...) that only organize their children and therefore have no page.
 * This function scans the registered pages, builds a `SuPreferencesOverviewPage` for every
 * ancestor group that has no page and registers it, so the tree row shows a description and
 * links to its direct children.
 *
 * All plugins must have registered their pages before this runs; `SuWorkbench::start` calls
 * it after the Global page and the service startup. The function is idempotent: on a second
 * call the already registered overview pages count as real pages and are left alone.
 */
GUSU_EXPORT void registerGusuPreferenceOverviews();

QT_END_NAMESPACE
