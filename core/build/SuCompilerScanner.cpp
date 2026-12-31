// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCompilerScanner.h"

#include "SuTextEncoding.h"
#include "SuToolDiscovery.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>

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
    if (!process.waitForStarted(ProbeTimeoutMs))
    {
        return {};
    }
    if (!process.waitForFinished(ProbeTimeoutMs))
    {
        process.kill();
        process.waitForFinished(ProbeTimeoutMs);
        return {};
    }
    QString output = SuTextEncoding::decodeToolOutput(process.readAll());
    if (output.trimmed().isEmpty())
    {
        output = SuTextEncoding::decodeToolOutput(process.readAllStandardError());
    }
    return output.trimmed();
}

QString normalizedExecutable(const QString& path)
{
    const QFileInfo info { path };
    if (!info.isFile() || !info.isExecutable())
    {
        return {};
    }
    // Preserve symlinks: a rustup shim dispatches on argv[0].
    return info.absoluteFilePath();
}

QStringList searchDirectories()
{
    QStringList directories = qEnvironmentVariable("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
    directories.append(SuToolDiscovery::commonDirectories());
    return directories;
}

/// The C compiler that pairs with @p cxxCompiler, or empty.
QString companionCCompiler(const QString& cxxCompiler, const SuCompilerKind& kind)
{
    const QFileInfo info { cxxCompiler };
    const QString directory = info.absolutePath();
    QString base = info.fileName();
    QString extension;
    if (base.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive))
    {
        extension = base.right(4);
        base.chop(4);
    }
    QString versionSuffix;
    const int dash = base.indexOf(QLatin1Char('-'));
    if (dash > 0)
    {
        versionSuffix = base.mid(dash);
        base = base.left(dash);
    }

    QString companionName;
    if (base == QLatin1String("g++"))
    {
        companionName = QStringLiteral("gcc") + versionSuffix + extension;
    }
    else if (base == QLatin1String("clang++"))
    {
        companionName = QStringLiteral("clang") + versionSuffix + extension;
    }
    else if (base == QLatin1String("c++"))
    {
        companionName = QStringLiteral("cc") + extension;
    }
    else if (base.startsWith(QStringLiteral("clang++")))
    {
        companionName = QStringLiteral("clang") + base.mid(7) + versionSuffix + extension;
    }

    if (!companionName.isEmpty())
    {
        const QString candidate = normalizedExecutable(QDir { directory }.filePath(companionName));
        if (!candidate.isEmpty())
        {
            return candidate;
        }
    }

    for (const QString& name : kind.cCompilerNames)
    {
        const QString candidate = normalizedExecutable(QDir { directory }.filePath(name + versionSuffix + extension));
        if (!candidate.isEmpty())
        {
            return candidate;
        }
    }
    return {};
}

QString displayBits(const QString& abi)
{
    const int dash = abi.lastIndexOf(QLatin1Char('-'));
    if (dash < 0)
    {
        return {};
    }
    const QString bits = abi.mid(dash + 1); // "64bit"
    QString arch = abi.section(QLatin1Char('-'), 0, 0);
    return QStringLiteral("%1 %2").arg(arch, bits);
}

QString entryName(const SuCompilerEntry& entry)
{
    const QString location = entry.cCompiler.isEmpty() ? entry.cxxCompiler : entry.cCompiler;
    const QString bits = displayBits(entry.abi);
    if (bits.isEmpty())
    {
        return QStringLiteral("%1 (%2)").arg(entry.type, location);
    }
    return QStringLiteral("%1 (%2 at %3)").arg(entry.type, bits, location);
}
} // namespace

QStringList SuCompilerScanner::findCompilers(const SuCompilerKind& kind)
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

    for (const QString& name : kind.cxxCompilerNames)
    {
        add(QStandardPaths::findExecutable(name));
        for (const QString& directory : searchDirectories())
        {
            const QStringList versioned =
                QDir { directory }.entryList({ name + QStringLiteral("-*") }, QDir::Files | QDir::Executable);
            for (const QString& candidate : versioned)
            {
                // Only numeric version suffixes, not e.g. "g++-wrapper".
                const QString suffix = candidate.mid(name.size() + 1);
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

QString SuCompilerScanner::abiForTarget(const QString& targetTriple)
{
    if (targetTriple.isEmpty())
    {
        return {};
    }

    const QStringList parts = targetTriple.split(QLatin1Char('-'), Qt::SkipEmptyParts);
    if (parts.isEmpty())
    {
        return {};
    }

    QString arch = parts.value(0);
    QString bits = QStringLiteral("64");
    if (arch == QLatin1String("i386") || arch == QLatin1String("i486") || arch == QLatin1String("i586") ||
        arch == QLatin1String("i686"))
    {
        arch = QStringLiteral("x86");
        bits = QStringLiteral("32");
    }
    else if (arch == QLatin1String("x86_64") || arch == QLatin1String("amd64"))
    {
        arch = QStringLiteral("x86");
    }
    else if (arch == QLatin1String("aarch64") || arch == QLatin1String("arm64"))
    {
        arch = QStringLiteral("arm");
    }
    else if (arch.startsWith(QLatin1String("arm")) || arch.startsWith(QLatin1String("thumb")))
    {
        arch = QStringLiteral("arm");
        bits = QStringLiteral("32");
    }
    else if (arch == QLatin1String("riscv64"))
    {
        arch = QStringLiteral("riscv");
    }
    else if (arch.startsWith(QLatin1String("riscv")))
    {
        arch = QStringLiteral("riscv");
        bits = QStringLiteral("32");
    }
    else if (arch.startsWith(QLatin1String("ppc64")))
    {
        arch = QStringLiteral("ppc");
    }
    else
    {
        bits.clear();
    }

    QString os = QStringLiteral("unknown");
    for (const QString& part : parts)
    {
        if (part == QLatin1String("linux") || part == QLatin1String("windows") || part == QLatin1String("darwin") ||
            part == QLatin1String("freebsd") || part == QLatin1String("android") || part == QLatin1String("none"))
        {
            os = part;
            break;
        }
        if (part.startsWith(QLatin1String("mingw")))
        {
            os = QStringLiteral("windows");
            break;
        }
    }

    QString object = QStringLiteral("unknown");
    if (os == QLatin1String("linux") || os == QLatin1String("android"))
    {
        object = QStringLiteral("elf");
    }
    else if (os == QLatin1String("windows"))
    {
        object = QStringLiteral("pe");
    }
    else if (os == QLatin1String("darwin"))
    {
        object = QStringLiteral("macho");
    }

    if (bits.isEmpty())
    {
        return QStringLiteral("%1-%2-generic-%3").arg(arch, os, object);
    }
    return QStringLiteral("%1-%2-generic-%3-%4bit").arg(arch, os, object, bits);
}

SuCompilerEntry SuCompilerScanner::probe(const QString& cxxCompiler, const SuCompilerKind& kind)
{
    SuCompilerEntry entry;
    const QString normalized = normalizedExecutable(cxxCompiler);
    if (normalized.isEmpty())
    {
        return entry;
    }

    entry.id = QStringLiteral("auto/%1/%2").arg(kind.id, normalized);
    entry.type = kind.displayName;
    entry.cxxCompiler = normalized;
    entry.cCompiler = companionCCompiler(normalized, kind);
    entry.version = firstLine(runTool(normalized, { kind.versionArgument }));
    entry.targetTriple = firstLine(runTool(normalized, { kind.targetArgument }));
    entry.abi = abiForTarget(entry.targetTriple);
    entry.source = QStringLiteral("auto");
    entry.name = entryName(entry);
    return entry;
}

namespace
{
struct RustcInfo
{
    QString firstLine;
    QString version;
    QString host;
};

RustcInfo parseRustcVersionOutput(const QString& output)
{
    RustcInfo info;
    info.firstLine = firstLine(output);
    for (const QString& line : output.split(QLatin1Char('\n')))
    {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QLatin1String("release:")))
        {
            info.version = trimmed.mid(8).trimmed();
        }
        else if (trimmed.startsWith(QLatin1String("host:")))
        {
            info.host = trimmed.mid(5).trimmed();
        }
    }
    return info;
}

SuCompilerEntry rustEntry(const QString& name,
                          const QString& rustcPath,
                          const QString& toolchainName,
                          const RustcInfo& info)
{
    SuCompilerEntry entry;
    entry.id = toolchainName.isEmpty() ? QStringLiteral("auto/rustc/%1").arg(rustcPath) :
                                         QStringLiteral("auto/rustup/%1").arg(toolchainName);
    entry.name = name;
    entry.type = QStringLiteral("Rust");
    entry.cxxCompiler = rustcPath;
    entry.toolchainName = toolchainName;
    entry.targetTriple = info.host;
    entry.version = info.version.isEmpty() ? info.firstLine : info.version;
    entry.abi = SuCompilerScanner::abiForTarget(info.host);
    entry.source = QStringLiteral("auto");
    return entry;
}
} // namespace

QList<SuCompilerEntry> SuCompilerScanner::scan(const QList<SuCompilerKind>& kinds)
{
    QList<SuCompilerEntry> entries;
    QSet<QString> seen;
    for (const SuCompilerKind& kind : kinds)
    {
        for (const QString& path : findCompilers(kind))
        {
            if (seen.contains(path))
            {
                continue;
            }
            const SuCompilerEntry entry = probe(path, kind);
            if (entry.isValid())
            {
                seen.insert(path);
                entries.append(entry);
            }
        }
    }
    return entries;
}

QList<SuCompilerEntry> SuCompilerScanner::scanRustup()
{
    const QString rustup = QStandardPaths::findExecutable(QStringLiteral("rustup"));
    if (rustup.isEmpty())
    {
        return {};
    }

    QList<SuCompilerEntry> entries;
    const QString list = runTool(rustup, { QStringLiteral("toolchain"), QStringLiteral("list") });
    for (const QString& line : list.split(QLatin1Char('\n')))
    {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1String("no installed toolchains")))
        {
            continue;
        }

        const QString name = trimmed.section(QLatin1Char(' '), 0, 0);
        if (name.isEmpty())
        {
            continue;
        }

        const QString rustc = firstLine(runTool(rustup, { QStringLiteral("which"), QStringLiteral("--toolchain"),
                                                          name, QStringLiteral("rustc") }));
        if (rustc.isEmpty())
        {
            continue;
        }

        const RustcInfo info = parseRustcVersionOutput(
            runTool(rustup, { QStringLiteral("run"), name, QStringLiteral("rustc"), QStringLiteral("-vV") }));
        entries.append(rustEntry(name, rustc, name, info));
    }
    return entries;
}

SuCompilerEntry SuCompilerScanner::probeRustc(const QString& rustcPath, const QString& toolchainName)
{
    const QString normalized = normalizedExecutable(rustcPath);
    if (normalized.isEmpty())
    {
        return {};
    }

    const RustcInfo info = parseRustcVersionOutput(runTool(normalized, { QStringLiteral("-vV") }));
    const QString name = toolchainName.isEmpty() ?
                             (info.version.isEmpty() ? QStringLiteral("Rust") :
                                                       QStringLiteral("Rust %1").arg(info.version)) :
                             toolchainName;
    return rustEntry(name, normalized, toolchainName, info);
}

QT_END_NAMESPACE
