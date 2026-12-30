// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuInterpreterEntry.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuPythonInterpreterScanner
 * @brief Finds Python interpreters using the PyCharm environment model.
 *
 * @details The scanner discovers system interpreters, project environments (`.venv`, `venv`,
 * `env`), conda environments and the project environments of pipenv/Poetry/uv/hatch. It only
 * discovers and probes: creating/deleting environments and package management belong to a later
 * phase. The probe runs `python -c` once to get the version, sys.prefix and sys.base_prefix, so
 * the result does not depend on the localized `--version` output.
 */
struct SuPythonInterpreterScanner
{
    /// All valid interpreters, deduplicated by executable path.
    static QList<SuInterpreterEntry> scan(const QString& projectDirectory = {});

    /// Probes one executable. An empty @p kindHint derives System/Virtualenv from the prefixes.
    static SuInterpreterEntry
    probe(const QString& executable, const QString& kindHint = {}, const QString& source = QStringLiteral("auto"));

    /// Project environments only: .venv/venv/env and pipenv/Poetry/uv/hatch environments.
    static QList<SuInterpreterEntry> projectEnvironments(const QString& projectDirectory);

    /// The project's environment interpreter when one exists, otherwise the configured default
    /// or the first system interpreter found.
    static SuInterpreterEntry defaultInterpreter(const QString& projectDirectory = {});

    /// True when @p interpreter can import debugpy.
    static bool hasDebugpy(const SuInterpreterEntry& interpreter);
};

QT_END_NAMESPACE
