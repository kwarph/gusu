// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildTypes.h"

#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuMesonIntrospect
 * @brief Reads the JSON introspection files a configured Meson build directory keeps.
 *
 * @details Meson writes `meson-info/intro-*.json` on every setup/reconfigure. These files are
 * the Meson equivalent of CMake's File API and CTest registry: targets and their output paths,
 * registered tests, and the host compilers Meson selected. The adapter reads them while the
 * build service is preparing a build or refreshing artifacts, so no `meson introspect` process
 * is started from a metadata request.
 */
class SuMesonIntrospect
{
public:
    /// Existing executable/shared-library targets from intro-targets.json.
    static QList<SuBuildArtifact> artifacts(const SuBuildRequest& request);

    /// Canonical test executable path -> registered Meson test names, from intro-tests.json.
    static QHash<QString, QStringList> testExecutables(const QString& buildDirectory);

    /// Targets declared by intro-targets.json (empty before the first configure).
    static QList<SuBuildTarget> targets(const SuBuildRequest& request);

    /// Host compiler commands Meson used, keyed by language ("c", "cpp"), from
    /// intro-compilers.json. The value is the first element of the compiler `exelist`, which may
    /// be a bare command name when Meson found the compiler on PATH.
    static QMap<QString, QString> hostCompilers(const QString& buildDirectory);
};

QT_END_NAMESPACE
