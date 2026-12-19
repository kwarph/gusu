// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMesonIntrospect.h"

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

QString canonicalPath(const QString& path)
{
    const QFileInfo info { path };
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

QJsonArray readArray(const QString& buildDirectory, const QString& fileName)
{
    QFile file { QDir { buildDirectory }.filePath(QStringLiteral("meson-info/%1").arg(fileName)) };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    return document.isArray() ? document.array() : QJsonArray {};
}

QString absoluteArtifactPath(const QString& buildDirectory, const QString& value)
{
    const QFileInfo info { value };
    if (info.isAbsolute())
    {
        return info.absoluteFilePath();
    }
    return QDir { buildDirectory }.absoluteFilePath(value);
}

SuBuildArtifactKind kindForType(const QString& type)
{
    if (type == QLatin1String("executable"))
    {
        return SuBuildArtifactKind::Executable;
    }
    if (type == QLatin1String("shared library") || type == QLatin1String("shared module") ||
        type == QLatin1String("both libraries"))
    {
        return SuBuildArtifactKind::SharedLibrary;
    }
    if (type == QLatin1String("static library"))
    {
        return SuBuildArtifactKind::StaticLibrary;
    }
    return SuBuildArtifactKind::Other;
}

} // namespace

QList<SuBuildArtifact> SuMesonIntrospect::artifacts(const SuBuildRequest& request)
{
    QList<SuBuildArtifact> result;
    const QString buildDirectory = request.configuration.buildDirectory;
    if (buildDirectory.isEmpty())
    {
        return result;
    }

    QSet<QString> seen;
    const QJsonArray targets = readArray(buildDirectory, QStringLiteral("intro-targets.json"));
    for (const QJsonValue& value : targets)
    {
        const QJsonObject target = value.toObject();
        const QString type = target.value(QStringLiteral("type")).toString();
        const SuBuildArtifactKind kind = kindForType(type);
        if (kind == SuBuildArtifactKind::Other)
        {
            continue;
        }

        const QString targetName = target.value(QStringLiteral("name")).toString();
        const QJsonArray filenames = target.value(QStringLiteral("filename")).toArray();
        for (const QJsonValue& filenameValue : filenames)
        {
            const QString path = absoluteArtifactPath(buildDirectory, filenameValue.toString());
            const QFileInfo info { path };
            // Match CMake's artifact contract: only files that exist and are executable are
            // offered to Run/Debug. Static libraries are therefore not listed.
            if (!info.isFile() || !info.isExecutable())
            {
                continue;
            }

            const QString key = canonicalPath(path);
            if (seen.contains(key))
            {
                continue;
            }
            seen.insert(key);

            SuBuildArtifact artifact;
            artifact.projectName = request.projectName;
            artifact.targetName = targetName.isEmpty() ? info.completeBaseName() : targetName;
            artifact.path = info.absoluteFilePath();
            artifact.configurationId = request.configuration.id;
            artifact.configurationLabel =
                request.configuration.displayName.isEmpty() ?
                    SuBuildArtifact::configurationLabelFor(request.configuration.id, request.configuration.buildType) :
                    request.configuration.displayName;
            artifact.buildType = request.configuration.buildType;
            artifact.buildDirectory = buildDirectory;
            artifact.kind = kind;
            artifact.size = info.size();
            artifact.modifiedAt = info.lastModified().toUTC();
            artifact.discovery = QStringLiteral("meson-introspect");
            result.append(artifact);
        }
    }

    return result;
}

QHash<QString, QStringList> SuMesonIntrospect::testExecutables(const QString& buildDirectory)
{
    QHash<QString, QStringList> result;
    if (buildDirectory.isEmpty())
    {
        return result;
    }

    const QJsonArray tests = readArray(buildDirectory, QStringLiteral("intro-tests.json"));
    for (const QJsonValue& value : tests)
    {
        const QJsonObject test = value.toObject();
        const QString name = test.value(QStringLiteral("name")).toString();
        const QJsonArray command = test.value(QStringLiteral("cmd")).toArray();
        if (name.isEmpty() || command.isEmpty())
        {
            continue;
        }

        // A registered test that passes arguments is an application under test, not a test
        // executable (the same rule SuCmakeTestRegistry applies to CTest entries). Keeping the
        // main binary out of isTest lets the Executables view show it by default.
        if (command.size() != 1)
        {
            continue;
        }

        const QString executable = command.first().toString();
        if (executable.isEmpty())
        {
            continue;
        }

        const QFileInfo info { absoluteArtifactPath(buildDirectory, executable) };
        if (!info.isFile())
        {
            continue;
        }

        QStringList& names = result[canonicalPath(info.absoluteFilePath())];
        if (!names.contains(name))
        {
            names.append(name);
        }
    }
    return result;
}

QList<SuBuildTarget> SuMesonIntrospect::targets(const SuBuildRequest& request)
{
    QList<SuBuildTarget> result;
    if (request.configuration.buildDirectory.isEmpty())
    {
        return result;
    }
    const QJsonArray targets = readArray(request.configuration.buildDirectory, QStringLiteral("intro-targets.json"));
    for (const QJsonValue& value : targets)
    {
        const QJsonObject target = value.toObject();
        SuBuildTarget buildTarget;
        buildTarget.name = target.value(QStringLiteral("name")).toString();
        if (buildTarget.name.isEmpty())
        {
            continue;
        }
        buildTarget.kind = target.value(QStringLiteral("type")).toString();
        buildTarget.description = target.value(QStringLiteral("defined_in")).toString();
        result.append(buildTarget);
    }
    return result;
}

QMap<QString, QString> SuMesonIntrospect::hostCompilers(const QString& buildDirectory)
{
    QMap<QString, QString> result;
    if (buildDirectory.isEmpty())
    {
        return result;
    }

    QFile file { QDir { buildDirectory }.filePath(QStringLiteral("meson-info/intro-compilers.json")) };
    if (!file.open(QIODevice::ReadOnly))
    {
        return result;
    }

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject())
    {
        return result;
    }

    const QJsonObject host = document.object().value(QStringLiteral("host")).toObject();
    for (auto it = host.constBegin(); it != host.constEnd(); ++it)
    {
        const QJsonArray exelist = it.value().toObject().value(QStringLiteral("exelist")).toArray();
        if (!exelist.isEmpty())
        {
            result.insert(it.key(), exelist.first().toString());
        }
    }
    return result;
}

QT_END_NAMESPACE
