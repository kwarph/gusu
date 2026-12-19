// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildTypes.h"

#include <QByteArray>
#include <QList>

QT_BEGIN_NAMESPACE

/**
 * @class SuBuildDiagnosticParser
 * @brief Turns raw build output chunks into structured diagnostics.
 *
 * @details A build-system adapter creates a parser because the adapter owns the toolchain
 * knowledge: GNU-style compiler, MSVC and linker output do not share one format. The parser is
 * stateful (incomplete lines, ANSI cleanup) and is owned by the build engine (`SuBuildServiceImpl`) for one build job.
 * Implementations must be deletable through this interface (virtual destructor); they run on
 * the GUI thread.
 */
class SuBuildDiagnosticParser
{
public:
    virtual ~SuBuildDiagnosticParser() = default;

    /// Drops buffered partial lines; called when a new command starts.
    virtual void reset() = 0;

    /// Consumes one chunk and returns the diagnostics completed by it.
    virtual QList<SuBuildDiagnostic> consume(SuBuildStream stream, SuBuildPhase phase, const QByteArray& data) = 0;
};

QT_END_NAMESPACE
