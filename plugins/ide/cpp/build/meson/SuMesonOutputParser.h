// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildOutputParser.h"

QT_BEGIN_NAMESPACE

/**
 * @class SuMesonOutputParser
 * @brief Compiler parsing plus Meson's own `meson.build:line:col: ERROR: ...` messages.
 *
 * @details The generic parser already understands the file/line/severity shape Meson uses for
 * errors inside a build file. This parser labels those diagnostics `meson` (instead of the
 * generic configure-phase `cmake`) and also accepts Meson's pathless `ERROR:` / `WARNING:`
 * configure failures, which would otherwise only exist in the console.
 */
class SuMesonOutputParser : public SuBuildOutputParser
{
public:
    explicit SuMesonOutputParser(QString projectDirectory);

protected:
    QList<SuBuildDiagnostic> parseLine(const QString& line, SuBuildPhase phase) const override;
};

QT_END_NAMESPACE
