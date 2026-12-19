// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildArtifactScanner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{

constexpr int MaxEntries = 100000;
constexpr int MaxDepth = 64;

bool isPrunedDirectory(const QString& name)
{
    static const QSet<QString> pruned { QStringLiteral("CMakeFiles"),
                                        QStringLiteral("Testing"),
                                        QStringLiteral("CMakeScratch"),
                                        QStringLiteral("CMakeTmp"),
                                        QStringLiteral("_deps"),
                                        QStringLiteral(".git"),
                                        QStringLiteral(".cache") };
    return pruned.contains(name);
}

QString nativeTargetName(const QString& fileName)
{
#ifdef Q_OS_WIN
    const QFileInfo info { fileName };
    const QString suffix = info.suffix().toLower();
    if (suffix == QLatin1String("exe") || suffix == QLatin1String("com"))
    {
        return info.completeBaseName();
    }
#endif
    return fileName;
}

QString normalizedConfigurationId(const QString& value)
{
    QString id = value.trimmed().toLower();
    for (QChar& character : id)
    {
        if (!character.isLetterOrNumber() && character != QLatin1Char('-') && character != QLatin1Char('_'))
        {
            character = QLatin1Char('_');
        }
    }
    return id;
}

bool isKnownConfigurationSegment(const QString& value)
{
    const QString id = normalizedConfigurationId(value);
    return id == QLatin1String("debug") || id == QLatin1String("release") ||
           id == QLatin1String("relwithdebinfo") || id == QLatin1String("minsizerel");
}

QString canonicalPath(const QString& path)
{
    const QFileInfo info { path };
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

class ScanState
{
public:
    explicit ScanState(const SuBuildRequest& request) :
        request { request }
    {
    }

    QList<SuBuildArtifact> artifacts;
    QSet<QString> seenPaths;
    int entries { 0 };
    bool truncated { false };
    QString error;

    const SuBuildRequest& request;
};

void scanDirectory(ScanState& state, const QDir& directory, int depth, const QString& firstSegment)
{
    if (state.truncated || depth > MaxDepth)
    {
        return;
    }

    const QFileInfoList entries =
        directory.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                                QDir::Name | QDir::DirsFirst);
    for (const QFileInfo& entry : entries)
    {
        if (state.truncated)
        {
            return;
        }

        if (++state.entries > MaxEntries)
        {
            state.truncated = true;
            state.error = QStringLiteral("The build directory scan stopped after %1 entries.").arg(MaxEntries);
            return;
        }

        if (entry.isSymLink())
        {
            // A file symlink can point at a real artifact; a directory symlink would risk a
            // loop, so only files are followed.
            if (!entry.isFile())
            {
                continue;
            }
        }

        if (entry.isDir())
        {
            if (isPrunedDirectory(entry.fileName()))
            {
                continue;
            }
            scanDirectory(state, QDir { entry.absoluteFilePath() }, depth + 1,
                          firstSegment.isEmpty() ? entry.fileName() : firstSegment);
            continue;
        }

        if (!entry.isFile() || !entry.isExecutable())
        {
            continue;
        }

        const QString suffix = entry.suffix().toLower();
        if (suffix == QLatin1String("so") || suffix == QLatin1String("dylib") ||
            suffix == QLatin1String("a") || suffix == QLatin1String("lib") ||
            suffix == QLatin1String("dll") || suffix == QLatin1String("o") ||
            suffix == QLatin1String("obj") || suffix == QLatin1String("pdb") ||
            entry.fileName().contains(QLatin1String(".so.")))
        {
            continue;
        }

#ifdef Q_OS_WIN
        const QString suffix = entry.suffix().toLower();
        if (suffix != QLatin1String("exe") && suffix != QLatin1String("com"))
        {
            continue;
        }
#endif

        if (!SuBuildArtifactScanner::isNativeExecutable(entry.absoluteFilePath()))
        {
            continue;
        }

        const QString path = canonicalPath(entry.absoluteFilePath());
        if (state.seenPaths.contains(path))
        {
            continue;
        }
        state.seenPaths.insert(path);

        QString configurationId = normalizedConfigurationId(state.request.configuration.id);
        QString configurationLabel = state.request.configuration.displayName;
        if (configurationLabel.isEmpty())
        {
            configurationLabel = SuBuildArtifact::configurationLabelFor(configurationId,
                                                                       state.request.configuration.buildType);
        }

        // A multi-config generator puts Debug/Release/... directly below the configured build
        // directory. Prefer that segment when the first path component names a configuration.
        if (!firstSegment.isEmpty() && isKnownConfigurationSegment(firstSegment))
        {
            configurationId = normalizedConfigurationId(firstSegment);
            configurationLabel = SuBuildArtifact::configurationLabelFor(configurationId);
        }

        SuBuildArtifact artifact;
        artifact.projectName = state.request.projectName;
        artifact.targetName = nativeTargetName(entry.fileName());
        artifact.path = entry.absoluteFilePath();
        artifact.configurationId = configurationId;
        artifact.configurationLabel = configurationLabel;
        artifact.buildType = state.request.configuration.buildType;
        artifact.buildDirectory = state.request.configuration.buildDirectory;
        artifact.kind = SuBuildArtifactKind::Executable;
        artifact.size = entry.size();
        artifact.modifiedAt = entry.lastModified().toUTC();
        artifact.discovery = QStringLiteral("scan");

        state.artifacts.append(artifact);
    }
}

int configurationRank(const QString& id)
{
    const QString key = normalizedConfigurationId(id);
    if (key == QLatin1String("debug"))
    {
        return 0;
    }
    if (key == QLatin1String("release"))
    {
        return 1;
    }
    if (key == QLatin1String("relwithdebinfo"))
    {
        return 2;
    }
    if (key == QLatin1String("minsizerel"))
    {
        return 3;
    }
    return 100;
}

} // namespace

bool SuBuildArtifactScanner::isNativeExecutable(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return false;
    }

    const QByteArray head = file.read(4);
    if (head.startsWith(QByteArrayLiteral("\x7f"
                                          "ELF")))
    {
        return true;
    }
    if (head.startsWith(QByteArrayLiteral("MZ")))
    {
        return true;
    }

    // Mach-O: 32/64-bit, both byte orders, and the universal binary magic.
    if (head.size() == 4)
    {
        const auto value = static_cast<quint32>(static_cast<unsigned char>(head.at(0))) |
                           (static_cast<quint32>(static_cast<unsigned char>(head.at(1))) << 8) |
                           (static_cast<quint32>(static_cast<unsigned char>(head.at(2))) << 16) |
                           (static_cast<quint32>(static_cast<unsigned char>(head.at(3))) << 24);
        if (value == 0xfeedfaceU || value == 0xfeedfacfU || value == 0xcefaedfeU ||
            value == 0xcffaedfeU || value == 0xcafebabeU || value == 0xbebafecaU)
        {
            return true;
        }
    }

    return false;
}

QList<SuBuildArtifact> SuBuildArtifactScanner::scan(const SuBuildRequest& request, QString* error)
{
    QList<SuBuildArtifact> result;
    const QFileInfo buildDirectory { request.configuration.buildDirectory };
    if (!buildDirectory.isDir())
    {
        if (error)
        {
            error->clear();
        }
        return result;
    }

    ScanState state { request };
    scanDirectory(state, QDir { buildDirectory.absoluteFilePath() }, 0, {});
    sort(state.artifacts);
    if (error)
    {
        *error = state.error;
    }
    return state.artifacts;
}

void SuBuildArtifactScanner::sort(QList<SuBuildArtifact>& artifacts)
{
    std::sort(artifacts.begin(), artifacts.end(), [](const SuBuildArtifact& left, const SuBuildArtifact& right)
    {
        const int leftRank = configurationRank(left.configurationId);
        const int rightRank = configurationRank(right.configurationId);
        if (leftRank != rightRank)
        {
            return leftRank < rightRank;
        }
        const int configurationOrder =
            QString::compare(left.configurationId, right.configurationId, Qt::CaseInsensitive);
        if (configurationOrder != 0)
        {
            return configurationOrder < 0;
        }
        const int targetOrder = QString::compare(left.targetName, right.targetName, Qt::CaseInsensitive);
        if (targetOrder != 0)
        {
            return targetOrder < 0;
        }
        return QString::compare(left.path, right.path, Qt::CaseInsensitive) < 0;
    });
}

QT_END_NAMESPACE
