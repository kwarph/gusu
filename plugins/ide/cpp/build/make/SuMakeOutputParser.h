// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildOutputParser.h"

QT_BEGIN_NAMESPACE

/**
 * @class SuMakeOutputParser
 * @brief Compiler parsing plus GNU make's own `***` error lines.
 *
 * @details Make reports errors in shapes the generic GCC/Clang grammar does not match, for
 * example `Makefile:4: *** missing separator.` and `make: *** [Makefile:4: all] Error 1`.
 * Those become Problems entries with source `make`; the base parser still handles compiler
 * diagnostics so a Makefile that invokes gcc keeps its normal warnings and errors.
 */
class SuMakeOutputParser : public SuBuildOutputParser
{
public:
    explicit SuMakeOutputParser(QString projectDirectory);

protected:
    QList<SuBuildDiagnostic> parseLine(const QString& line, SuBuildPhase phase) const override;
};

QT_END_NAMESPACE
