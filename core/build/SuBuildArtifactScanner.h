// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuBuildTypes.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuBuildArtifactScanner
 * @brief Filesystem fallback for executable discovery.
 *
 * @details The build service prefers the build-system adapter's artifact list (CMake File API)
 * and calls this scanner only for configurations the adapter cannot describe. The scan is a
 * pure function over a request, so it can run on a worker thread without touching project
 * objects or the GUI.
 *
 * The scanner deliberately requires a native executable signature (ELF, PE or Mach-O), not
 * just the executable bit. This keeps generated CMake scripts, shell scripts and compiler
 * probes out of the list. Test marking is not this class's job: the build service applies the
 * adapter's test registry to the result.
 */
class GUSU_EXPORT SuBuildArtifactScanner
{
public:
    /**
     * @brief Scans @p request's build directory for executable files.
     * @param error Receives a warning when the scan hit its entry limit. A partial list is
     *              still returned.
     */
    static QList<SuBuildArtifact> scan(const SuBuildRequest& request, QString* error = nullptr);

    /// True when @p path is a regular file with a native executable signature.
    static bool isNativeExecutable(const QString& path);

    /// The stable Debug/Release/custom ordering used by the catalog and the view.
    static void sort(QList<SuBuildArtifact>& artifacts);
};

QT_END_NAMESPACE
