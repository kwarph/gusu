// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPluginLoader.h>
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QStringList>

/**
 * @brief The plugin directories a component test searches.
 *
 * The build tree keeps every bucket under one plugins root: gusucommon for profile-neutral
 * plugins and gusucpp/gusurust for the IDE profiles. GUSU_PLUGIN_DIR identifies that root
 * (conventionally through the gusucommon bucket); the helper searches every bucket that exists
 * next to it, so a test keeps working when a plugin moves between buckets. GUSU_APP_PLUGIN_DIR,
 * when defined, adds an explicit profile bucket for unusual layouts.
 */
inline QStringList gusuTestPluginDirectories()
{
    QStringList directories;
    const QString configured = QStringLiteral(GUSU_PLUGIN_DIR);
    const QDir pluginRoot = QFileInfo { configured }.dir();
    const QStringList buckets {
        QStringLiteral("gusucommon"),
        QStringLiteral("gusucpp"),
        QStringLiteral("gusurust"),
    };
    for (const QString& bucket : buckets)
    {
        const QString directory = pluginRoot.filePath(bucket);
        if (QFileInfo::exists(directory) && !directories.contains(directory))
        {
            directories.append(directory);
        }
    }
    if (!directories.contains(configured))
    {
        directories.append(configured);
    }
#ifdef GUSU_APP_PLUGIN_DIR
    const QString applicationDirectory = QStringLiteral(GUSU_APP_PLUGIN_DIR);
    if (!applicationDirectory.isEmpty() && !directories.contains(applicationDirectory))
    {
        directories.append(applicationDirectory);
    }
#endif
    return directories;
}

/// The full path of @p fileName in the first plugin directory that carries it, or empty.
inline QString gusuTestPluginPath(const QString& fileName)
{
    for (const QString& directory : gusuTestPluginDirectories())
    {
        const QString path = QDir { directory }.filePath(fileName);
        if (QFileInfo::exists(path))
        {
            return path;
        }
    }
    return {};
}

/// Loads @p fileName from the first plugin directory that carries it.
inline bool loadGusuTestPlugin(const QString& fileName)
{
    const QString path = gusuTestPluginPath(fileName);
    return !path.isEmpty() && QcwPluginLoader::loadPlugin(path);
}
