// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildDescriptors.h"
#include "SuGlobal.h"

#include <QList>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/// One executable a tool spec discovered.
struct SuToolCandidate
{
    QString id;      ///< "cmake", "cargo", "cc", ...
    QString name;    ///< Executable file name.
    QString path;    ///< Absolute path.
    QString version; ///< First line of --version, when probed.
    QString source;  ///< "environment", "PATH", "common path", "manual".
};

/**
 * @struct SuToolDiscovery
 * @brief Finds executables from a plugin-declared SuBuildToolSpec.
 *
 * @details Discovery never hard-codes tool names. The build-system and toolchain plugins
 * declare the names, environment variable and version argument; this helper only searches.
 * An empty explicit setting falls back to discovery, and an empty result becomes a clear
 * "tool not found" error in the build service.
 */
struct GUSU_EXPORT SuToolDiscovery
{
    /// The first executable named in @p spec on PATH, or empty.
    static QString findOnPath(const SuBuildToolSpec& spec);

    /// Every candidate for @p spec, deduplicated by absolute path.
    static QList<SuToolCandidate> discover(const SuBuildToolSpec& spec);

    /// Probes @p path with the spec's version argument; returns a candidate even on failure.
    static SuToolCandidate probe(const QString& path, const SuBuildToolSpec& spec);

    /// The common install directories searched after PATH.
    static QStringList commonDirectories();
};

QT_END_NAMESPACE
