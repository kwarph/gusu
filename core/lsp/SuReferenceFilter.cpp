// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuReferenceFilter.h"

#include "SuBuildService.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"

#include <QDir>
#include <QSet>

QT_BEGIN_NAMESPACE

namespace
{
/// The testing override's directories.
QStringList& buildOutputOverride()
{
    static QStringList directories;
    return directories;
}

/// Whether the override was set at all: an empty override means "no build output to hide",
/// which is different from "ask the services".
bool& buildOutputOverridden()
{
    static bool overridden = false;
    return overridden;
}
} // namespace

QStringList SuReferenceFilter::buildOutputDirectories()
{
    if (buildOutputOverridden())
    {
        return buildOutputOverride();
    }

    QStringList directories;
    auto* build = SuServices::get<SuBuildService>();
    auto* projects = SuProjectManager::instance();
    if (!build || !projects)
    {
        return directories;
    }

    QSet<QString> seen;
    for (SuProject* project : projects->allProjects())
    {
        if (!project || !project->isOpened() || project->location().isEmpty())
        {
            continue;
        }

        const QString projectRoot = QDir::cleanPath(project->location());
        QString error;
        const QList<SuBuildConfiguration> configurations =
            build->configurationsForProject(project->name(), &error);
        if (!error.isEmpty())
        {
            continue;
        }

        for (const SuBuildConfiguration& configuration : configurations)
        {
            if (configuration.buildDirectory.isEmpty())
            {
                continue;
            }
            const QString directory = QDir::cleanPath(configuration.buildDirectory);
            // A configuration that builds in place has no separate output to hide.
            if (directory.isEmpty() || directory == projectRoot || seen.contains(directory))
            {
                continue;
            }
            seen.insert(directory);
            directories.append(directory);
        }
    }

    directories.sort();
    return directories;
}

QList<SuLocation> SuReferenceFilter::outsideDirectories(const QList<SuLocation>& locations,
                                                        const QStringList& excludedDirectories,
                                                        int* hidden)
{
    if (hidden)
    {
        *hidden = 0;
    }
    if (locations.isEmpty() || excludedDirectories.isEmpty())
    {
        return locations;
    }

    QStringList directories;
    directories.reserve(excludedDirectories.size());
    for (const QString& directory : excludedDirectories)
    {
        const QString clean = QDir::cleanPath(directory);
        if (!clean.isEmpty() && !directories.contains(clean))
        {
            directories.append(clean);
        }
    }
    if (directories.isEmpty())
    {
        return locations;
    }

    QList<SuLocation> kept;
    kept.reserve(locations.size());
    int dropped = 0;
    for (const SuLocation& location : locations)
    {
        const QString path = QDir::cleanPath(location.path);
        bool inside = false;
        for (const QString& directory : directories)
        {
            if (path == directory || path.startsWith(directory + QLatin1Char { '/' }))
            {
                inside = true;
                break;
            }
        }
        if (inside)
        {
            ++dropped;
            continue;
        }
        kept.append(location);
    }

    if (hidden)
    {
        *hidden = dropped;
    }
    return kept;
}

void SuReferenceFilter::setBuildOutputDirectoriesForTesting(const QStringList& directories)
{
    buildOutputOverridden() = true;
    buildOutputOverride() = directories;
}

QT_END_NAMESPACE
