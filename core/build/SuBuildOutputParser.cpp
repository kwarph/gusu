// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildOutputParser.h"

#include <QDir>
#include <QRegularExpression>

#include <utility>

QT_BEGIN_NAMESPACE

SuBuildOutputParser::SuBuildOutputParser(QString projectDirectory, QString sourceId) :
    mProjectDirectory { std::move(projectDirectory) }, mSourceId { std::move(sourceId) }
{
}

QString SuBuildOutputParser::withoutAnsi(const QString& text)
{
    static const QRegularExpression escape { QStringLiteral("\\x1b\\[[0-9;]*[A-Za-z]") };
    return QString { text }.remove(escape);
}

QString SuBuildOutputParser::sourceFor(SuBuildPhase phase) const
{
    if (phase != SuBuildPhase::Configuring)
    {
        // Compiler/linker output keeps its own source; only configure-phase messages are the
        // build system's own.
        return QStringLiteral("compiler");
    }
    return mSourceId.isEmpty() ? QStringLiteral("cmake") : mSourceId;
}

QString SuBuildOutputParser::absolutePath(const QString& path) const
{
    if (QDir::isRelativePath(path) && !mProjectDirectory.isEmpty())
    {
        return QDir { mProjectDirectory }.absoluteFilePath(path);
    }
    return path;
}

void SuBuildOutputParser::reset()
{
    mStdout.clear();
    mStderr.clear();
}

QList<SuBuildDiagnostic> SuBuildOutputParser::consume(SuBuildStream stream, SuBuildPhase phase, const QByteArray& data)
{
    QByteArray& buffer = stream == SuBuildStream::Stdout ? mStdout : mStderr;
    buffer.append(data);

    QList<SuBuildDiagnostic> diagnostics;
    int lineStart = 0;
    for (;;)
    {
        const int newline = buffer.indexOf('\n', lineStart);
        if (newline < 0)
        {
            break;
        }

        QByteArray line = buffer.mid(lineStart, newline - lineStart);
        if (line.endsWith('\r'))
        {
            line.chop(1);
        }

        diagnostics.append(parseLine(QString::fromUtf8(line), phase));
        lineStart = newline + 1;
    }

    if (lineStart > 0)
    {
        buffer.remove(0, lineStart);
    }

    return diagnostics;
}

QList<SuBuildDiagnostic> SuBuildOutputParser::parseLine(const QString& line, SuBuildPhase phase) const
{
    static const QRegularExpression diagnosticPattern {
        QStringLiteral(R"(^\s*(.+?):(\d+)(?::(\d+))?:\s*(error|warning|note|fatal error):\s*(.*)$)"),
        QRegularExpression::CaseInsensitiveOption
    };

    QList<SuBuildDiagnostic> diagnostics;
    const QRegularExpressionMatch match = diagnosticPattern.match(withoutAnsi(line));
    if (!match.hasMatch())
    {
        return diagnostics;
    }

    SuBuildDiagnostic diagnostic;
    diagnostic.path = absolutePath(match.captured(1).trimmed());
    diagnostic.line = match.captured(2).toInt();
    diagnostic.column = match.captured(3).toInt();
    diagnostic.message = match.captured(5).trimmed();
    diagnostic.source = sourceFor(phase);
    diagnostic.category = QString::fromLatin1(phase == SuBuildPhase::Configuring ? "configure" : "compile");

    const QString severity = match.captured(4).toLower();
    if (severity == QLatin1String("error") || severity == QLatin1String("fatal error"))
    {
        diagnostic.severity = SuBuildSeverity::Error;
    }
    else if (severity == QLatin1String("warning"))
    {
        diagnostic.severity = SuBuildSeverity::Warning;
    }
    else
    {
        diagnostic.severity = SuBuildSeverity::Note;
    }

    if (!diagnostic.path.isEmpty() && !diagnostic.message.isEmpty())
    {
        diagnostics.append(diagnostic);
    }

    return diagnostics;
}

QT_END_NAMESPACE
