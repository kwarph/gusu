// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCargoTestRegistry.h"

#include "SuBuildArtifactScanner.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>

QT_BEGIN_NAMESPACE

namespace
{
// The scan only looks at directories; the limit keeps a pathological target directory from
// blocking the artifact refresh.
constexpr int MaximumScannedDirectories { 100000 };

QString canonicalPath(const QString& path)
{
    const QFileInfo info { path };
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

bool isHexHash(const QString& value)
{
    if (value.size() != 16)
    {
        return false;
    }
    for (const QChar character : value)
    {
        if (!((character >= QLatin1Char { '0' } && character <= QLatin1Char { '9' }) ||
              (character >= QLatin1Char { 'a' } && character <= QLatin1Char { 'f' })))
        {
            return false;
        }
    }
    return true;
}

/// The unit hash is the fingerprint directory suffix: `<pkg>-<hash>` in the original layout
/// and just `<hash>` in Cargo's build directory layout.
QString hashFromUnitName(const QString& unitName)
{
    if (isHexHash(unitName))
    {
        return unitName;
    }

    const int dash = unitName.lastIndexOf(QLatin1Char { '-' });
    if (dash > 0)
    {
        const QString suffix = unitName.mid(dash + 1);
        if (isHexHash(suffix))
        {
            return suffix;
        }
    }
    return {};
}

/// `test-lib-demo`, `test-bin-demo`, `test-integration-test-demo` all name the target after
/// the kind. Target names may contain `-`, so only the known kind prefixes are removed.
QString targetFromMarker(const QString& fileName)
{
    if (!fileName.startsWith(QLatin1String { "test-" }))
    {
        return {};
    }

    QString rest = fileName.mid(5);
    static const QStringList kinds { QStringLiteral("integration-test-"),
                                     QStringLiteral("proc-macro-"),
                                     QStringLiteral("lib-"),
                                     QStringLiteral("bin-"),
                                     QStringLiteral("example-"),
                                     QStringLiteral("bench-") };
    for (const QString& kind : kinds)
    {
        if (rest.startsWith(kind))
        {
            rest.remove(0, kind.size());
            break;
        }
    }
    return rest;
}

bool isMarker(const QFileInfo& info)
{
    // Cargo writes a marker and a `.json` sibling; the marker is the unit identity.
    return info.isFile() && !info.isSymbolicLink() && info.suffix().isEmpty() &&
           info.fileName().startsWith(QLatin1String { "test-" });
}

QString exactExecutable(const QString& directory, const QString& target, const QString& hash)
{
    const QDir dir { directory };
    if (!dir.exists())
    {
        return {};
    }

    const QStringList suffixes { QString {}, QStringLiteral(".exe") };
    for (const QString& suffix : suffixes)
    {
        const QString candidate = dir.filePath(target + QLatin1Char { '-' } + hash + suffix);
        if (QFileInfo { candidate }.isFile() && SuBuildArtifactScanner::isNativeExecutable(candidate))
        {
            return candidate;
        }
    }
    return {};
}

/// Fallback for a target name Cargo normalized or shortened: the hash still identifies the
/// unit, and only native executables are considered.
QString executableForHash(const QString& directory, const QString& hash)
{
    const QDir dir { directory };
    if (!dir.exists())
    {
        return {};
    }

    const QFileInfoList entries =
        dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::Name);
    for (const QFileInfo& entry : entries)
    {
        if (!entry.isFile() || !entry.isExecutable() || !entry.completeBaseName().endsWith(QLatin1Char { '-' } + hash))
        {
            continue;
        }
        if (SuBuildArtifactScanner::isNativeExecutable(entry.absoluteFilePath()))
        {
            return entry.absoluteFilePath();
        }
    }
    return {};
}

QString executableIn(const QString& directory, const QString& target, const QString& hash)
{
    const QString exact = exactExecutable(directory, target, hash);
    return exact.isEmpty() ? executableForHash(directory, hash) : exact;
}

void addTest(QHash<QString, QStringList>* result, const QString& executable, const QString& target)
{
    if (!result || executable.isEmpty() || target.isEmpty())
    {
        return;
    }

    QStringList& names = (*result)[canonicalPath(executable)];
    if (!names.contains(target))
    {
        names.append(target);
    }
}

/// Original layout: `<profile>/.fingerprint/<pkg>-<hash>/test-<kind>-<target>`, with the
/// executable in `<profile>/deps/`.
void scanFingerprintUnits(const QString& fingerprintRoot, QHash<QString, QStringList>* result)
{
    const QDir root { fingerprintRoot };
    const QString depsDirectory = QFileInfo { fingerprintRoot }.absolutePath() + QStringLiteral("/deps");
    const QFileInfoList units =
        root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::Name);
    for (const QFileInfo& unit : units)
    {
        const QString hash = hashFromUnitName(unit.fileName());
        if (hash.isEmpty())
        {
            continue;
        }

        const QDir unitDir { unit.absoluteFilePath() };
        const QFileInfoList markers =
            unitDir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name);
        for (const QFileInfo& marker : markers)
        {
            if (!isMarker(marker))
            {
                continue;
            }
            const QString target = targetFromMarker(marker.fileName());
            addTest(result, executableIn(depsDirectory, target, hash), target);
        }
    }
}

/// Build directory layout: `<profile>/build/<pkg>/<hash>/fingerprint/test-<kind>-<target>`,
/// with the executable in `<profile>/build/<pkg>/<hash>/out/`.
void scanBuildUnit(const QString& fingerprintDirectory, QHash<QString, QStringList>* result)
{
    const QString unitDirectory = QFileInfo { fingerprintDirectory }.absolutePath();
    const QString hash = hashFromUnitName(QFileInfo { unitDirectory }.fileName());
    if (hash.isEmpty())
    {
        return;
    }

    const QString outDirectory = unitDirectory + QStringLiteral("/out");
    QString depsDirectory;
    QDir ancestor { unitDirectory };
    while (!ancestor.isRoot())
    {
        if (ancestor.dirName() == QLatin1String { "build" })
        {
            depsDirectory = QFileInfo { ancestor.absolutePath() }.absolutePath() + QStringLiteral("/deps");
            break;
        }
        if (!ancestor.cdUp())
        {
            break;
        }
    }

    const QDir fingerprint { fingerprintDirectory };
    const QFileInfoList markers =
        fingerprint.entryInfoList(QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name);
    for (const QFileInfo& marker : markers)
    {
        if (!isMarker(marker))
        {
            continue;
        }
        const QString target = targetFromMarker(marker.fileName());
        QString executable = executableIn(outDirectory, target, hash);
        if (executable.isEmpty() && !depsDirectory.isEmpty())
        {
            executable = executableIn(depsDirectory, target, hash);
        }
        addTest(result, executable, target);
    }
}
} // namespace

QHash<QString, QStringList> SuCargoTestRegistry::testExecutables(const QString& buildDirectory)
{
    QHash<QString, QStringList> result;
    const QDir root { buildDirectory };
    if (buildDirectory.isEmpty() || !root.exists())
    {
        return result;
    }

    QStringList fingerprintUnits;
    QStringList buildUnits;
    int scanned = 0;
    QDirIterator iterator { buildDirectory, QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                            QDirIterator::Subdirectories };
    while (iterator.hasNext())
    {
        const QString path = iterator.next();
        if (++scanned > MaximumScannedDirectories)
        {
            break;
        }

        const QString name = QFileInfo { path }.fileName();
        if (name == QLatin1String { ".fingerprint" })
        {
            fingerprintUnits.append(path);
        }
        else if (name == QLatin1String { "fingerprint" })
        {
            buildUnits.append(path);
        }
    }

    for (const QString& unit : fingerprintUnits)
    {
        scanFingerprintUnits(unit, &result);
    }
    for (const QString& unit : buildUnits)
    {
        scanBuildUnit(unit, &result);
    }
    return result;
}

QT_END_NAMESPACE
