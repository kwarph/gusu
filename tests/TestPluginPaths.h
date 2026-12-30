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
 * next to it, so a test keeps working when a plugin moves between buckets. Multi-config
 * generators put the library below a configuration subdirectory of the bucket;
 * GUSU_TEST_PLUGIN_CONFIG_DIR names that subdirectory. GUSU_APP_PLUGIN_DIR, when defined, adds
 * an explicit profile bucket for unusual layouts.
 */
#ifndef GUSU_TEST_PLUGIN_CONFIG_DIR
#define GUSU_TEST_PLUGIN_CONFIG_DIR ""
#endif

inline QStringList gusuTestPluginDirectories()
{
    QStringList directories;
    const QString configured = QStringLiteral(GUSU_PLUGIN_DIR);
    const QDir pluginRoot = QFileInfo { configured }.dir();
    const QStringList buckets {
        QStringLiteral("gusucommon"),
        QStringLiteral("gusucpp"),
        QStringLiteral("gusurust"),
        QStringLiteral("gusupython"),
    };
    const QString configDirectory = QStringLiteral(GUSU_TEST_PLUGIN_CONFIG_DIR);
    const auto appendDirectory = [&directories](const QString& directory)
    {
        if (!directory.isEmpty() && !directories.contains(directory))
        {
            directories.append(directory);
        }
    };
    for (const QString& bucket : buckets)
    {
        const QDir bucketDirectory { pluginRoot.filePath(bucket) };
        if (!QFileInfo::exists(bucketDirectory.path()))
        {
            continue;
        }
        if (!configDirectory.isEmpty())
        {
            const QString configPath = bucketDirectory.filePath(configDirectory);
            if (QFileInfo::exists(configPath))
            {
                appendDirectory(configPath);
                continue;
            }
        }
        appendDirectory(bucketDirectory.path());
    }
    appendDirectory(configured);
#ifdef GUSU_APP_PLUGIN_DIR
    const QString applicationDirectory = QStringLiteral(GUSU_APP_PLUGIN_DIR);
    if (!applicationDirectory.isEmpty())
    {
        if (!configDirectory.isEmpty())
        {
            const QString configPath = QDir { applicationDirectory }.filePath(configDirectory);
            if (QFileInfo::exists(configPath))
            {
                appendDirectory(configPath);
            }
        }
        appendDirectory(applicationDirectory);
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
