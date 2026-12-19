// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuWorkspacePaths.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

QT_BEGIN_NAMESPACE

namespace
{

constexpr int MaxWorkspaceNameLength { 64 };
constexpr QLatin1String ProjectsDirectory { "projects" };
constexpr QLatin1String WorkspaceMarker { ".workspace" };
constexpr QLatin1String LegacyWorkspacesDirectory { "workspaces" };
constexpr QLatin1String PerspectivesDirectory { "perspectives" };
constexpr QLatin1String MetadataDirectory { ".workspace" };
constexpr QLatin1String ProjectSettingsDirectory { "project-settings" };

} // namespace

QString SuWorkspacePaths::baseDirectory()
{
    QString root = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (root.isEmpty())
    {
        root = QDir::homePath() + QStringLiteral("/.config/gusu");
    }
    return QDir { root }.absolutePath();
}

QString SuWorkspacePaths::pathFor(const QString& name)
{
    return QDir { baseDirectory() }.filePath(name);
}

QString SuWorkspacePaths::projectsDirectory(const QString& name)
{
    return QDir { pathFor(name) }.filePath(ProjectsDirectory);
}

QString SuWorkspacePaths::metadataDirectory(const QString& name)
{
    return QDir { pathFor(name) }.filePath(MetadataDirectory);
}

QString SuWorkspacePaths::projectSettingsDirectory(const QString& name)
{
    return QDir { metadataDirectory(name) }.filePath(ProjectSettingsDirectory);
}

QStringList SuWorkspacePaths::list()
{
    QDir directory { baseDirectory() };
    if (!directory.exists())
    {
        return {};
    }

    QStringList names;
    const QStringList entries = directory.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& entry : entries)
    {
        if (entry.startsWith(QLatin1Char('.')) || entry == LegacyWorkspacesDirectory || entry == PerspectivesDirectory)
        {
            continue;
        }

        // Only directories with a workspace marker are workspaces. Other directories under the
        // application configuration root belong to QCW (for example the legacy perspectives
        // directory) or to unrelated tooling and must not appear in the workspace chooser.
        if (QDir { directory.filePath(entry) }.exists(WorkspaceMarker))
        {
            names.append(entry);
        }
    }

    return names;
}

bool SuWorkspacePaths::isValidName(const QString& name, QString* error)
{
    const auto refuse = [error](const QString& reason)
    {
        if (error)
        {
            *error = reason;
        }
        return false;
    };

    if (name.isEmpty())
    {
        return refuse(QStringLiteral("The workspace name is empty."));
    }

    if (name.size() > MaxWorkspaceNameLength)
    {
        return refuse(QStringLiteral("The workspace name is too long."));
    }

    if (name == QLatin1String(".") || name == QLatin1String(".."))
    {
        return refuse(QStringLiteral("The workspace name must not be '.' or '..'."));
    }

    if (name.startsWith(QLatin1Char('.')))
    {
        return refuse(QStringLiteral("The workspace name must not start with '.'."));
    }

    if (name == LegacyWorkspacesDirectory || name == PerspectivesDirectory)
    {
        return refuse(QStringLiteral("The workspace name '%1' is reserved.").arg(name));
    }

    for (const QChar character : name)
    {
        if (character == QLatin1Char('/') || character == QLatin1Char('\\') || character == QLatin1Char(':') ||
            character.category() == QChar::Other_Control || character.isSpace())
        {
            return refuse(
                QStringLiteral("The workspace name must not contain path separators, spaces or control characters."));
        }
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuWorkspacePaths::ensure(const QString& name, QString* error)
{
    if (!isValidName(name, error))
    {
        return false;
    }

    const QString workspacePath = pathFor(name);
    const QDir workspaceDirectory { workspacePath };
    if (workspaceDirectory.exists() && !workspaceDirectory.exists(MetadataDirectory))
    {
        if (error)
        {
            *error = QStringLiteral("The directory exists but is not a gusu workspace: %1").arg(workspacePath);
        }
        return false;
    }

    if (!QDir {}.mkpath(workspacePath))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot create the workspace directory: %1").arg(workspacePath);
        }
        return false;
    }

    const QString projectsPath = projectsDirectory(name);
    if (!QDir {}.mkpath(projectsPath))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot create the workspace projects directory: %1").arg(projectsPath);
        }
        return false;
    }

    const QString metadataPath = metadataDirectory(name);
    if (!QDir {}.mkpath(metadataPath))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot create the workspace metadata directory: %1").arg(metadataPath);
        }
        return false;
    }

    const QFileInfo metadataInfo { metadataPath };
    if (!metadataInfo.isWritable())
    {
        if (error)
        {
            *error = QStringLiteral("The workspace is not writable: %1").arg(workspacePath);
        }
        return false;
    }

    // Projects whose directory is not writable keep their settings here. Create the directory
    // with the rest of the workspace so a read-only project can always fall back to it.
    const QString projectSettingsPath = projectSettingsDirectory(name);
    if (!QDir {}.mkpath(projectSettingsPath))
    {
        if (error)
        {
            *error =
                QStringLiteral("Cannot create the workspace project settings directory: %1").arg(projectSettingsPath);
        }
        return false;
    }

    const QFileInfo projectSettingsInfo { projectSettingsPath };
    if (!projectSettingsInfo.isWritable())
    {
        if (error)
        {
            *error =
                QStringLiteral("The workspace project settings directory is not writable: %1").arg(projectSettingsPath);
        }
        return false;
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

QT_END_NAMESPACE
