// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildSteps.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

QT_BEGIN_NAMESPACE

namespace
{
QStringList stringListFromJson(const QJsonArray& array)
{
    QStringList values;
    for (const QJsonValue& value : array)
    {
        values.append(value.toString());
    }
    return values;
}

QJsonArray jsonFromStringList(const QStringList& values)
{
    QJsonArray array;
    for (const QString& value : values)
    {
        array.append(value);
    }
    return array;
}

QMap<QString, QString> environmentFromJson(const QJsonObject& object)
{
    QMap<QString, QString> environment;
    for (auto it = object.begin(); it != object.end(); ++it)
    {
        environment.insert(it.key(), it.value().toString());
    }
    return environment;
}

QJsonObject jsonFromEnvironment(const QMap<QString, QString>& environment)
{
    QJsonObject object;
    for (auto it = environment.cbegin(); it != environment.cend(); ++it)
    {
        object.insert(it.key(), it.value());
    }
    return object;
}

QJsonArray stepsToJson(const QList<SuBuildStep>& steps)
{
    QJsonArray array;
    for (const SuBuildStep& step : steps)
    {
        QJsonObject object;
        const bool system = step.kind == SuBuildStepKind::System;
        object.insert(QStringLiteral("kind"), system ? QStringLiteral("system") : QStringLiteral("command"));
        object.insert(QStringLiteral("enabled"), step.enabled);
        if (!step.name.isEmpty())
        {
            object.insert(QStringLiteral("name"), step.name);
        }
        if (!system)
        {
            object.insert(QStringLiteral("program"), step.program);
            if (!step.arguments.isEmpty())
            {
                object.insert(QStringLiteral("arguments"), jsonFromStringList(step.arguments));
            }
            if (!step.workingDirectory.isEmpty())
            {
                object.insert(QStringLiteral("workingDirectory"), step.workingDirectory);
            }
            if (!step.environment.isEmpty())
            {
                object.insert(QStringLiteral("environment"), jsonFromEnvironment(step.environment));
            }
        }
        array.append(object);
    }
    return array;
}

QList<SuBuildStep> stepsFromJson(const QJsonArray& array)
{
    QList<SuBuildStep> steps;
    for (const QJsonValue& value : array)
    {
        if (!value.isObject())
        {
            continue;
        }
        const QJsonObject object = value.toObject();
        SuBuildStep step;
        step.kind = object.value(QStringLiteral("kind")).toString() == QLatin1String("system") ?
                        SuBuildStepKind::System :
                        SuBuildStepKind::Command;
        step.enabled = object.value(QStringLiteral("enabled")).toBool(true);
        step.name = object.value(QStringLiteral("name")).toString();
        step.program = object.value(QStringLiteral("program")).toString();
        step.arguments = stringListFromJson(object.value(QStringLiteral("arguments")).toArray());
        step.workingDirectory = object.value(QStringLiteral("workingDirectory")).toString();
        step.environment = environmentFromJson(object.value(QStringLiteral("environment")).toObject());
        steps.append(step);
    }
    return steps;
}

/// One list from a JSON object field; a missing or non-array field keeps the default list.
QList<SuBuildStep> listFromJson(const QJsonObject& object, const QString& key, const QList<SuBuildStep>& fallback)
{
    const QJsonValue value = object.value(key);
    if (!value.isArray())
    {
        return fallback;
    }
    return stepsFromJson(value.toArray());
}
} // namespace

SuBuildSteps suDefaultBuildSteps()
{
    SuBuildStep system;
    system.kind = SuBuildStepKind::System;
    SuBuildSteps steps;
    steps.configure = { system };
    steps.build = { system };
    steps.install = { system };
    steps.clean = { system };
    return steps;
}

SuBuildSteps suBuildStepsFromJson(const QString& json)
{
    const QString trimmed = json.trimmed();
    const SuBuildSteps defaults = suDefaultBuildSteps();
    if (trimmed.isEmpty())
    {
        return defaults;
    }

    const QJsonDocument document = QJsonDocument::fromJson(trimmed.toUtf8());
    if (document.isArray())
    {
        // The first gusu format was one bare array for the build steps.
        SuBuildSteps legacy = defaults;
        legacy.build = stepsFromJson(document.array());
        return legacy;
    }
    if (!document.isObject())
    {
        return defaults;
    }

    const QJsonObject object = document.object();
    SuBuildSteps steps;
    steps.configure = listFromJson(object, QStringLiteral("configure"), defaults.configure);
    steps.build = listFromJson(object, QStringLiteral("build"), defaults.build);
    steps.install = listFromJson(object, QStringLiteral("install"), defaults.install);
    steps.clean = listFromJson(object, QStringLiteral("clean"), defaults.clean);
    return steps;
}

QString suBuildStepsToJson(const SuBuildSteps& steps)
{
    QJsonObject object;
    object.insert(QStringLiteral("configure"), stepsToJson(steps.configure));
    object.insert(QStringLiteral("build"), stepsToJson(steps.build));
    object.insert(QStringLiteral("install"), stepsToJson(steps.install));
    object.insert(QStringLiteral("clean"), stepsToJson(steps.clean));
    return QString::fromUtf8(QJsonDocument { object }.toJson(QJsonDocument::Compact));
}

QList<SuBuildStep>& suStepsForAction(SuBuildSteps& steps, SuBuildAction action)
{
    switch (action)
    {
    case SuBuildAction::Configure:
        return steps.configure;
    case SuBuildAction::Install:
        return steps.install;
    case SuBuildAction::Clean:
        return steps.clean;
    case SuBuildAction::Build:
    case SuBuildAction::Rebuild:
        break;
    }
    return steps.build;
}

const QList<SuBuildStep>& suStepsForAction(const SuBuildSteps& steps, SuBuildAction action)
{
    return suStepsForAction(const_cast<SuBuildSteps&>(steps), action);
}

QString suBuildStepSummary(const SuBuildStep& step)
{
    if (step.kind == SuBuildStepKind::System)
    {
        return QStringLiteral("Build");
    }
    const QString program = step.program.isEmpty() ? QStringLiteral("(no command)") : step.program;
    return step.arguments.isEmpty() ? program :
                                      QStringLiteral("%1 %2").arg(program, step.arguments.join(QLatin1Char { ' ' }));
}

QT_END_NAMESPACE
