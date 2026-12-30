// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLspTypes.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuPythonRootDiscovery
 * @brief Finds the project/workspace root a Python language server should use.
 *
 * @details Starts at the edited file's directory and walks up to the nearest Python project
 * marker (or `.git`), without crossing the containing gusu project boundary.
 */
struct SuPythonRootDiscovery
{
    static SuLspRoot discover(const QString& filePath, const QList<SuLspProject>& projects);
};

QT_END_NAMESPACE
