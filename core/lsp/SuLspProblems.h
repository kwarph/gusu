// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuLanguageTypes.h"
#include "SuProblems.h"

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuLspProblems
 * @brief Translates one language-server diagnostic into a Problems record.
 *
 * @details This is a pure conversion, not a store or a connector: the caller supplies the
 * owner id, the display source and the project name, then decides where the record goes.
 * Positions are converted from the protocol's zero-based coordinates to SuProblem's
 * one-based lines and columns.
 */
class GUSU_EXPORT SuLspProblems
{
public:
    static SuProblem fromDiagnostic(const QString& path,
                                    const SuDiagnostic& diagnostic,
                                    const QString& ownerId,
                                    const QString& source,
                                    const QString& projectName = {});
};

QT_END_NAMESPACE
