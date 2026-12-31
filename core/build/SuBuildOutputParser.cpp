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
    mStdoutDecoder.reset();
    mStderrDecoder.reset();
}

QList<SuBuildDiagnostic> SuBuildOutputParser::consume(SuBuildStream stream, SuBuildPhase phase, const QByteArray& data)
{
    QString& buffer = stream == SuBuildStream::Stdout ? mStdout : mStderr;
    SuTextStreamDecoder& decoder = stream == SuBuildStream::Stdout ? mStdoutDecoder : mStderrDecoder;
    buffer.append(decoder.decode(data));

    QList<SuBuildDiagnostic> diagnostics;
    int lineStart = 0;
    for (;;)
    {
        const int newline = buffer.indexOf(QLatin1Char('\n'), lineStart);
        if (newline < 0)
        {
            break;
        }

        QString line = buffer.mid(lineStart, newline - lineStart);
        if (line.endsWith(QLatin1Char('\r')))
        {
            line.chop(1);
        }

        diagnostics.append(parseLine(line, phase));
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
    static const QRegularExpression msvcDiagnosticPattern {
        QStringLiteral(
            R"(^\s*(?:\d+>\s*)?(.+?)\((\d+)(?:,(\d+))?\)\s*:\s*(fatal error|error|warning|note)\s*([A-Za-z]+\d+)?\s*:\s*(.*)$)"),
        QRegularExpression::CaseInsensitiveOption
    };
    static const QRegularExpression msvcLinkerPattern {
        QStringLiteral(R"(^\s*(?:\d+>\s*)?(.+?)\s*:\s*(fatal error|error|warning)\s+([A-Za-z]+\d+)\s*:\s*(.*)$)"),
        QRegularExpression::CaseInsensitiveOption
    };

    const auto severityFor = [](const QString& kind) -> SuBuildSeverity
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
    };

    const auto makeDiagnostic = [&](const QString& path, int lineNumber, int column, const QString& kind,
                                    const QString& code, const QString& message)
    {
        SuBuildDiagnostic diagnostic;
        diagnostic.path = absolutePath(path.trimmed());
        diagnostic.line = lineNumber;
        diagnostic.column = column;
        diagnostic.code = code;
        diagnostic.message = message.trimmed();
        diagnostic.source = sourceFor(phase);
        diagnostic.category = QString::fromLatin1(phase == SuBuildPhase::Configuring ? "configure" : "compile");
        diagnostic.severity = severityFor(kind);
        return diagnostic;
    };

    QList<SuBuildDiagnostic> diagnostics;
    const QString text = withoutAnsi(line);

    // GCC/Clang: path:line[:column]: error|warning|note|fatal error: message
    QRegularExpressionMatch match = diagnosticPattern.match(text);
    if (match.hasMatch())
    {
        const SuBuildDiagnostic diagnostic = makeDiagnostic(match.captured(1), match.captured(2).toInt(),
                                                            match.captured(3).toInt(), match.captured(4), {},
                                                            match.captured(5));
        if (!diagnostic.path.isEmpty() && !diagnostic.message.isEmpty())
        {
            diagnostics.append(diagnostic);
        }
        return diagnostics;
    }

    // MSVC with MSBuild's optional `1>` prefix: path(line[,column]): error C2065: message
    match = msvcDiagnosticPattern.match(text);
    if (match.hasMatch())
    {
        const SuBuildDiagnostic diagnostic = makeDiagnostic(match.captured(1), match.captured(2).toInt(),
                                                            match.captured(3).toInt(), match.captured(4),
                                                            match.captured(5), match.captured(6));
        if (!diagnostic.path.isEmpty() && !diagnostic.message.isEmpty())
        {
            diagnostics.append(diagnostic);
        }
        return diagnostics;
    }

    // MSVC linker/tool diagnostics without a source line: foo.obj : error LNK2019: message
    match = msvcLinkerPattern.match(text);
    if (match.hasMatch())
    {
        const SuBuildDiagnostic diagnostic = makeDiagnostic(match.captured(1), 0, 0, match.captured(2),
                                                            match.captured(3), match.captured(4));
        if (!diagnostic.path.isEmpty() && !diagnostic.message.isEmpty())
        {
            diagnostics.append(diagnostic);
        }
        return diagnostics;
    }

    return diagnostics;
}

QT_END_NAMESPACE
