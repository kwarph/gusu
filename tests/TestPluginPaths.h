// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPluginLoader.h>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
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

/// The plugin target name without the platform's library prefix or suffix.
///
/// Callers may pass either the target name ("gsomething") or the historical Unix file name
/// ("libgsomething.so"). The latter is accepted so a ported test does not need a different
/// spelling on every platform; new code should pass the target name.
inline QString gusuTestPluginStem(const QString& nameOrFileName)
{
    QString stem = QFileInfo { nameOrFileName }.completeBaseName();
    if (stem.startsWith(QStringLiteral("lib")))
    {
        stem.remove(0, 3);
    }
    return stem;
}

/// The full path of @p nameOrFileName in the first plugin directory that carries it, or empty.
/// A file is matched by its plugin target stem, so libgsx.so, libgsx.dll and gsx.dll all
/// satisfy a request for gsx.
inline QString gusuTestPluginPath(const QString& nameOrFileName)
{
    const QString wantedStem = gusuTestPluginStem(nameOrFileName);
    for (const QString& directory : gusuTestPluginDirectories())
    {
        const QDir root { directory };
        const QString direct = root.filePath(nameOrFileName);
        if (QFileInfo::exists(direct))
        {
            return direct;
        }
        for (const QString& entry : root.entryList(QDir::Files))
        {
            if (QLibrary::isLibrary(entry) && gusuTestPluginStem(entry) == wantedStem)
            {
                return root.filePath(entry);
            }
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
