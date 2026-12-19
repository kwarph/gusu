// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLspProblems.h"

#include <QDateTime>

QT_BEGIN_NAMESPACE

namespace
{
SuProblemSeverity severityOf(SuDiagnosticSeverity severity)
{
    switch (severity)
    {
    case SuDiagnosticSeverity::Error:
        return SuProblemSeverity::Error;
    case SuDiagnosticSeverity::Warning:
        return SuProblemSeverity::Warning;
    case SuDiagnosticSeverity::Information:
        return SuProblemSeverity::Info;
    case SuDiagnosticSeverity::Hint:
        return SuProblemSeverity::Note;
    }

    return SuProblemSeverity::Info;
}
} // namespace

SuProblem SuLspProblems::fromDiagnostic(const QString& path,
                                        const SuDiagnostic& diagnostic,
                                        const QString& ownerId,
                                        const QString& source,
                                        const QString& projectName)
{
    SuProblem problem;
    problem.ownerId = ownerId;
    problem.projectName = projectName;
    problem.path = path;
    problem.line = diagnostic.range.start.line + 1;
    problem.column = diagnostic.range.start.character + 1;

    // An empty end position on a later line means "to the start of that line"; keeping the
    // one-based convention avoids a zero column in the record.
    problem.endLine = qMax(problem.line, diagnostic.range.end.line + 1);
    problem.endColumn = diagnostic.range.end.character + 1;
    if (problem.endColumn <= 0)
    {
        problem.endColumn = 1;
    }

    problem.severity = severityOf(diagnostic.severity);
    problem.code = diagnostic.code;
    problem.message = diagnostic.message;
    problem.source = source;
    problem.category = QStringLiteral("lsp");
    problem.timestamp = QDateTime::currentDateTimeUtc();
    return problem;
}

QT_END_NAMESPACE
