// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuToolDiscovery.h"
#include "SuTextEncoding.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int ProbeTimeoutMs = 2000;

QString normalizedExecutable(const QString& path)
{
    const QFileInfo info { path };
    if (!info.isFile() || !info.isExecutable())
    {
        return {};
    }

    // Do not resolve symlinks: rustup ships cargo/rustc as symlinks to the rustup binary and
    // dispatches on argv[0]. Returning the canonical path would turn `/usr/bin/cargo` into
    // `/usr/bin/rustup` and make every cargo command fail.
    return info.absoluteFilePath();
}
} // namespace

QString SuToolDiscovery::findOnPath(const SuBuildToolSpec& spec)
{
    for (const QString& name : spec.executableNames)
    {
        const QString path = normalizedExecutable(QStandardPaths::findExecutable(name));
        if (!path.isEmpty())
        {
            return path;
        }
    }
    return {};
}

QList<SuToolCandidate> SuToolDiscovery::discover(const SuBuildToolSpec& spec)
{
    QList<SuToolCandidate> candidates;
    QSet<QString> seen;

    const auto add = [&](const QString& path, const QString& source)
    {
        const QString normalized = normalizedExecutable(path);
        if (normalized.isEmpty() || seen.contains(normalized))
        {
            return;
        }
        seen.insert(normalized);
        SuToolCandidate candidate;
        candidate.id = spec.id;
        candidate.name = QFileInfo { normalized }.fileName();
        candidate.path = normalized;
        candidate.source = source;
        candidates.append(candidate);
    };

    if (!spec.environmentVariable.isEmpty())
    {
        const QByteArray name = spec.environmentVariable.toLocal8Bit();
        add(qEnvironmentVariable(name.constData()), QStringLiteral("environment"));
    }

    for (const QString& name : spec.executableNames)
    {
        add(normalizedExecutable(QStandardPaths::findExecutable(name)), QStringLiteral("PATH"));
    }

    for (const QString& directory : commonDirectories())
    {
        for (const QString& name : spec.executableNames)
        {
            add(QDir { directory }.filePath(name), QStringLiteral("common path"));
        }
    }

    return candidates;
}

SuToolCandidate SuToolDiscovery::probe(const QString& path, const SuBuildToolSpec& spec)
{
    SuToolCandidate candidate;
    candidate.id = spec.id;
    candidate.path = QFileInfo { path }.absoluteFilePath();
    candidate.name = QFileInfo { candidate.path }.fileName();
    candidate.source = QStringLiteral("manual");

    if (!QFileInfo { candidate.path }.isExecutable())
    {
        return candidate;
    }

    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    const QString argument = spec.versionArgument.isEmpty() ? QStringLiteral("--version") : spec.versionArgument;
    process.start(candidate.path, { argument });
    if (!process.waitForStarted(ProbeTimeoutMs))
    {
        return candidate;
    }
    if (!process.waitForFinished(ProbeTimeoutMs))
    {
        process.kill();
        process.waitForFinished(ProbeTimeoutMs);
        return candidate;
    }

    const QString output = SuTextEncoding::decodeToolOutput(process.readAllStandardOutput()).trimmed();
    candidate.version = output.section(QLatin1Char('\n'), 0, 0).trimmed();
    return candidate;
}

QStringList SuToolDiscovery::commonDirectories()
{
    QStringList directories {
        QStringLiteral("/usr/bin"),
        QStringLiteral("/usr/local/bin"),
        QStringLiteral("/opt/homebrew/bin"),
        QStringLiteral("/opt/local/bin"),
        QDir::homePath() + QStringLiteral("/.local/bin"),
    };

#ifdef Q_OS_WIN
    directories << QStringLiteral("C:/Program Files/CMake/bin");
    directories << QStringLiteral("C:/Program Files/Ninja");
#endif

    return directories;
}

QT_END_NAMESPACE
