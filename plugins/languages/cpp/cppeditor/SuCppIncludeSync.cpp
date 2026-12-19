// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppIncludeSync.h"

#include "SuBuildService.h"
#include "SuCppIncludeUpdater.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"

#include <QDir>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

void SuCppIncludeSync::pathsMoved(const QString& oldPath, const QString& newPath)
{
    if (!QFileInfo { newPath }.isFile() || !SuCppIncludeUpdater::isHeaderPath(newPath))
    {
        return;
    }

    auto* manager = SuProjectManager::instance();
    if (!manager)
    {
        return;
    }

    QStringList roots;
    QStringList excluded;
    auto* build = SuServices::get<SuBuildService>();
    const QString movedOld = QDir::cleanPath(QFileInfo { oldPath }.absoluteFilePath());
    const QString movedNew = QDir::cleanPath(QFileInfo { newPath }.absoluteFilePath());
    const QStringList names = manager->allProjects().keys();
    for (const QString& name : names)
    {
        SuProject* project = manager->allProjects().value(name);
        if (!project || project->location().isEmpty())
        {
            continue;
        }
        const QString root = QDir::cleanPath(QFileInfo { project->location() }.absoluteFilePath());
        const bool ownsMovedFile =
            movedOld == root || movedOld.startsWith(root + QLatin1Char { '/' }) || movedNew == root
            || movedNew.startsWith(root + QLatin1Char { '/' });
        if (!project->isOpened() && !ownsMovedFile)
        {
            continue;
        }
        if (!roots.contains(root))
        {
            roots.append(root);
        }
        if (!build)
        {
            continue;
        }
        QString error;
        const QList<SuBuildConfiguration> configurations = build->configurationsForProject(project->name(), &error);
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
            if (directory != root && !excluded.contains(directory))
            {
                excluded.append(directory);
            }
        }
    }

    if (!roots.isEmpty())
    {
        SuCppIncludeUpdater::rewriteHeader(roots, excluded, oldPath, newPath);
    }
}

QT_END_NAMESPACE
