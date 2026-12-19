// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCmakeTestRegistry.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QTextStream>

QT_BEGIN_NAMESPACE

namespace
{

QString canonicalPath(const QString& path)
{
    const QFileInfo info { path };
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

QString unescapeCmakeString(QString value)
{
    value.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
    value.replace(QStringLiteral("\\\""), QStringLiteral("\""));
    return value;
}

/**
 * Reads one CMake argument at @p position. Generated CTest files use quoted arguments; bracket
 * arguments are accepted as well even though this parser only needs the generated form.
 */
bool readArgument(const QString& line, int* position, QString* value)
{
    int index = *position;
    while (index < line.size() && line.at(index).isSpace())
    {
        ++index;
    }
    if (index >= line.size())
    {
        return false;
    }

    if (line.at(index) == QLatin1Char('"'))
    {
        ++index;
        QString result;
        while (index < line.size())
        {
            const QChar character = line.at(index++);
            if (character == QLatin1Char('\\') && index < line.size())
            {
                result.append(line.at(index++));
            }
            else if (character == QLatin1Char('"'))
            {
                *value = result;
                *position = index;
                return true;
            }
            else
            {
                result.append(character);
            }
        }
        return false;
    }

    if (line.at(index) == QLatin1Char('['))
    {
        int open = index;
        while (open + 1 < line.size() && line.at(open + 1) == QLatin1Char('='))
        {
            ++open;
        }
        if (open + 1 < line.size() && line.at(open + 1) == QLatin1Char('['))
        {
            const int equals = open - index;
            const QString closeMarker = QStringLiteral("]") + QString(equals, QLatin1Char('=')) + QStringLiteral("]");
            const int contentStart = open + 2;
            const int close = line.indexOf(closeMarker, contentStart);
            if (close >= 0)
            {
                *value = line.mid(contentStart, close - contentStart);
                *position = close + closeMarker.size();
                return true;
            }
        }
        return false;
    }

    return false;
}

void parseTestFile(const QString& path, QHash<QString, QStringList>* tests)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return;
    }

    QTextStream stream { &file };
    while (!stream.atEnd())
    {
        const QString line = stream.readLine();
        const int marker = line.indexOf(QStringLiteral("add_test("));
        if (marker < 0)
        {
            continue;
        }

        int position = marker + int(QStringLiteral("add_test(").size());
        QString name;
        QString executable;
        if (!readArgument(line, &position, &name) || !readArgument(line, &position, &executable))
        {
            continue;
        }

        if (executable == QLatin1String("NOT_AVAILABLE") || name.isEmpty())
        {
            continue;
        }

        // A CTest entry that runs the executable with arguments is an application under test,
        // not a test executable: a project's main binary is commonly registered as an app smoke
        // test (`add_test(NAME app_help COMMAND app --help)`), and marking it as a test would
        // hide it from the default Executables list. Test binaries are registered as a bare
        // command; wrapper/launcher tests remain unmatched because the command is the wrapper.
        int afterExecutable = position;
        while (afterExecutable < line.size() && line.at(afterExecutable).isSpace())
        {
            ++afterExecutable;
        }
        if (afterExecutable < line.size() && line.at(afterExecutable) != QLatin1Char(')'))
        {
            continue;
        }

        const QFileInfo info { executable };
        if (!info.isFile())
        {
            continue;
        }

        const QString key = canonicalPath(info.absoluteFilePath());
        QStringList& names = (*tests)[key];
        if (!names.contains(name))
        {
            names.append(name);
        }
    }
}

void scanDirectory(const QDir& directory, QHash<QString, QStringList>* tests, QSet<QString>* visited)
{
    const QString testFile = directory.filePath(QStringLiteral("CTestTestfile.cmake"));
    const QString canonicalTestFile = canonicalPath(testFile);
    if (QFileInfo { testFile }.isFile() && !visited->contains(canonicalTestFile))
    {
        visited->insert(canonicalTestFile);
        parseTestFile(testFile, tests);
    }

    const QFileInfoList directories =
        directory.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& entry : directories)
    {
        if (entry.isSymLink() || entry.fileName() == QLatin1String("CMakeFiles") ||
            entry.fileName() == QLatin1String(".git"))
        {
            continue;
        }
        scanDirectory(QDir { entry.absoluteFilePath() }, tests, visited);
    }
}

} // namespace

QHash<QString, QStringList> SuCmakeTestRegistry::testExecutables(const QString& buildDirectory)
{
    QHash<QString, QStringList> result;
    const QDir root { buildDirectory };
    if (!root.exists())
    {
        return result;
    }

    QSet<QString> visited;
    scanDirectory(root, &result, &visited);
    return result;
}

QT_END_NAMESPACE
