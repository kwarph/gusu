// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuLanguageTypes.h"

#include <QList>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuReferenceFilter
 * @brief Keeps reference answers out of directories that are not project source.
 *
 * @details Find in Files already prunes a search by three rules: the fixed ignores
 * (`docs/search-design.md` §8.2), the user's exclude globs, and each open project's build
 * directories, which the dialog asks the build service for. Find References does not run that
 * engine - the language server answers with locations, and its background index happily includes
 * generated sources such as Qt's `moc_*.cpp`, which live in the build output and are not what the
 * reader means by "references".
 *
 * This filter applies the part of that policy which can be derived instead of configured: a
 * location under an open project's build directory is dropped, and the count is reported so the
 * panel can say that something was hidden rather than silently losing it. The directory set is
 * every configuration of every open project, so a repository with `build/debug` and
 * `build/release` is covered even when only one of them is active.
 *
 * A user-editable extension (generated files that live outside a build directory) would belong
 * where the Find in Files exclude list already lives; this class deliberately derives instead.
 */
class GUSU_EXPORT SuReferenceFilter
{
public:
    /**
     * @brief The build output of every opened project, every configuration.
     * @return Clean absolute directories, deduplicated and sorted, never a project root itself.
     *         Empty when no build service is available, so callers degrade to "filter nothing".
     */
    static QStringList buildOutputDirectories();

    /**
     * @brief @p locations whose path is outside every directory in @p excludedDirectories.
     * @param hidden Receives how many locations were dropped; may be null.
     * @details A path equal to a directory or below it counts as inside. Comparing the cleaned
     *          path with a `directory + '/'` prefix keeps `/tmp/build2` out of `/tmp/build`.
     */
    static QList<SuLocation> outsideDirectories(const QList<SuLocation>& locations,
                                                const QStringList& excludedDirectories,
                                                int* hidden = nullptr);

    /// Testing seam: answer buildOutputDirectories() from @p directories; empty clears it.
    static void setBuildOutputDirectoriesForTesting(const QStringList& directories);
};

QT_END_NAMESPACE
