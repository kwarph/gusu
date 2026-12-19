// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuIconNames.h"
#include "SuColorScheme.h"
#include "SuProblems.h"

#include <QColor>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuProblemVisuals
 * @brief The theme-independent severity colors and codicons used by every Problems surface.
 *
 * @details The editor squiggles, the editor gutter icons and the Problems panel all share this
 * table. The values deliberately do not follow the light/dark palette: a warning stays the same
 * golden amber and an error the same red in both themes. The colors balance contrast on a white
 * and on a near-black surface; the glyph names are part of the codicon bundle.
 */
struct SuProblemVisuals
{
    /// The fixed severity color.
    static QColor color(SuProblemSeverity severity)
    {
        return SuColorScheme::color(roleFor(severity));
    }

    static SuColorRole roleFor(SuProblemSeverity severity)
    {
        switch (severity)
        {
        case SuProblemSeverity::Error:
            return SuColorRole::ProblemError;
        case SuProblemSeverity::Warning:
            return SuColorRole::ProblemWarning;
        case SuProblemSeverity::Info:
            return SuColorRole::ProblemInfo;
        case SuProblemSeverity::Note:
            return SuColorRole::ProblemNote;
        }
        return SuColorRole::ProblemNote;
    }

    /// The codicon file stem for @p severity.
    static QString iconName(SuProblemSeverity severity)
    {
        switch (severity)
        {
        case SuProblemSeverity::Error:
            return SuIconNames::SeverityError;
        case SuProblemSeverity::Warning:
            return SuIconNames::SeverityWarning;
        case SuProblemSeverity::Info:
            return SuIconNames::SeverityInfo;
        case SuProblemSeverity::Note:
            return SuIconNames::SeverityNote;
        }
        return SuIconNames::SeverityNote;
    }
};

QT_END_NAMESPACE
