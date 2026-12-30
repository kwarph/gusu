// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonRunConfiguration.h"

#include "SuProject.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

QT_BEGIN_NAMESPACE

namespace
{
QString kindKey(SuPythonRunTargetKind kind)
{
    return kind == SuPythonRunTargetKind::Module ? QStringLiteral("module") : QStringLiteral("script");
}

SuPythonRunTargetKind kindFromKey(const QString& key)
{
    return key == QLatin1String("module") ? SuPythonRunTargetKind::Module : SuPythonRunTargetKind::Script;
}
} // namespace

QString SuPythonRunConfiguration::targetText() const
{
    return isScript() ? scriptPath : moduleName;
}

QString SuPythonRunConfiguration::displayName() const
{
    return name.trimmed().isEmpty() ? targetText() : name.trimmed();
}

bool SuPythonRunConfiguration::isValid(QString* error) const
{
    const auto fail = [error](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        return false;
    };

    if (isScript())
    {
        if (scriptPath.trimmed().isEmpty())
        {
            return fail(tr("The script path is empty."));
        }
        if (!QFileInfo { scriptPath }.isFile())
        {
            return fail(tr("The script does not exist: %1").arg(scriptPath));
        }
    }
    else if (moduleName.trimmed().isEmpty())
    {
        return fail(tr("The module name is empty."));
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

QJsonObject SuPythonRunConfiguration::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("name"), name);
    object.insert(QStringLiteral("kind"), kindKey(kind));
    object.insert(QStringLiteral("scriptPath"), scriptPath);
    object.insert(QStringLiteral("moduleName"), moduleName);
    object.insert(QStringLiteral("interpreterId"), interpreterId);
    object.insert(QStringLiteral("arguments"), QJsonArray::fromStringList(arguments));
    object.insert(QStringLiteral("workingDirectory"), workingDirectory);
    QJsonObject environmentObject;
    for (auto it = environment.cbegin(); it != environment.cend(); ++it)
    {
        environmentObject.insert(it.key(), it.value());
    }
    object.insert(QStringLiteral("environment"), environmentObject);
    return object;
}

SuPythonRunConfiguration SuPythonRunConfiguration::fromJson(const QJsonObject& object)
{
    SuPythonRunConfiguration configuration;
    configuration.id = object.value(QStringLiteral("id")).toString();
    configuration.name = object.value(QStringLiteral("name")).toString();
    configuration.kind = kindFromKey(object.value(QStringLiteral("kind")).toString());
    configuration.scriptPath = object.value(QStringLiteral("scriptPath")).toString();
    configuration.moduleName = object.value(QStringLiteral("moduleName")).toString();
    configuration.interpreterId = object.value(QStringLiteral("interpreterId")).toString();
    for (const QJsonValue& value : object.value(QStringLiteral("arguments")).toArray())
    {
        configuration.arguments.append(value.toString());
    }
    configuration.workingDirectory = object.value(QStringLiteral("workingDirectory")).toString();
    const QJsonObject environmentObject = object.value(QStringLiteral("environment")).toObject();
    for (auto it = environmentObject.constBegin(); it != environmentObject.constEnd(); ++it)
    {
        configuration.environment.insert(it.key(), it.value().toString());
    }
    return configuration;
}

QList<SuPythonRunConfiguration> pythonRunConfigurationsFromJson(const QString& json)
{
    QList<SuPythonRunConfiguration> configurations;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    for (const QJsonValue& value : document.array())
    {
        if (value.isObject())
        {
            configurations.append(SuPythonRunConfiguration::fromJson(value.toObject()));
        }
    }
    return configurations;
}

QString pythonRunConfigurationsToJson(const QList<SuPythonRunConfiguration>& configurations)
{
    QJsonArray array;
    for (const SuPythonRunConfiguration& configuration : configurations)
    {
        array.append(configuration.toJson());
    }
    return QString::fromUtf8(QJsonDocument { array }.toJson(QJsonDocument::Compact));
}

QString SuPythonRunConfigurationStore::settingsKey()
{
    return QStringLiteral("run/python/configurations");
}

QList<SuPythonRunConfiguration> SuPythonRunConfigurationStore::configurations(SuProject* project)
{
    if (!project)
    {
        return {};
    }
    return pythonRunConfigurationsFromJson(project->settingValue(settingsKey()).toString());
}

SuPythonRunConfiguration SuPythonRunConfigurationStore::configuration(SuProject* project, const QString& id)
{
    for (const SuPythonRunConfiguration& configuration : configurations(project))
    {
        if (configuration.id == id)
        {
            return configuration;
        }
    }
    return {};
}

bool SuPythonRunConfigurationStore::put(SuProject* project, SuPythonRunConfiguration* configuration)
{
    if (!project || !configuration)
    {
        return false;
    }

    SuPythonRunConfiguration stored = *configuration;
    if (stored.id.trimmed().isEmpty())
    {
        stored.id = newId();
    }

    QList<SuPythonRunConfiguration> configurations = SuPythonRunConfigurationStore::configurations(project);
    bool replaced = false;
    for (SuPythonRunConfiguration& existing : configurations)
    {
        if (existing.id == stored.id)
        {
            existing = stored;
            replaced = true;
            break;
        }
    }
    if (!replaced)
    {
        configurations.append(stored);
    }

    if (!project->setSettingValue(settingsKey(), pythonRunConfigurationsToJson(configurations)))
    {
        return false;
    }
    *configuration = stored;
    return true;
}

bool SuPythonRunConfigurationStore::remove(SuProject* project, const QString& id)
{
    if (!project || id.isEmpty())
    {
        return false;
    }

    QList<SuPythonRunConfiguration> configurations = SuPythonRunConfigurationStore::configurations(project);
    const qsizetype removed = configurations.removeIf([&id](const SuPythonRunConfiguration& configuration)
    {
        return configuration.id == id;
    });
    if (removed == 0)
    {
        return true;
    }
    return project->setSettingValue(settingsKey(), pythonRunConfigurationsToJson(configurations));
}

QString SuPythonRunConfigurationStore::newId()
{
    return QStringLiteral("python-run/%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
}

QT_END_NAMESPACE
