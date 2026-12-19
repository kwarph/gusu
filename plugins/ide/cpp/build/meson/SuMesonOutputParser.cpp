// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMesonOutputParser.h"

#include <QRegularExpression>

#include <utility>

QT_BEGIN_NAMESPACE

SuMesonOutputParser::SuMesonOutputParser(QString projectDirectory) :
    SuBuildOutputParser { std::move(projectDirectory), QStringLiteral("meson") }
{
}

QList<SuBuildDiagnostic> SuMesonOutputParser::parseLine(const QString& line, SuBuildPhase phase) const
{
    QList<SuBuildDiagnostic> diagnostics = SuBuildOutputParser::parseLine(line, phase);
    if (!diagnostics.isEmpty())
    {
        return diagnostics;
    }

    // A Meson configure failure that is not tied to a build-file line:
    //   ERROR: Could not find dependency "foo"
    //   WARNING: Project specifies a minimum meson_version ...
    // Deprecation notices are warnings for the Problems view.
    static const QRegularExpression messagePattern { QStringLiteral(R"(^\s*(ERROR|WARNING|DEPRECATION):\s*(.+)$)"),
                                                     QRegularExpression::CaseInsensitiveOption };
    const QRegularExpressionMatch match = messagePattern.match(withoutAnsi(line));
    if (!match.hasMatch())
    {
        return diagnostics;
    }

    SuBuildDiagnostic diagnostic;
    diagnostic.message = match.captured(2).trimmed();
    if (diagnostic.message.isEmpty())
    {
        return diagnostics;
    }

    const QString kind = match.captured(1).toLower();
    diagnostic.severity = kind == QLatin1String("error") ? SuBuildSeverity::Error : SuBuildSeverity::Warning;
    diagnostic.source = QStringLiteral("meson");
    diagnostic.category = QString::fromLatin1(phase == SuBuildPhase::Configuring ? "configure" : "build");
    diagnostics.append(diagnostic);
    return diagnostics;
}

QT_END_NAMESPACE
