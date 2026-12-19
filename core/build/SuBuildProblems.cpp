// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildProblems.h"

#include "SuBuildTypes.h"

#include <QDateTime>

QT_BEGIN_NAMESPACE

SuProblem SuBuildProblems::fromDiagnostic(const SuBuildDiagnostic& diagnostic)
{
    SuProblem problem;
    problem.ownerId = QStringLiteral("build/%1/%2").arg(diagnostic.projectName, diagnostic.buildId);
    problem.projectName = diagnostic.projectName;
    problem.path = diagnostic.path;
    problem.line = diagnostic.line;
    problem.column = diagnostic.column;
    problem.endLine = diagnostic.endLine;
    problem.endColumn = diagnostic.endColumn;
    problem.code = diagnostic.code;
    problem.message = diagnostic.message;
    problem.source = diagnostic.source;
    problem.category = diagnostic.category;
    problem.timestamp = QDateTime::currentDateTimeUtc();
    switch (diagnostic.severity)
    {
    case SuBuildSeverity::Info:
        problem.severity = SuProblemSeverity::Info;
        break;
    case SuBuildSeverity::Note:
        problem.severity = SuProblemSeverity::Note;
        break;
    case SuBuildSeverity::Warning:
        problem.severity = SuProblemSeverity::Warning;
        break;
    case SuBuildSeverity::Error:
        problem.severity = SuProblemSeverity::Error;
        break;
    }
    return problem;
}

QT_END_NAMESPACE
