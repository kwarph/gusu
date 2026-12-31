// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonInterpreterScanner.h"

#include "SuDebuggerScanner.h"
#include "SuInterpreterStore.h"
#include "SuTextEncoding.h"
#include "SuToolDiscovery.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int ProbeTimeoutMs = 3000;

QString runCommand(const QString& program,
                   const QStringList& arguments,
                   const QString& workingDirectory = {},
                   int* exitCode = nullptr)
{
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    if (!workingDirectory.isEmpty())
    {
        process.setWorkingDirectory(workingDirectory);
    }
    process.start(program, arguments);
    if (!process.waitForStarted(ProbeTimeoutMs) || !process.waitForFinished(ProbeTimeoutMs))
    {
        process.kill();
        process.waitForFinished(ProbeTimeoutMs);
        if (exitCode)
        {
            *exitCode = -1;
        }
        return {};
    }
    if (exitCode)
    {
        *exitCode = process.exitCode();
    }
    return SuTextEncoding::decodeToolOutput(process.readAll()).trimmed();
}

bool isFileExecutable(const QString& path)
{
    const QFileInfo info { path };
    return info.isFile() && info.isExecutable();
}

QString normalizedExecutable(const QString& path)
{
    const QFileInfo info { path };
    if (!info.isFile() || !info.isExecutable())
    {
        return {};
    }
    return info.absoluteFilePath();
}

QString interpreterInEnvironment(const QString& environmentPath)
{
    if (environmentPath.isEmpty())
    {
        return {};
    }
    const QDir root { environmentPath };
    const QStringList names =
#if defined(Q_OS_WIN)
        QStringList { QStringLiteral("Scripts/python.exe"), QStringLiteral("python.exe") };
#else
        QStringList { QStringLiteral("bin/python"), QStringLiteral("bin/python3") };
#endif
    for (const QString& name : names)
    {
        const QString candidate = normalizedExecutable(root.filePath(name));
        if (!candidate.isEmpty())
        {
            return candidate;
        }
    }
    return {};
}

QString baseInterpreterFromVenv(const QString& environmentPath)
{
    QFile pyvenv { QDir { environmentPath }.filePath(QStringLiteral("pyvenv.cfg")) };
    if (!pyvenv.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return {};
    }
    while (!pyvenv.atEnd())
    {
        const QString line = QString::fromUtf8(pyvenv.readLine()).trimmed();
        if (!line.startsWith(QStringLiteral("home"), Qt::CaseInsensitive))
        {
            continue;
        }
        const int equals = line.indexOf(QLatin1Char('='));
        if (equals < 0)
        {
            continue;
        }
        const QString home = line.mid(equals + 1).trimmed();
        const QStringList names =
#if defined(Q_OS_WIN)
            QStringList { QStringLiteral("python.exe"), QStringLiteral("python3.exe") };
#else
            QStringList { QStringLiteral("python3"), QStringLiteral("python") };
#endif
        for (const QString& name : names)
        {
            const QString candidate = normalizedExecutable(QDir { home }.filePath(name));
            if (!candidate.isEmpty())
            {
                return candidate;
            }
        }
    }
    return {};
}

QString environmentKindHint(const QString& projectDirectory)
{
    const QDir project { projectDirectory };
    if (QFileInfo { project.filePath(QStringLiteral("Pipfile")) }.isFile())
    {
        return QStringLiteral("Pipenv");
    }
    QFile pyprojectFile { project.filePath(QStringLiteral("pyproject.toml")) };
    QString pyproject;
    if (pyprojectFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        pyproject = QString::fromUtf8(pyprojectFile.readAll());
    }
    if (pyproject.contains(QStringLiteral("[tool.poetry]")) ||
        QFileInfo { project.filePath(QStringLiteral("poetry.lock")) }.isFile())
    {
        return QStringLiteral("Poetry");
    }
    if (QFileInfo { project.filePath(QStringLiteral("uv.lock")) }.isFile())
    {
        return QStringLiteral("uv");
    }
    if (QFileInfo { project.filePath(QStringLiteral("hatch.toml")) }.isFile() ||
        pyproject.contains(QStringLiteral("[tool.hatch")))
    {
        return QStringLiteral("Hatch");
    }
    return QStringLiteral("Virtualenv");
}

int kindPriority(const QString& kind)
{
    if (kind == QLatin1String("Pipenv") || kind == QLatin1String("Poetry") || kind == QLatin1String("uv") ||
        kind == QLatin1String("Hatch"))
    {
        return 4;
    }
    if (kind == QLatin1String("Conda"))
    {
        return 3;
    }
    if (kind == QLatin1String("Virtualenv"))
    {
        return 2;
    }
    return 1;
}

QString probeJsonLine(const QString& executable)
{
    static const QString script =
        QStringLiteral("import json,platform,sys\n"
                       "print(json.dumps({'version': platform.python_version(), 'prefix': sys.prefix, "
                       "'base': getattr(sys, 'base_prefix', sys.prefix), 'executable': sys.executable}))");
    return runCommand(executable, { QStringLiteral("-c"), script });
}

QStringList commandOutputLines(const QString& program, const QStringList& arguments, const QString& directory)
{
    const QString output = runCommand(program, arguments, directory);
    QStringList lines;
    for (const QString& line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
    {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty())
        {
            lines.append(trimmed);
        }
    }
    return lines;
}

void addCandidate(QList<QPair<QString, QString>>* candidates, const QString& executable, const QString& kindHint)
{
    const QString normalized = normalizedExecutable(executable);
    if (!normalized.isEmpty())
    {
        candidates->append({ normalized, kindHint });
    }
}
void collectProjectCandidates(const QString& projectDirectory, QList<QPair<QString, QString>>* candidates)
{
    if (projectDirectory.isEmpty())
    {
        return;
    }
    const QDir project { projectDirectory };
    const QString kindHint = environmentKindHint(projectDirectory);
    for (const QString& name : { QStringLiteral(".venv"), QStringLiteral("venv"), QStringLiteral("env") })
    {
        addCandidate(candidates, interpreterInEnvironment(project.filePath(name)), kindHint);
    }

    const auto addCommandEnvironment = [&](const QString& tool, const QStringList& arguments, const QString& kind)
    {
        const QString executable = QStandardPaths::findExecutable(tool);
        if (executable.isEmpty())
        {
            return;
        }
        const QStringList lines = commandOutputLines(executable, arguments, projectDirectory);
        if (lines.isEmpty())
        {
            return;
        }
        const QString environment = normalizedExecutable(lines.last());
        if (!environment.isEmpty())
        {
            addCandidate(candidates, environment, kind);
        }
        else
        {
            addCandidate(candidates, interpreterInEnvironment(lines.last()), kind);
        }
    };

    if (QFileInfo { project.filePath(QStringLiteral("Pipfile")) }.isFile())
    {
        addCommandEnvironment(QStringLiteral("pipenv"), { QStringLiteral("--venv") }, QStringLiteral("Pipenv"));
    }
    QFile pyprojectFile { project.filePath(QStringLiteral("pyproject.toml")) };
    QString pyproject;
    if (pyprojectFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        pyproject = QString::fromUtf8(pyprojectFile.readAll());
    }
    if (pyproject.contains(QStringLiteral("[tool.poetry]")) ||
        QFileInfo { project.filePath(QStringLiteral("poetry.lock")) }.isFile())
    {
        addCommandEnvironment(QStringLiteral("poetry"),
                              { QStringLiteral("env"), QStringLiteral("info"), QStringLiteral("--path") },
                              QStringLiteral("Poetry"));
    }
    if (QFileInfo { project.filePath(QStringLiteral("hatch.toml")) }.isFile() ||
        pyproject.contains(QStringLiteral("[tool.hatch")))
    {
        addCommandEnvironment(QStringLiteral("hatch"), { QStringLiteral("env"), QStringLiteral("find") },
                              QStringLiteral("Hatch"));
    }
}

} // namespace

SuInterpreterEntry
SuPythonInterpreterScanner::probe(const QString& executable, const QString& kindHint, const QString& source)
{
    SuInterpreterEntry entry;
    const QString normalized = normalizedExecutable(executable);
    if (normalized.isEmpty())
    {
        return entry;
    }

    QString version;
    QString prefix;
    QString basePrefix;
    const QString output = probeJsonLine(normalized);
    const int brace = output.indexOf(QLatin1Char('{'));
    const int lastBrace = output.lastIndexOf(QLatin1Char('}'));
    if (brace >= 0 && lastBrace > brace)
    {
        const QJsonDocument document = QJsonDocument::fromJson(output.mid(brace, lastBrace - brace + 1).toUtf8());
        if (document.isObject())
        {
            const QJsonObject object = document.object();
            version = object.value(QStringLiteral("version")).toString();
            prefix = object.value(QStringLiteral("prefix")).toString();
            basePrefix = object.value(QStringLiteral("base")).toString();
        }
    }
    if (version.isEmpty())
    {
        const QString versionOutput = runCommand(normalized, { QStringLiteral("--version") });
        static const QRegularExpression versionPattern { QStringLiteral(R"((\d+(?:\.\d+)+))") };
        const QRegularExpressionMatch match = versionPattern.match(versionOutput);
        if (match.hasMatch())
        {
            version = match.captured(1);
        }
    }
    if (!prefix.isEmpty() && prefix != basePrefix)
    {
        prefix = QDir::cleanPath(prefix);
    }

    QString kind = kindHint;
    if (kind.isEmpty() || kind == QLatin1String("System") || kind == QLatin1String("Virtualenv"))
    {
        if (!prefix.isEmpty() && !basePrefix.isEmpty() && QDir::cleanPath(prefix) != QDir::cleanPath(basePrefix))
        {
            kind = QStringLiteral("Virtualenv");
        }
        else
        {
            kind = QStringLiteral("System");
        }
    }

    entry.id = QStringLiteral("auto/%1/%2").arg(kind.toLower(), normalized);
    entry.kind = kind;
    entry.executable = normalized;
    entry.environmentPath = prefix.isEmpty() ? QFileInfo { normalized }.absolutePath() : prefix;
    entry.baseExecutable = baseInterpreterFromVenv(entry.environmentPath);
    if (entry.kind == QLatin1String("System") && !basePrefix.isEmpty())
    {
        entry.environmentPath = QDir::cleanPath(basePrefix);
    }
    entry.version = version;
    entry.abi = SuDebuggerScanner::hostAbi();
    entry.source = source.isEmpty() ? QStringLiteral("auto") : source;
    entry.name = QStringLiteral("%1 (%2) at %3").arg(entry.kind, entry.version, entry.executable);
    return entry;
}

QList<SuInterpreterEntry> SuPythonInterpreterScanner::scan(const QString& projectDirectory)
{
    QList<QPair<QString, QString>> candidates;

    // System interpreters: PATH plus the common tool directories, including versioned names.
    const QRegularExpression systemName { QStringLiteral(R"(^python(?:3(?:\.[0-9]+)?)?(?:\.exe)?$)"),
                                          QRegularExpression::CaseInsensitiveOption };
    QStringList directories = qEnvironmentVariable("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
    directories.append(SuToolDiscovery::commonDirectories());
    QSet<QString> seenDirectories;
    for (const QString& directory : directories)
    {
        const QString clean = QDir::cleanPath(directory);
        if (seenDirectories.contains(clean) || !QDir { clean }.exists())
        {
            continue;
        }
        seenDirectories.insert(clean);
        for (const QFileInfo& info : QDir { clean }.entryInfoList(QDir::Files | QDir::Executable, QDir::Name))
        {
            if (systemName.match(info.fileName()).hasMatch())
            {
                addCandidate(&candidates, info.absoluteFilePath(), QStringLiteral("System"));
            }
        }
    }
    for (const QString& name : { QStringLiteral("python3"), QStringLiteral("python") })
    {
        addCandidate(&candidates, QStandardPaths::findExecutable(name), QStringLiteral("System"));
    }

    collectProjectCandidates(projectDirectory, &candidates);

    // Conda environments from the active prefix and the conda environment registry.
    const QString condaPrefix = qEnvironmentVariable("CONDA_PREFIX");
    if (!condaPrefix.isEmpty())
    {
        addCandidate(&candidates, interpreterInEnvironment(condaPrefix), QStringLiteral("Conda"));
    }
    const QString conda = QStandardPaths::findExecutable(QStringLiteral("conda"));
    if (!conda.isEmpty())
    {
        const QString output =
            runCommand(conda, { QStringLiteral("info"), QStringLiteral("--envs"), QStringLiteral("--json") });
        const QJsonDocument document = QJsonDocument::fromJson(output.toUtf8());
        if (document.isObject())
        {
            for (const QJsonValue& value : document.object().value(QStringLiteral("envs")).toArray())
            {
                addCandidate(&candidates, interpreterInEnvironment(value.toString()), QStringLiteral("Conda"));
            }
        }
    }

    // A configured project interpreter is kept even when its environment directory is unusual.
    if (!projectDirectory.isEmpty())
    {
        for (const SuInterpreterEntry& entry : SuInterpreterStore::entries(QStringLiteral("python")))
        {
            if (entry.isValid() &&
                QDir { entry.environmentPath }.absolutePath().startsWith(QDir { projectDirectory }.absolutePath()))
            {
                addCandidate(&candidates, entry.executable, entry.kind);
            }
        }
    }

    QList<SuInterpreterEntry> entries;
    QHash<QString, int> indexByPath;
    for (const auto& candidate : std::as_const(candidates))
    {
        const QString path = candidate.first;
        const SuInterpreterEntry entry = probe(path, candidate.second);
        if (!entry.isValid())
        {
            continue;
        }
        const auto existing = indexByPath.constFind(path);
        if (existing == indexByPath.cend())
        {
            indexByPath.insert(path, entries.size());
            entries.append(entry);
        }
        else if (kindPriority(entry.kind) > kindPriority(entries.at(existing.value()).kind))
        {
            entries[existing.value()] = entry;
        }
    }
    return entries;
}

QList<SuInterpreterEntry> SuPythonInterpreterScanner::projectEnvironments(const QString& projectDirectory)
{
    QList<QPair<QString, QString>> candidates;
    collectProjectCandidates(projectDirectory, &candidates);
    QList<SuInterpreterEntry> entries;
    QHash<QString, int> indexByPath;
    for (const auto& candidate : std::as_const(candidates))
    {
        const SuInterpreterEntry entry = probe(candidate.first, candidate.second);
        if (!entry.isValid())
        {
            continue;
        }
        const auto existing = indexByPath.constFind(candidate.first);
        if (existing == indexByPath.cend())
        {
            indexByPath.insert(candidate.first, entries.size());
            entries.append(entry);
        }
        else if (kindPriority(entry.kind) > kindPriority(entries.at(existing.value()).kind))
        {
            entries[existing.value()] = entry;
        }
    }
    return entries;
}

SuInterpreterEntry SuPythonInterpreterScanner::defaultInterpreter(const QString& projectDirectory)
{
    if (!projectDirectory.isEmpty())
    {
        const SuInterpreterEntry project =
            probe(interpreterInEnvironment(QDir { projectDirectory }.filePath(QStringLiteral(".venv"))),
                  environmentKindHint(projectDirectory));
        if (project.isValid())
        {
            return project;
        }
    }
    for (const SuInterpreterEntry& entry : SuInterpreterStore::entries(QStringLiteral("python")))
    {
        if (entry.isValid())
        {
            return entry;
        }
    }
    for (const QString& name : { QStringLiteral("python3"), QStringLiteral("python") })
    {
        const SuInterpreterEntry entry = probe(QStandardPaths::findExecutable(name));
        if (entry.isValid())
        {
            return entry;
        }
    }
    return {};
}

bool SuPythonInterpreterScanner::hasDebugpy(const SuInterpreterEntry& interpreter)
{
    if (!interpreter.isValid())
    {
        return false;
    }
    int exitCode = -1;
    runCommand(interpreter.executable, { QStringLiteral("-c"), QStringLiteral("import debugpy") }, {}, &exitCode);
    return exitCode == 0;
}

QT_END_NAMESPACE
