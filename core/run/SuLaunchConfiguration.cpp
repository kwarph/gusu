// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLaunchConfiguration.h"

#include "SuProject.h"

QT_BEGIN_NAMESPACE

namespace
{
/// A namespace per target; an empty target keeps one shared default entry.
QString targetGroup(const QString& targetName)
{
    const QString target = targetName.trimmed();
    return QStringLiteral("run/%1/").arg(target.isEmpty() ? QStringLiteral("default") : target);
}
} // namespace

SuLaunchConfiguration SuLaunchConfiguration::load(SuProject* project, const QString& targetName)
{
    SuLaunchConfiguration configuration;
    if (!project)
    {
        return configuration;
    }
    const QString group = targetGroup(targetName);
    configuration.arguments = project->settingValue(group + QStringLiteral("arguments")).toStringList();
    configuration.workingDirectory = project->settingValue(group + QStringLiteral("workingDirectory")).toString();
    suParseEnvironmentText(project->settingValue(group + QStringLiteral("environment")).toString(),
                           &configuration.environment);
    return configuration;
}

bool SuLaunchConfiguration::save(SuProject* project, const QString& targetName) const
{
    if (!project)
    {
        return false;
    }
    const QString group = targetGroup(targetName);
    bool saved = project->setSettingValue(group + QStringLiteral("arguments"), arguments);
    saved = project->setSettingValue(group + QStringLiteral("workingDirectory"), workingDirectory.trimmed()) && saved;
    saved = project->setSettingValue(group + QStringLiteral("environment"), suEnvironmentText(environment)) && saved;
    return saved;
}

QStringList suSplitArguments(const QString& text)
{
    // A small parser that is the exact inverse of suJoinArguments(): whitespace separates,
    // double quotes group, and backslash escapes the next character. QProcess::splitCommand()
    // does not round-trip escaped quotes, and the dialogs need a faithful text form.
    QStringList arguments;
    QString current;
    bool inQuotes = false;
    bool hasArgument = false;
    for (int index = 0; index < text.size(); ++index)
    {
        const QChar character = text.at(index);
        if (character == QLatin1Char { '\\' } && index + 1 < text.size())
        {
            current.append(text.at(++index));
            hasArgument = true;
            continue;
        }
        if (character == QLatin1Char { '"' })
        {
            inQuotes = !inQuotes;
            hasArgument = true;
            continue;
        }
        if (!inQuotes && character.isSpace())
        {
            if (hasArgument)
            {
                arguments.append(current);
                current.clear();
                hasArgument = false;
            }
            continue;
        }
        current.append(character);
        hasArgument = true;
    }
    if (hasArgument)
    {
        arguments.append(current);
    }
    return arguments;
}

QString suJoinArguments(const QStringList& arguments)
{
    QStringList formatted;
    for (const QString& argument : arguments)
    {
        if (argument.isEmpty() || argument.contains(QLatin1Char { ' ' }) || argument.contains(QLatin1Char { '"' }))
        {
            QString escaped = argument;
            escaped.replace(QLatin1Char { '"' }, QStringLiteral("\\\""));
            formatted.append(QStringLiteral("\"%1\"").arg(escaped));
        }
        else
        {
            formatted.append(argument);
        }
    }
    return formatted.join(QLatin1Char { ' ' });
}

QString suEnvironmentText(const QMap<QString, QString>& environment)
{
    QStringList lines;
    for (auto it = environment.cbegin(); it != environment.cend(); ++it)
    {
        lines.append(QStringLiteral("%1=%2").arg(it.key(), it.value()));
    }
    return lines.join(QLatin1Char { '\n' });
}

bool suParseEnvironmentText(const QString& text, QMap<QString, QString>* environment)
{
    environment->clear();
    for (const QString& raw : text.split(QLatin1Char { '\n' }))
    {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char { '#' }))
        {
            continue;
        }
        const int equal = line.indexOf(QLatin1Char { '=' });
        if (equal <= 0)
        {
            return false;
        }
        environment->insert(line.left(equal).trimmed(), line.mid(equal + 1));
    }
    return true;
}

QT_END_NAMESPACE
