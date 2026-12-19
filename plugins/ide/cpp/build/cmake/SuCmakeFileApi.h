// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildTypes.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuCmakeFileApi
 * @brief Reads the target and artifact metadata CMake's File API writes after configure.
 *
 * @details The adapter writes a codemodel-v2 query before configure. The reply is
 * `<build>/.cmake/api/v1/reply/codemodel-v2-*.json`; each configuration lists target JSON
 * files whose `artifacts` members are the files CMake knows it produced. This is the
 * authoritative source for target kind and for multi-config artifact paths. An absent or
 * malformed reply is not an error: the build service falls back to its filesystem scanner.
 */
class SuCmakeFileApi
{
public:
    /// Writes the codemodel query if it is missing or different. The build directory is created.
    static bool writeQuery(const QString& buildDirectory, QString* error = nullptr);

    /// Reads existing artifact files for @p request's configuration from the File API reply.
    static QList<SuBuildArtifact> artifacts(const SuBuildRequest& request);
};

QT_END_NAMESPACE
