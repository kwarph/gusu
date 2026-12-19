// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildSettings.h"

#include "SuProject.h"
#include "SuProjectManager.h"

#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

namespace
{
QString workspaceKey(const QString& name)
{
    return QStringLiteral("gusu/build/%1").arg(name);
}

QString projectKey(const QString& name)
{
    return QStringLiteral("build/%1").arg(name);
}

QString configurationKey(const QString& configurationId, const QString& name)
{
    return QStringLiteral("build/configuration/%1/%2").arg(configurationId, name);
}

QVariant workspaceValue(const QString& name, const QVariant& fallback)
{
    return QcwSettings::get().value(workspaceKey(name), fallback);
}
} // namespace

int SuBuildSettings::defaultParallelJobs()
{
    return 0;
}

QStringList SuBuildSettings::defaultBuildArguments()
{
    return {};
}

bool SuBuildSettings::defaultSaveBeforeBuild()
{
    return true;
}

bool SuBuildSettings::defaultBuildBeforeRun()
{
    return true;
}

QVariant SuBuildSettings::scopedValue(const SuProject* project,
                                      const QString& projectKey,
                                      const QString& workspaceKey,
                                      const QVariant& fallback)
{
    const QVariant workspaceDefault = QcwSettings::get().value(workspaceKey, fallback);
    if (!project)
    {
        return workspaceDefault;
    }
    return project->settingValue(projectKey, workspaceDefault);
}

QString SuBuildSettings::toolPath(const SuProject* project, const QString& id)
{
    return scopedValue(project, QStringLiteral("tools/%1").arg(id), QStringLiteral("gusu/tools/%1").arg(id), {})
        .toString();
}

QVariant
SuBuildSettings::option(const SuProject* project, const QString& prefix, const QString& key, const QVariant& fallback)
{
    return scopedValue(project, QStringLiteral("%1/%2").arg(prefix, key), QStringLiteral("gusu/%1/%2").arg(prefix, key),
                       fallback);
}

QVariantMap
SuBuildSettings::options(const SuProject* project, const QString& prefix, const QList<SuBuildSettingField>& fields)
{
    QVariantMap values;
    for (const SuBuildSettingField& field : fields)
    {
        values.insert(field.key, option(project, prefix, field.key, field.defaultValue));
    }
    return values;
}

QVariant SuBuildSettings::value(const SuProject* project,
                                const QString& configurationId,
                                const QString& name,
                                const QVariant& fallback)
{
    const QVariant workspaceDefault = workspaceValue(name, fallback);
    if (!project)
    {
        return workspaceDefault;
    }

    const QVariant projectValue = project->settingValue(projectKey(name), workspaceDefault);
    if (configurationId.isEmpty())
    {
        return projectValue;
    }

    return project->settingValue(configurationKey(configurationId, name), projectValue);
}

bool SuBuildSettings::saveBeforeBuild(const SuProject* project)
{
    return value(project, {}, QStringLiteral("saveBeforeBuild"), defaultSaveBeforeBuild()).toBool();
}

bool SuBuildSettings::buildBeforeRun(const SuProject* project)
{
    return value(project, {}, QStringLiteral("buildBeforeRun"), defaultBuildBeforeRun()).toBool();
}

bool SuBuildSettings::buildBeforeRun(const QString& projectName)
{
    return buildBeforeRun(projectManager->getByName(projectName));
}

QT_END_NAMESPACE
