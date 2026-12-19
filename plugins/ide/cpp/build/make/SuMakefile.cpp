// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMakefile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

QString stripComment(const QString& line)
{
    for (int index = 0; index < line.size(); ++index)
    {
        if (line.at(index) == QLatin1Char('\\'))
        {
            ++index;
            continue;
        }
        if (line.at(index) == QLatin1Char('#'))
        {
            return line.left(index);
        }
    }
    return line;
}

QString unquoted(const QString& token)
{
    QString value = token.trimmed();
    if (value.size() >= 2)
    {
        const QChar first = value.front();
        const QChar last = value.back();
        if ((first == QLatin1Char('"') && last == QLatin1Char('"')) ||
            (first == QLatin1Char('\'') && last == QLatin1Char('\'')))
        {
            value = value.mid(1, value.size() - 2);
        }
    }
    return value;
}

bool isSpecialTarget(const QString& name)
{
    return name.isEmpty() || name.contains(QLatin1Char('$')) || name.contains(QLatin1Char('%')) ||
           name.startsWith(QLatin1Char('.'));
}

} // namespace

QString SuMakefile::locate(const QString& directory, const QString& configuredName)
{
    const QDir root { directory };
    if (!configuredName.isEmpty())
    {
        const QFileInfo info { configuredName };
        return info.isAbsolute() ? info.absoluteFilePath() : root.absoluteFilePath(configuredName);
    }

    const QStringList names { QStringLiteral("GNUmakefile"), QStringLiteral("Makefile"), QStringLiteral("makefile") };
    for (const QString& name : names)
    {
        const QString path = root.filePath(name);
        if (QFileInfo { path }.isFile())
        {
            return path;
        }
    }
    return {};
}

SuMakefile::SuMakefile(QString path) :
    mPath { std::move(path) }
{
    parse(mPath);
}

bool SuMakefile::isValid() const
{
    return QFileInfo { mPath }.isFile();
}

QString SuMakefile::path() const
{
    return mPath;
}

QString SuMakefile::directory() const
{
    return QFileInfo { mPath }.absolutePath();
}

QStringList SuMakefile::targets() const
{
    return mTargets;
}

bool SuMakefile::hasTarget(const QString& name) const
{
    return mTargets.contains(name);
}

QString SuMakefile::defaultGoal() const
{
    return mDefaultGoal;
}

QStringList SuMakefile::outputCandidates() const
{
    static const QStringList outputVariables {
        QStringLiteral("TARGET"),     QStringLiteral("TARGETS"),     QStringLiteral("PROGRAM"),
        QStringLiteral("PROGRAMS"),   QStringLiteral("BIN"),         QStringLiteral("BINS"),
        QStringLiteral("EXECUTABLE"), QStringLiteral("EXECUTABLES"), QStringLiteral("APP"),
        QStringLiteral("APPS"),       QStringLiteral("OUTPUT"),      QStringLiteral("OUTPUTS"),
        QStringLiteral("NAME"),       QStringLiteral("ARTIFACT"),
    };

    QStringList result;
    const auto append = [&result](const QString& value)
    {
        const QString token = unquoted(value);
        if (!token.isEmpty() && !result.contains(token))
        {
            result.append(token);
        }
    };

    for (const QString& name : outputVariables)
    {
        const QString value = expanded(mVariables.value(name));
        if (value.isEmpty())
        {
            continue;
        }
        const QStringList tokens = value.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        for (const QString& token : tokens)
        {
            append(token);
        }
    }

    if (!isSpecialTarget(mDefaultGoal))
    {
        append(mDefaultGoal);
    }
    return result;
}

void SuMakefile::parse(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return;
    }

    static const QRegularExpression assignmentPattern { QStringLiteral(
        R"(^([A-Za-z_][A-Za-z0-9_.-]*)\s*([:+?]?=)\s*(.*)$)") };

    QTextStream stream { &file };
    QString pending;
    while (!stream.atEnd())
    {
        QString line = stream.readLine();
        if (line.endsWith(QLatin1Char('\\')))
        {
            pending += line.chopped(1);
            pending += QLatin1Char(' ');
            continue;
        }
        line = pending + line;
        pending.clear();

        if (line.startsWith(QLatin1Char('\t')))
        {
            // A recipe line: never a variable assignment or a rule header.
            continue;
        }

        line = stripComment(line).trimmed();
        if (line.isEmpty())
        {
            continue;
        }

        for (const QString& prefix :
             { QStringLiteral("export "), QStringLiteral("override "), QStringLiteral("private ") })
        {
            if (line.startsWith(prefix))
            {
                line = line.mid(prefix.size()).trimmed();
                break;
            }
        }

        const QRegularExpressionMatch assignment = assignmentPattern.match(line);
        if (assignment.hasMatch())
        {
            const QString name = assignment.captured(1);
            const QString operation = assignment.captured(2);
            const QString value = assignment.captured(3).trimmed();
            if (operation == QLatin1String("?="))
            {
                if (!mVariables.contains(name))
                {
                    mVariables.insert(name, value);
                }
            }
            else if (operation == QLatin1String("+="))
            {
                QString existing = mVariables.value(name);
                if (!existing.isEmpty())
                {
                    existing += QLatin1Char(' ');
                }
                mVariables.insert(name, existing + value);
            }
            else
            {
                mVariables.insert(name, value);
            }
            continue;
        }

        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0)
        {
            continue;
        }

        const QStringList ruleTargets =
            line.left(colon).split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        for (const QString& rawTarget : ruleTargets)
        {
            const QString target = unquoted(rawTarget);
            if (isSpecialTarget(target) || mTargets.contains(target))
            {
                continue;
            }
            mTargets.append(target);
            if (mDefaultGoal.isEmpty())
            {
                mDefaultGoal = target;
            }
        }
    }
}

QString SuMakefile::expanded(const QString& value) const
{
    QString result = value;
    static const QRegularExpression reference { QStringLiteral(R"(\$[({]([A-Za-z_][A-Za-z0-9_.-]*)[)}])") };

    for (int pass = 0; pass < 8; ++pass)
    {
        QRegularExpressionMatchIterator iterator = reference.globalMatch(result);
        if (!iterator.hasNext())
        {
            break;
        }

        QString replaced;
        int last = 0;
        while (iterator.hasNext())
        {
            const QRegularExpressionMatch match = iterator.next();
            replaced += result.mid(last, match.capturedStart() - last);
            replaced += mVariables.value(match.captured(1));
            last = match.capturedEnd();
        }
        replaced += result.mid(last);
        result = replaced;
    }

    result.replace(QStringLiteral("$$"), QStringLiteral("$"));
    if (result.contains(QStringLiteral("$(")) || result.contains(QStringLiteral("${")))
    {
        // A make function or an undefined reference: the reader does not evaluate it.
        return {};
    }
    return result.trimmed();
}

QT_END_NAMESPACE
