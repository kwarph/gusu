// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProblems.h"

QT_BEGIN_NAMESPACE

struct SuBuildDiagnostic;

/**
 * @struct SuBuildProblems
 * @brief Maps build diagnostics into the Problems store's records.
 *
 * @details The build service provider owns the wiring (which build state clears which
 * problems); this translation is kept separate so it can be tested without a build process and
 * used by any build consumer that pushes diagnostics into the store.
 */
struct GUSU_EXPORT SuBuildProblems
{
    /// The record for one adapter diagnostic, owned by @c build/<project>/<buildId>.
    static SuProblem fromDiagnostic(const SuBuildDiagnostic& diagnostic);
};

QT_END_NAMESPACE
