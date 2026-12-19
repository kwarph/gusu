// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuCmakeTestRegistry
 * @brief Reads the CTest registrations CMake generated under a build directory.
 *
 * @details CMake writes one `CTestTestfile.cmake` per directory. The generated `add_test`
 * entries contain the test name and the absolute command path, including the configuration
 * directory of a multi-config generator. The build system adapter hands this map to the build
 * service, which marks matching artifacts as tests. This is intentionally CTest metadata, not
 * a `tests/` path or `_test` name heuristic.
 *
 * Only a bare command counts: `add_test(NAME app_test COMMAND app_test)` marks `app_test`,
 * while `add_test(NAME app_help COMMAND app --help)` does not mark the application binary.
 * An application exercised through arguments therefore stays in the default application list,
 * and wrapper/launcher tests (the command is the wrapper) still match nothing.
 */
class SuCmakeTestRegistry
{
public:
    /// Maps canonical executable paths to the CTest names that use them.
    static QHash<QString, QStringList> testExecutables(const QString& buildDirectory);
};

QT_END_NAMESPACE
