// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuColorScheme.h"
#include "SuVcsTypes.h"

#include <QColor>

QT_BEGIN_NAMESPACE

/**
 * @struct SuVcsStatusColors
 * @brief The shared accent color of a VCS summary state.
 *
 * @details Editor tab labels and Changes file rows use one color per state, so a file reads the
 * same in both surfaces. The values are a single light/dark compromise rather than a palette
 * pair: they stay readable on the light and dark tab/tree backgrounds, so a theme switch does
 * not have to recolour them. They remain an accent only; the `[M]`/`[!]`/`[U]` badge, the
 * status letter and the tooltip are the non-color signals.
 */
struct SuVcsStatusColors
{
    /**
     * @brief The accent for @p status.
     * @return A valid color for a changed state, or an invalid color for Untouched.
     * @details Header-only because the constant is policy shared by the project tree, the
     *          editor tab and the Changes rows; it owns no state and adds no link target.
     */
    static QColor accent(SuVcsSummaryStatus status)
    {
        // One set for both palettes: each value keeps roughly a 3.3:1 contrast against the
        // light tab (near white) and the dark tab (#31363b), so the accent is visible
        // without a per-theme pair.
        switch (status)
        {
        case SuVcsSummaryStatus::New:
            return SuColorScheme::color(SuColorRole::VcsNew);
        case SuVcsSummaryStatus::Modified:
            return SuColorScheme::color(SuColorRole::VcsModified);
        case SuVcsSummaryStatus::Renamed:
            return SuColorScheme::color(SuColorRole::VcsRenamed);
        case SuVcsSummaryStatus::Deleted:
            return SuColorScheme::color(SuColorRole::VcsDeleted);
        case SuVcsSummaryStatus::Conflicted:
            return SuColorScheme::color(SuColorRole::VcsConflicted);
        case SuVcsSummaryStatus::Untouched:
            break;
        }
        return {};
    }
};

QT_END_NAMESPACE
