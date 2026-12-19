// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMakeOutputParser.h"

#include <QRegularExpression>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

SuBuildDiagnostic
diagnosticFor(const QString& path, int line, SuBuildSeverity severity, const QString& message, SuBuildPhase phase)
{
    SuBuildDiagnostic diagnostic;
    diagnostic.path = path;
    diagnostic.line = line;
    diagnostic.message = message;
    diagnostic.severity = severity;
    diagnostic.source = QStringLiteral("make");
    diagnostic.category = QString::fromLatin1(phase == SuBuildPhase::Configuring ? "configure" : "build");
    return diagnostic;
}

} // namespace

SuMakeOutputParser::SuMakeOutputParser(QString projectDirectory) :
    SuBuildOutputParser { std::move(projectDirectory), QStringLiteral("make") }
{
}

QList<SuBuildDiagnostic> SuMakeOutputParser::parseLine(const QString& line, SuBuildPhase phase) const
{
    QList<SuBuildDiagnostic> diagnostics = SuBuildOutputParser::parseLine(line, phase);
    if (!diagnostics.isEmpty())
    {
        // Make's Configure is only the Bear-wrapped build (or empty), so a file/line diagnostic
        // always comes from a compiler, even though the phase is Configuring.
        for (SuBuildDiagnostic& diagnostic : diagnostics)
        {
            diagnostic.source = QStringLiteral("compiler");
        }
        return diagnostics;
    }

    const QString text = withoutAnsi(line);

    // Makefile:4: *** missing separator.  Stop.
    static const QRegularExpression fileError { QStringLiteral(R"(^\s*(.+?):(\d+):\s*\*\*\*\s*(.+)$)") };
    QRegularExpressionMatch match = fileError.match(text);
    if (match.hasMatch())
    {
        diagnostics.append(diagnosticFor(absolutePath(match.captured(1).trimmed()), match.captured(2).toInt(),
                                         SuBuildSeverity::Error, match.captured(3).trimmed(), phase));
        return diagnostics;
    }

    // make: *** [Makefile:4: all] Error 1
    // make[1]: *** [Makefile:4: all] Error 2
    static const QRegularExpression recipeError { QStringLiteral(
        R"(^\s*make(?:\[\d+\])?:\s*\*\*\*\s*\[(.+?):(\d+):\s*([^\]]*)\]\s*(.*)$)") };
    match = recipeError.match(text);
    if (match.hasMatch())
    {
        const QString target = match.captured(3).trimmed();
        const QString detail = match.captured(4).trimmed();
        QString message = target;
        if (!detail.isEmpty())
        {
            message = message.isEmpty() ? detail : QStringLiteral("%1: %2").arg(target, detail);
        }
        diagnostics.append(diagnosticFor(absolutePath(match.captured(1).trimmed()), match.captured(2).toInt(),
                                         SuBuildSeverity::Error, message, phase));
        return diagnostics;
    }

    // make: *** No rule to make target 'x', needed by 'y'.  Stop.
    static const QRegularExpression makeError { QStringLiteral(R"(^\s*make(?:\[\d+\])?:\s*\*\*\*\s*(.+)$)") };
    match = makeError.match(text);
    if (match.hasMatch())
    {
        diagnostics.append(diagnosticFor({}, 0, SuBuildSeverity::Error, match.captured(1).trimmed(), phase));
        return diagnostics;
    }

    // Makefile: *** missing separator.  Stop. (no line number)
    static const QRegularExpression fileErrorWithoutLine { QStringLiteral(R"(^\s*(.+?):\s*\*\*\*\s*(.+)$)") };
    match = fileErrorWithoutLine.match(text);
    if (match.hasMatch())
    {
        diagnostics.append(diagnosticFor(absolutePath(match.captured(1).trimmed()), 0, SuBuildSeverity::Error,
                                         match.captured(2).trimmed(), phase));
        return diagnostics;
    }

    return diagnostics;
}

QT_END_NAMESPACE
