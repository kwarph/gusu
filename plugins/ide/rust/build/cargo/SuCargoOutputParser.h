// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildOutputParser.h"

QT_BEGIN_NAMESPACE

/**
 * @class SuCargoOutputParser
 * @brief Cargo output plus rustc's multi-line diagnostic format.
 *
 * @details rustc prints a header (`error[E0308]: mismatched types`, `warning: unused
 * variable: ...`) and the source location on a following `--> path:line:column` line. The
 * generic parser cannot correlate the two, so this parser holds the header until the location
 * arrives and emits one diagnostic there. A header without a location, such as a linker error,
 * becomes a project-level diagnostic unless it is one of rustc/Cargo's summary lines
 * (`aborting due to ...`, `could not compile ...`).
 */
class SuCargoOutputParser : public SuBuildOutputParser
{
public:
    explicit SuCargoOutputParser(QString projectDirectory);

    void reset() override;

protected:
    QList<SuBuildDiagnostic> parseLine(const QString& line, SuBuildPhase phase) const override;

private:
    mutable bool mHasPending { false };
    mutable SuBuildSeverity mPendingSeverity { SuBuildSeverity::Error };
    mutable QString mPendingCode;
    mutable QString mPendingMessage;
};

QT_END_NAMESPACE
