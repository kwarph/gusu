// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebuggerScanner.h"

#include "SuTextEncoding.h"
#include "SuToolDiscovery.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int ProbeTimeoutMs = 2000;

QString firstLine(const QString& text)
{
    const int newline = text.indexOf(QLatin1Char('\n'));
    return (newline < 0 ? text : text.left(newline)).trimmed();
}

QString runTool(const QString& program, const QStringList& arguments)
{
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(program, arguments);
    if (!process.waitForStarted(ProbeTimeoutMs) || !process.waitForFinished(ProbeTimeoutMs))
    {
        process.kill();
        process.waitForFinished(ProbeTimeoutMs);
        return {};
    }
    return SuTextEncoding::decodeToolOutput(process.readAll()).trimmed();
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

/// Versioned debugger executables on Windows carry ".exe"; the version parser wants just the
/// tool name or the numeric suffix after the last dash.
QString withoutExecutableSuffix(const QString& fileName)
{
#if defined(Q_OS_WIN)
    if (fileName.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive))
    {
        return fileName.left(fileName.size() - 4);
    }
#endif
    return fileName;
}

QString normalizedExecutableInDirectory(const QString& directory, const QString& name)
{
    if (directory.isEmpty())
    {
        return {};
    }
    const QDir root { directory };
    const QString direct = normalizedExecutable(root.filePath(name));
    if (!direct.isEmpty())
    {
        return direct;
    }
#if defined(Q_OS_WIN)
    return normalizedExecutable(root.filePath(name + QStringLiteral(".exe")));
#else
    return {};
#endif
}

QStringList searchDirectories()
{
    QStringList directories = qEnvironmentVariable("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
    directories.append(SuToolDiscovery::commonDirectories());
    return directories;
}

bool hasNumericVersionSuffix(const QString& suffix)
{
    if (suffix.isEmpty())
    {
        return false;
    }
    for (const QChar character : suffix)
    {
        if (!character.isDigit() && character != QLatin1Char('.'))
        {
            return false;
        }
    }
    return true;
}

/// Picks @p name-<version> in @p directory; @p preferredVersion (the debugger's own version)
/// wins so lldb-18 does not pair with lldb-dap-19 when both are installed.
QString findVersionedInDirectory(const QString& directory, const QString& name, const QString& preferredVersion = {})
{
    const QStringList candidates =
        QDir { directory }.entryList({ name + QStringLiteral("-*") }, QDir::Files | QDir::Executable);
    QString best;
    int bestMajor = -1;
    for (const QString& candidate : candidates)
    {
        const QString suffix = withoutExecutableSuffix(candidate.mid(name.size() + 1));
        if (!hasNumericVersionSuffix(suffix))
        {
            continue;
        }
        bool ok = false;
        const int major = suffix.section(QLatin1Char('.'), 0, 0).toInt(&ok);
        if (!ok)
        {
            continue;
        }
        const QString normalized = normalizedExecutable(QDir { directory }.filePath(candidate));
        if (normalized.isEmpty())
        {
            continue;
        }
        if (!preferredVersion.isEmpty()
            && (suffix == preferredVersion || suffix.startsWith(preferredVersion + QLatin1Char('.'))))
        {
            return normalized;
        }
        if (major > bestMajor)
        {
            best = normalized;
            bestMajor = major;
        }
    }
    return best;
}

QStringList adapterDirectories()
{
    QStringList directories = searchDirectories();
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    // Some distributions only install the versioned binary under /usr/lib/llvm-N/bin.
    const QDir libraryRoot { QStringLiteral("/usr/lib") };
    for (const QString& entry : libraryRoot.entryList({ QStringLiteral("llvm-*") }, QDir::Dirs | QDir::NoDotAndDotDot))
    {
        directories.append(libraryRoot.filePath(entry + QStringLiteral("/bin")));
    }
#endif
#if defined(Q_OS_MACOS)
    directories.append(QStringLiteral("/opt/homebrew/opt/llvm/bin"));
    directories.append(QStringLiteral("/usr/local/opt/llvm/bin"));
#endif
    return directories;
}

/// Finds the DAP adapter for @p debuggerPath. GDB is its own adapter; LLDB needs lldb-dap.
QString findAdapterProgram(const SuDebuggerKind& kind, const QString& debuggerPath)
{
    const QFileInfo info { debuggerPath };
    const QString directory = info.absolutePath();

    // lldb-18 should pair with lldb-dap-18, not with a newer lldb-dap-19.
    QString debuggerVersion;
    for (const QString& executable : kind.executableNames)
    {
        if (info.fileName().startsWith(executable + QLatin1Char('-')))
        {
            debuggerVersion = withoutExecutableSuffix(info.fileName().mid(executable.size() + 1));
            break;
        }
    }

    for (const QString& name : kind.adapterProgramNames)
    {
        if (info.fileName() == name)
        {
            return debuggerPath;
        }

        // A versioned debugger can be its own adapter: gdb-15 speaks -i=dap just like gdb.
        QString debuggerStem = withoutExecutableSuffix(info.fileName());
        const int dash = debuggerStem.indexOf(QLatin1Char('-'));
        if (dash > 0)
        {
            debuggerStem = debuggerStem.left(dash);
        }
        if (debuggerStem == name)
        {
            return debuggerPath;
        }

        const auto sameDirectoryExact = [&]() -> QString
        {
            return normalizedExecutableInDirectory(directory, name);
        };
        const auto pathExact = [&]() -> QString
        {
            return normalizedExecutable(QStandardPaths::findExecutable(name));
        };
        const auto sameDirectoryVersioned = [&]() -> QString
        {
            return directory.isEmpty() ? QString {} : findVersionedInDirectory(directory, name, debuggerVersion);
        };
        const auto pathVersioned = [&]() -> QString
        {
            for (const QString& searchDirectory : adapterDirectories())
            {
                const QString versioned = findVersionedInDirectory(searchDirectory, name, debuggerVersion);
                if (!versioned.isEmpty())
                {
                    return versioned;
                }
            }
            return {};
        };

        // A versioned debugger pairs with an adapter of the same version before a generic one;
        // an unversioned debugger prefers the plain adapter and only then a versioned fallback.
        QString adapter;
        if (!debuggerVersion.isEmpty())
        {
            adapter = sameDirectoryVersioned();
            if (adapter.isEmpty())
            {
                adapter = pathVersioned();
            }
            if (adapter.isEmpty())
            {
                adapter = sameDirectoryExact();
            }
            if (adapter.isEmpty())
            {
                adapter = pathExact();
            }
        }
        else
        {
            adapter = sameDirectoryExact();
            if (adapter.isEmpty())
            {
                adapter = pathExact();
            }
            if (adapter.isEmpty())
            {
                adapter = sameDirectoryVersioned();
            }
            if (adapter.isEmpty())
            {
                adapter = pathVersioned();
            }
        }
        if (!adapter.isEmpty())
        {
            return adapter;
        }

#if defined(Q_OS_MACOS)
        const QString xcrun = normalizedExecutable(firstLine(runTool(QStringLiteral("/usr/bin/xcrun"),
                                                                     { QStringLiteral("-f"), name })));
        if (!xcrun.isEmpty())
        {
            return xcrun;
        }
#endif
    }
    return {};
}

int majorVersion(const QString& text)
{
    static const QRegularExpression version { QStringLiteral("(\\d+)\\s*\\.") };
    const QRegularExpressionMatch match = version.match(text);
    if (!match.hasMatch())
    {
        // Some tools print just a number; fall back to the first one.
        static const QRegularExpression number { QStringLiteral("(\\d+)") };
        const QRegularExpressionMatch numberMatch = number.match(text);
        return numberMatch.hasMatch() ? numberMatch.captured(1).toInt() : 0;
    }
    return match.captured(1).toInt();
}
} // namespace

QList<SuDebuggerKind> SuDebuggerScanner::standardKinds()
{
    SuDebuggerKind gdb;
    gdb.id = QStringLiteral("gdb");
    gdb.displayName = QStringLiteral("GDB");
    gdb.executableNames = { QStringLiteral("gdb") };
    gdb.adapterProgramNames = { QStringLiteral("gdb") };
    gdb.adapterArguments = { QStringLiteral("-i=dap"), QStringLiteral("-q") };
    gdb.minimumDapVersion = 14;

    SuDebuggerKind lldb;
    lldb.id = QStringLiteral("lldb");
    lldb.displayName = QStringLiteral("LLDB");
    lldb.executableNames = { QStringLiteral("lldb") };
    lldb.adapterProgramNames = { QStringLiteral("lldb-dap"), QStringLiteral("lldb-vscode") };

    return { gdb, lldb };
}

QStringList SuDebuggerScanner::findDebuggers(const SuDebuggerKind& kind)
{
    QStringList paths;
    QSet<QString> seen;
    const auto add = [&paths, &seen](const QString& path)
    {
        const QString normalized = normalizedExecutable(path);
        if (!normalized.isEmpty() && !seen.contains(normalized))
        {
            seen.insert(normalized);
            paths.append(normalized);
        }
    };

    for (const QString& name : kind.executableNames)
    {
        add(QStandardPaths::findExecutable(name));
        for (const QString& directory : searchDirectories())
        {
            const QStringList versioned =
                QDir { directory }.entryList({ name + QStringLiteral("-*") }, QDir::Files | QDir::Executable);
            for (const QString& candidate : versioned)
            {
                const QString suffix = withoutExecutableSuffix(candidate.mid(name.size() + 1));
                bool numeric = !suffix.isEmpty();
                for (const QChar character : suffix)
                {
                    if (!character.isDigit() && character != QLatin1Char('.'))
                    {
                        numeric = false;
                        break;
                    }
                }
                if (numeric)
                {
                    add(QDir { directory }.filePath(candidate));
                }
            }
        }
    }
    return paths;
}

QString SuDebuggerScanner::hostAbi()
{
    QString arch = QSysInfo::currentCpuArchitecture();
    QString bits = QString::number(QSysInfo::WordSize);
    if (arch == QLatin1String("x86_64") || arch == QLatin1String("amd64"))
    {
        arch = QStringLiteral("x86");
    }
    else if (arch == QLatin1String("i386") || arch == QLatin1String("i686"))
    {
        arch = QStringLiteral("x86");
        bits = QStringLiteral("32");
    }
    else if (arch == QLatin1String("arm64") || arch == QLatin1String("aarch64"))
    {
        arch = QStringLiteral("arm");
    }
    else if (arch.startsWith(QLatin1String("arm")))
    {
        arch = QStringLiteral("arm");
        bits = QStringLiteral("32");
    }

    QString os = QStringLiteral("unknown");
    QString object = QStringLiteral("unknown");
#if defined(Q_OS_LINUX)
    os = QStringLiteral("linux");
    object = QStringLiteral("elf");
#elif defined(Q_OS_WIN)
    os = QStringLiteral("windows");
    object = QStringLiteral("pe");
#elif defined(Q_OS_MACOS)
    os = QStringLiteral("darwin");
    object = QStringLiteral("macho");
#elif defined(Q_OS_FREEBSD)
    os = QStringLiteral("freebsd");
    object = QStringLiteral("elf");
#endif

    return QStringLiteral("%1-%2-generic-%3-%4bit").arg(arch, os, object, bits);
}

SuDebuggerEntry SuDebuggerScanner::probe(const QString& debugger, const SuDebuggerKind& kind)
{
    SuDebuggerEntry entry;
    const QString normalized = normalizedExecutable(debugger);
    if (normalized.isEmpty())
    {
        return entry;
    }

    const QFileInfo info { normalized };
    entry.id = QStringLiteral("auto/%1/%2").arg(kind.id, normalized);
    entry.type = kind.displayName;
    entry.path = normalized;
    entry.version = firstLine(runTool(normalized, { kind.versionArgument }));
    entry.abi = hostAbi();
    entry.source = QStringLiteral("auto");

    entry.adapterProgram = findAdapterProgram(kind, normalized);
    entry.adapterArguments = kind.adapterArguments;

    bool versionOk = true;
    if (kind.minimumDapVersion > 0)
    {
        const int major = majorVersion(entry.version);
        versionOk = major == 0 || major >= kind.minimumDapVersion;
    }
    entry.dapSupported = versionOk && !entry.adapterProgram.isEmpty();
    entry.name = QStringLiteral("System %1 at %2").arg(entry.type, entry.path);
    return entry;
}

QList<SuDebuggerEntry> SuDebuggerScanner::scan(const QList<SuDebuggerKind>& kinds)
{
    QList<SuDebuggerEntry> entries;
    QSet<QString> seen;
    for (const SuDebuggerKind& kind : kinds)
    {
        for (const QString& path : findDebuggers(kind))
        {
            if (seen.contains(path))
            {
                continue;
            }
            const SuDebuggerEntry entry = probe(path, kind);
            if (entry.isValid())
            {
                seen.insert(path);
                entries.append(entry);
            }
        }
    }
    return entries;
}

QT_END_NAMESPACE
