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
 * The profile-neutral plugins live in gusucommon; a test that also loads plugins of one IDE
 * profile adds that profile's bucket through GUSU_APP_PLUGIN_DIR.
 */
inline QStringList gusuTestPluginDirectories()
{
    QStringList directories { QStringLiteral(GUSU_PLUGIN_DIR) };
    const QString applicationDirectory = QStringLiteral(GUSU_APP_PLUGIN_DIR);
    if (!applicationDirectory.isEmpty() && !directories.contains(applicationDirectory))
    {
        directories.append(applicationDirectory);
    }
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
