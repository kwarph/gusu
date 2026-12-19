// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Build diagnostics into Problems records: identity, field mapping, severity and the store's
// build-owned cleanup.

#include "SuBuildProblems.h"
#include "SuBuildTypes.h"
#include "SuProblemManager.h"

#include <QCoreApplication>
#include <QTextStream>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

SuBuildDiagnostic makeDiagnostic(SuBuildSeverity severity)
{
    SuBuildDiagnostic diagnostic;
    diagnostic.projectName = QStringLiteral("p");
    diagnostic.buildId = QStringLiteral("b1");
    diagnostic.path = QStringLiteral("/tmp/a.cpp");
    diagnostic.line = 4;
    diagnostic.column = 2;
    diagnostic.endLine = 4;
    diagnostic.endColumn = 9;
    diagnostic.severity = severity;
    diagnostic.message = QStringLiteral("careful");
    diagnostic.code = QStringLiteral("W1");
    diagnostic.source = QStringLiteral("compiler");
    diagnostic.category = QStringLiteral("compile");
    return diagnostic;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    const SuProblem warning = SuBuildProblems::fromDiagnostic(makeDiagnostic(SuBuildSeverity::Warning));
    check(warning.ownerId == QStringLiteral("build/p/b1"), QStringLiteral("the owner is build/<project>/<buildId>"));
    check(warning.projectName == QStringLiteral("p") && warning.path == QStringLiteral("/tmp/a.cpp"),
          QStringLiteral("project and path are copied"));
    check(warning.line == 4 && warning.column == 2 && warning.endLine == 4 && warning.endColumn == 9,
          QStringLiteral("the source range is copied"));
    check(warning.message == QStringLiteral("careful") && warning.code == QStringLiteral("W1"),
          QStringLiteral("message and code are copied"));
    check(warning.source == QStringLiteral("compiler") && warning.category == QStringLiteral("compile"),
          QStringLiteral("source and category are copied"));
    check(warning.severity == SuProblemSeverity::Warning, QStringLiteral("Warning maps to Warning"));

    check(SuBuildProblems::fromDiagnostic(makeDiagnostic(SuBuildSeverity::Error)).severity == SuProblemSeverity::Error,
          QStringLiteral("Error maps to Error"));
    check(SuBuildProblems::fromDiagnostic(makeDiagnostic(SuBuildSeverity::Info)).severity == SuProblemSeverity::Info,
          QStringLiteral("Info maps to Info"));
    check(SuBuildProblems::fromDiagnostic(makeDiagnostic(SuBuildSeverity::Note)).severity == SuProblemSeverity::Note,
          QStringLiteral("Note maps to Note"));

    SuBuildDiagnostic errorDiagnostic = makeDiagnostic(SuBuildSeverity::Error);
    errorDiagnostic.code = QStringLiteral("E1");
    const SuProblem error = SuBuildProblems::fromDiagnostic(errorDiagnostic);
    SuBuildDiagnostic noteDiagnostic = makeDiagnostic(SuBuildSeverity::Note);
    noteDiagnostic.code = QStringLiteral("N1");
    const SuProblem note = SuBuildProblems::fromDiagnostic(noteDiagnostic);

    SuProblemManager manager;
    manager.addProblems(warning.ownerId, { warning });
    manager.addProblems(error.ownerId, { error });
    check(manager.problemCount() == 2, QStringLiteral("two diagnostics from one build are stored"));

    manager.removeBuildProblems(QStringLiteral("p"));
    check(manager.problemCount() == 0, QStringLiteral("a new build clears the previous build's records"));

    manager.addProblems(note.ownerId, { note });
    manager.addProblems(QStringLiteral("clangd/document"), { warning });
    manager.removeBuildProblems(QStringLiteral("p"));
    check(manager.problemCount() == 1, QStringLiteral("cleanup keeps records owned by other producers"));

    return failures == 0 ? 0 : 1;
}
