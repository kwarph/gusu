// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCmakeFileApi.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

QT_BEGIN_NAMESPACE

namespace
{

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

QString canonicalPath(const QString& path)
{
    const QFileInfo info { path };
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

SuBuildArtifactKind kindForType(const QString& type)
{
    if (type == QLatin1String("EXECUTABLE"))
    {
        return SuBuildArtifactKind::Executable;
    }
    if (type == QLatin1String("SHARED_LIBRARY") || type == QLatin1String("MODULE_LIBRARY"))
    {
        return SuBuildArtifactKind::SharedLibrary;
    }
    if (type == QLatin1String("STATIC_LIBRARY") || type == QLatin1String("OBJECT_LIBRARY"))
    {
        return SuBuildArtifactKind::StaticLibrary;
    }
    return SuBuildArtifactKind::Other;
}

/// Executables and shared libraries are the runnable/loadable artifacts the IDE cares about.
/// QFileInfo::isExecutable() covers the former on every platform, but on Windows .dll files do
/// not have an executable bit; accept the shared-library file names explicitly while keeping
/// static libraries, import libraries and object files out of the artifact list.
bool isRunnableArtifact(const QFileInfo& info, SuBuildArtifactKind kind)
{
    if (!info.isFile())
    {
        return false;
    }
    if (info.isExecutable())
    {
        return true;
    }
    if (kind != SuBuildArtifactKind::SharedLibrary)
    {
        return false;
    }
    const QString name = info.fileName().toLower();
    return name.endsWith(QStringLiteral(".dll")) || name.endsWith(QStringLiteral(".so")) ||
           name.contains(QStringLiteral(".so.")) || name.endsWith(QStringLiteral(".dylib"));
}

QString newestReply(const QDir& replyDirectory, const QString& pattern)
{
    const QFileInfoList entries = replyDirectory.entryInfoList({ pattern }, QDir::Files, QDir::Time);
    return entries.isEmpty() ? QString {} : entries.first().absoluteFilePath();
}

QJsonObject readObject(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    return document.isObject() ? document.object() : QJsonObject {};
}

void appendArtifacts(const SuBuildRequest& request,
                     const QString& configurationId,
                     const QString& configurationLabel,
                     const QString& buildType,
                     const QString& buildDirectory,
                     const QJsonObject& target,
                     QList<SuBuildArtifact>* artifacts,
                     QSet<QString>* seen)
{
    const QString type = target.value(QStringLiteral("type")).toString();
    const SuBuildArtifactKind kind = kindForType(type);
    if (kind == SuBuildArtifactKind::Other)
    {
        return;
    }

    const QString targetName = target.value(QStringLiteral("name")).toString();
    const QJsonArray paths = target.value(QStringLiteral("artifacts")).toArray();
    for (const QJsonValue& value : paths)
    {
        const QString relativePath = value.toObject().value(QStringLiteral("path")).toString();
        if (relativePath.isEmpty())
        {
            continue;
        }

        const QString path = QDir { buildDirectory }.absoluteFilePath(relativePath);
        const QFileInfo info { path };
        if (!isRunnableArtifact(info, kind))
        {
            continue;
        }

        const QString key = configurationId + QLatin1Char('\n') + canonicalPath(path);
        if (seen->contains(key))
        {
            continue;
        }
        seen->insert(key);

        SuBuildArtifact artifact;
        artifact.projectName = request.projectName;
        artifact.targetName = targetName.isEmpty() ? info.completeBaseName() : targetName;
        artifact.path = info.absoluteFilePath();
        artifact.configurationId = configurationId;
        artifact.configurationLabel = configurationLabel;
        artifact.buildType = buildType;
        artifact.buildDirectory = buildDirectory;
        artifact.kind = kind;
        artifact.size = info.size();
        artifact.modifiedAt = info.lastModified().toUTC();
        artifact.discovery = QStringLiteral("cmake-file-api");
        artifacts->append(artifact);
    }
}

} // namespace

bool SuCmakeFileApi::writeQuery(const QString& buildDirectory, QString* error)
{
    const QString queryDirectory = QDir { buildDirectory }.filePath(QStringLiteral(".cmake/api/v1/query/client-gusu"));
    if (!QDir {}.mkpath(queryDirectory))
    {
        if (error)
        {
            *error = QStringLiteral("The CMake File API query directory could not be created: %1").arg(queryDirectory);
        }
        return false;
    }

    const QByteArray content = QByteArrayLiteral("{\"requests\":[{\"kind\":\"codemodel\",\"version\":2}]}");
    const QString queryPath = QDir { queryDirectory }.filePath(QStringLiteral("query.json"));
    QFile existing { queryPath };
    if (existing.open(QIODevice::ReadOnly) && existing.readAll() == content)
    {
        if (error)
        {
            error->clear();
        }
        return true;
    }
    existing.close();

    QFile query { queryPath };
    if (!query.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        if (error)
        {
            *error = QStringLiteral("The CMake File API query could not be written: %1").arg(queryPath);
        }
        return false;
    }
    if (query.write(content) != content.size())
    {
        if (error)
        {
            *error = QStringLiteral("The CMake File API query could not be written completely: %1").arg(queryPath);
        }
        return false;
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

QList<SuBuildArtifact> SuCmakeFileApi::artifacts(const SuBuildRequest& request)
{
    QList<SuBuildArtifact> result;
    const QDir replyDirectory { QDir { request.configuration.buildDirectory }.filePath(QStringLiteral(".cmake/api/v1/reply")) };
    if (!replyDirectory.exists())
    {
        return result;
    }

    const QString codemodelFile = newestReply(replyDirectory, QStringLiteral("codemodel-v2-*.json"));
    if (codemodelFile.isEmpty())
    {
        return result;
    }

    const QJsonObject codemodel = readObject(codemodelFile);
    const QJsonArray configurations = codemodel.value(QStringLiteral("configurations")).toArray();
    QSet<QString> seen;

    const auto appendConfiguration = [&](const QJsonObject& configuration)
    {
        const QString name = configuration.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
        {
            return;
        }

        const QString configurationId = normalizedConfigurationId(name);
        const QString configurationLabel = SuBuildArtifact::configurationLabelFor(configurationId, name);
        const QJsonArray targets = configuration.value(QStringLiteral("targets")).toArray();
        for (const QJsonValue& targetValue : targets)
        {
            const QString targetFile = targetValue.toObject().value(QStringLiteral("jsonFile")).toString();
            if (targetFile.isEmpty())
            {
                continue;
            }

            const QJsonObject target = readObject(replyDirectory.filePath(targetFile));
            appendArtifacts(request, configurationId, configurationLabel, name,
                            request.configuration.buildDirectory, target, &result, &seen);
        }
    };

    for (const QJsonValue& configuration : configurations)
    {
        appendConfiguration(configuration.toObject());
    }

    // A single-config generator can leave the configuration list empty in older replies; use
    // the request's configuration as the last resort.
    if (result.isEmpty() && configurations.isEmpty())
    {
        appendConfiguration(QJsonObject {
            { QStringLiteral("name"), request.configuration.buildType.isEmpty() ?
                                          request.configuration.displayName :
                                          request.configuration.buildType }
        });
    }

    return result;
}

QT_END_NAMESPACE
