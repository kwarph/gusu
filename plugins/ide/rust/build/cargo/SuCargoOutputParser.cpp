// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCargoOutputParser.h"

#include <QRegularExpression>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
SuBuildSeverity severityFor(const QString& kind)
{
    const QString value = kind.toLower();
    if (value == QLatin1String("error") || value == QLatin1String("fatal error"))
    {
        return SuBuildSeverity::Error;
    }
    if (value == QLatin1String("warning"))
    {
        return SuBuildSeverity::Warning;
    }
    return SuBuildSeverity::Note;
}

/// Summary lines repeat the failure already represented by the located diagnostics.
bool isSummaryMessage(const QString& message)
{
    const QString text = message.trimmed();
    static const QRegularExpression emittedCount { QStringLiteral(R"(^\d+ (?:warnings?|errors?) emitted$)"),
                                                   QRegularExpression::CaseInsensitiveOption };
    return text.startsWith(QStringLiteral("aborting due to "), Qt::CaseInsensitive) ||
           text.startsWith(QStringLiteral("could not compile "), Qt::CaseInsensitive) ||
           text.startsWith(QStringLiteral("Some errors have detailed explanations"), Qt::CaseInsensitive) ||
           text.startsWith(QStringLiteral("For more information about an error"), Qt::CaseInsensitive) ||
           text.startsWith(QStringLiteral("build failed"), Qt::CaseInsensitive) || emittedCount.match(text).hasMatch();
}
} // namespace

SuCargoOutputParser::SuCargoOutputParser(QString projectDirectory) :
    SuBuildOutputParser { std::move(projectDirectory), QStringLiteral("cargo") }
{
}

void SuCargoOutputParser::reset()
{
    mHasPending = false;
    mPendingCode.clear();
    mPendingMessage.clear();
    SuBuildOutputParser::reset();
}

QList<SuBuildDiagnostic> SuCargoOutputParser::parseLine(const QString& line, SuBuildPhase phase) const
{
    QList<SuBuildDiagnostic> diagnostics = SuBuildOutputParser::parseLine(line, phase);
    if (!diagnostics.isEmpty())
    {
        if (mHasPending)
        {
            // A generic compiler line arrived before the pending rustc header found a location.
            if (!isSummaryMessage(mPendingMessage) && mPendingSeverity != SuBuildSeverity::Note)
            {
                SuBuildDiagnostic diagnostic;
                diagnostic.message = mPendingMessage;
                diagnostic.code = mPendingCode;
                diagnostic.severity = mPendingSeverity;
                diagnostic.source = sourceFor(phase);
                diagnostic.category = QString::fromLatin1(phase == SuBuildPhase::Configuring ? "configure" : "compile");
                diagnostics.prepend(diagnostic);
            }
            mHasPending = false;
        }
        return diagnostics;
    }

    const QString text = withoutAnsi(line);

    static const QRegularExpression locationPattern { QStringLiteral(R"(^\s*-->\s*(.+):(\d+):(\d+)\s*$)"),
                                                      QRegularExpression::NoPatternOption };
    static const QRegularExpression locationWithoutColumnPattern { QStringLiteral(R"(^\s*-->\s*(.+):(\d+)\s*$)"),
                                                                   QRegularExpression::NoPatternOption };
    static const QRegularExpression headerPattern {
        QStringLiteral(R"(^\s*(error|warning|note|help)(?:\[([A-Za-z0-9_]+)\])?:\s*(.*)$)"),
        QRegularExpression::CaseInsensitiveOption
    };

    QRegularExpressionMatch location = locationPattern.match(text);
    if (!location.hasMatch())
    {
        const QRegularExpressionMatch withoutColumn = locationWithoutColumnPattern.match(text);
        if (withoutColumn.hasMatch())
        {
            location = withoutColumn;
        }
    }
    if (location.hasMatch())
    {
        if (!mHasPending)
        {
            return diagnostics;
        }

        SuBuildDiagnostic diagnostic;
        diagnostic.path = absolutePath(location.captured(1).trimmed());
        diagnostic.line = location.captured(2).toInt();
        diagnostic.column = location.captured(3).toInt();
        diagnostic.message = mPendingMessage;
        diagnostic.code = mPendingCode;
        diagnostic.severity = mPendingSeverity;
        diagnostic.source = sourceFor(phase);
        diagnostic.category = QString::fromLatin1(phase == SuBuildPhase::Configuring ? "configure" : "compile");
        mHasPending = false;
        if (!diagnostic.path.isEmpty() && !diagnostic.message.isEmpty())
        {
            diagnostics.append(diagnostic);
        }
        return diagnostics;
    }

    const QRegularExpressionMatch header = headerPattern.match(text);
    if (header.hasMatch())
    {
        if (mHasPending)
        {
            if (!isSummaryMessage(mPendingMessage) && mPendingSeverity != SuBuildSeverity::Note)
            {
                SuBuildDiagnostic diagnostic;
                diagnostic.message = mPendingMessage;
                diagnostic.code = mPendingCode;
                diagnostic.severity = mPendingSeverity;
                diagnostic.source = sourceFor(phase);
                diagnostic.category = QString::fromLatin1(phase == SuBuildPhase::Configuring ? "configure" : "compile");
                diagnostics.append(diagnostic);
            }
            mHasPending = false;
        }

        const QString message = header.captured(3).trimmed();
        if (!message.isEmpty())
        {
            mPendingSeverity = severityFor(header.captured(1));
            mPendingCode = header.captured(2);
            mPendingMessage = message;
            mHasPending = true;
        }
        return diagnostics;
    }

    if (mHasPending)
    {
        // The line after a rustc header was not its location line. Keep the diagnostic when it
        // is a real project-level error (for example a linker failure), not an informational
        // or summary line.
        if (mPendingSeverity != SuBuildSeverity::Note && !isSummaryMessage(mPendingMessage))
        {
            SuBuildDiagnostic diagnostic;
            diagnostic.message = mPendingMessage;
            diagnostic.code = mPendingCode;
            diagnostic.severity = mPendingSeverity;
            diagnostic.source = sourceFor(phase);
            diagnostic.category = QString::fromLatin1(phase == SuBuildPhase::Configuring ? "configure" : "compile");
            diagnostics.append(diagnostic);
        }
        mHasPending = false;
    }

    return diagnostics;
}

QT_END_NAMESPACE
