// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuCargoTestRegistry
 * @brief Reads the test units Cargo recorded in its fingerprint metadata.
 *
 * @details Cargo does not generate a CTest-like test file. It does write one fingerprint
 * directory per compiled unit, and a test unit is named `test-<kind>-<target>` inside it
 * (for example `test-lib-demo`, `test-bin-demo`, `test-integration-test-demo`). The
 * fingerprint belongs to the same unit hash as the executable Cargo produced:
 *
 * - older layout: `<target-dir>/<profile>/.fingerprint/<pkg>-<hash>/test-<kind>-<target>`
 *   with the executable in `<target-dir>/<profile>/deps/<target>-<hash>`;
 * - current layout: `<target-dir>/<profile>/build/<pkg>/<hash>/fingerprint/test-<kind>-<target>`
 *   with the executable in `<target-dir>/<profile>/build/<pkg>/<hash>/out/<target>-<hash>`.
 *
 * The registry maps the executable path to the Cargo target name so the build service marks
 * it as a test. This is Cargo's own registry, not a `tests/` path or `_test` name heuristic;
 * an executable that Cargo did not fingerprint as a test stays a normal Run target.
 *
 * @note Cargo keeps this metadata private. The parser only relies on the documented file
 *       names and the hash suffix; when the layout is unknown the entry is skipped rather
 *       than guessed.
 */
class SuCargoTestRegistry
{
public:
    /// Maps canonical executable paths to the Cargo target names that produced them.
    static QHash<QString, QStringList> testExecutables(const QString& buildDirectory);
};

QT_END_NAMESPACE
