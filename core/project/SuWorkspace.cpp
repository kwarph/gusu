// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuWorkspace.h"
#include "SuWorkspacePaths.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>

QT_BEGIN_NAMESPACE

namespace
{

const QString GeneralGroup = QStringLiteral("General");
constexpr int MaxProjectNameLength { 128 };

QString writeError(const QString& filePath)
{
    return QStringLiteral("Cannot write the project file: %1").arg(filePath);
}

} // namespace

SuWorkspace::SuWorkspace(const QString& name) :
    mName { name }
{
    if (!SuWorkspacePaths::isValidName(name, nullptr))
    {
        return;
    }

    mPath = SuWorkspacePaths::pathFor(name);
    mProjectsPath = SuWorkspacePaths::projectsDirectory(name);
    const QFileInfo info { mPath };
    mValid = info.exists() && info.isDir();
}

bool SuWorkspace::isValid() const
{
    return mValid;
}

QString SuWorkspace::name() const
{
    return mName;
}

QString SuWorkspace::path() const
{
    return mPath;
}

QString SuWorkspace::projectFilePath(const QString& projectName) const
{
    return QDir { mProjectsPath }.filePath(projectName);
}

QList<SuWorkspaceProject> SuWorkspace::projects(QString* error) const
{
    QList<SuWorkspaceProject> result;

    if (!mValid)
    {
        if (error)
        {
            *error = QStringLiteral("The workspace directory does not exist: %1").arg(mPath);
        }
        return result;
    }

    QDir directory { mProjectsPath };
    const QStringList files = directory.entryList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& name : files)
    {
        if (name.startsWith(QLatin1Char('.')))
        {
            continue;
        }

        const QString filePath = directory.absoluteFilePath(name);
        QSettings settings { filePath, QSettings::IniFormat };

        // [General] is the written layout; the flat keys keep older workspaces opening.
        const QString location =
            settings.value(QStringLiteral("General/location"), settings.value(QStringLiteral("location"))).toString();
        if (location.isEmpty())
        {
            qWarning() << "SuWorkspace::projects(): not a project file:" << filePath;
            continue;
        }

        const QString type =
            settings.value(QStringLiteral("General/type"), settings.value(QStringLiteral("type"))).toString();
        if (type.isEmpty())
        {
            qWarning() << "SuWorkspace::projects(): project type is missing:" << filePath;
            continue;
        }

        SuWorkspaceProject project;
        project.type = type;
        project.name = name;
        project.location = location;
        project.settingsFile =
            settings.value(QStringLiteral("General/settingsFile"), settings.value(QStringLiteral("settingsFile")))
                .toString();
        project.opened =
            settings.value(QStringLiteral("General/opened"), settings.value(QStringLiteral("opened"), true)).toBool();
        result.append(project);
    }

    if (error)
    {
        error->clear();
    }
    return result;
}

bool SuWorkspace::writeProject(const QString& name,
                               const QString& type,
                               const QString& location,
                               const QString& settingsFile,
                               bool opened,
                               QString* error)
{
    if (!mValid)
    {
        if (error)
        {
            *error = QStringLiteral("The workspace directory does not exist: %1").arg(mPath);
        }
        return false;
    }

    if (!QDir {}.mkpath(mProjectsPath))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot create the workspace projects directory: %1").arg(mProjectsPath);
        }
        return false;
    }

    if (!isValidProjectName(name, error))
    {
        return false;
    }

    const QString filePath = projectFilePath(name);
    QSettings settings { filePath, QSettings::IniFormat };
    settings.beginGroup(GeneralGroup);
    settings.setValue(QStringLiteral("type"), type);
    settings.setValue(QStringLiteral("location"), location);
    if (settingsFile.isEmpty())
    {
        settings.remove(QStringLiteral("settingsFile"));
    }
    else
    {
        settings.setValue(QStringLiteral("settingsFile"), settingsFile);
    }
    settings.setValue(QStringLiteral("opened"), opened);
    settings.endGroup();
    settings.sync();

    if (settings.status() != QSettings::NoError)
    {
        if (error)
        {
            *error = writeError(filePath);
        }
        return false;
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuWorkspace::writeProject(
    const QString& name, const QString& type, const QString& location, bool opened, QString* error)
{
    // The old signature predates settingsFile. Keep the path already stored in the project
    // file instead of dropping it when a caller rewrites the metadata.
    const QSettings existing { projectFilePath(name), QSettings::IniFormat };
    const QString settingsFile =
        existing.value(QStringLiteral("General/settingsFile"), existing.value(QStringLiteral("settingsFile")))
            .toString();
    return writeProject(name, type, location, settingsFile, opened, error);
}

bool SuWorkspace::setProjectOpened(const QString& name, bool opened, QString* error)
{
    const QString filePath = projectFilePath(name);
    if (!QFileInfo::exists(filePath))
    {
        if (error)
        {
            *error = QStringLiteral("The project file does not exist: %1").arg(filePath);
        }
        return false;
    }

    QSettings settings { filePath, QSettings::IniFormat };
    settings.beginGroup(GeneralGroup);
    settings.setValue(QStringLiteral("opened"), opened);
    settings.endGroup();
    settings.sync();

    if (settings.status() != QSettings::NoError)
    {
        if (error)
        {
            *error = writeError(filePath);
        }
        return false;
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuWorkspace::removeProject(const QString& name, QString* error)
{
    const QString filePath = projectFilePath(name);
    if (!QFile::remove(filePath))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot remove the project file: %1").arg(filePath);
        }
        return false;
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuWorkspace::renameProject(const QString& oldName, const QString& newName, QString* error)
{
    if (oldName == newName)
    {
        if (error)
        {
            error->clear();
        }
        return false;
    }

    if (!isValidProjectName(newName, error))
    {
        return false;
    }

    const QString oldPath = projectFilePath(oldName);
    const QString newPath = projectFilePath(newName);
    if (!QFileInfo::exists(oldPath))
    {
        if (error)
        {
            *error = QStringLiteral("The project file does not exist: %1").arg(oldPath);
        }
        return false;
    }
    if (QFileInfo::exists(newPath))
    {
        if (error)
        {
            *error = QStringLiteral("The project file already exists: %1").arg(newPath);
        }
        return false;
    }
    if (!QFile::rename(oldPath, newPath))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot rename the project file: %1").arg(oldPath);
        }
        return false;
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuWorkspace::isValidProjectName(const QString& name, QString* error)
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
        return refuse(QStringLiteral("The project name is empty."));
    }
    if (name.size() > MaxProjectNameLength)
    {
        return refuse(QStringLiteral("The project name is too long."));
    }
    if (name == QLatin1String(".") || name == QLatin1String("..") || name.startsWith(QLatin1Char('.')))
    {
        return refuse(QStringLiteral("The project name must not start with '.'."));
    }
    for (const QChar character : name)
    {
        if (character == QLatin1Char('/') || character == QLatin1Char('\\') || character == QLatin1Char(':') ||
            character.category() == QChar::Other_Control)
        {
            return refuse(QStringLiteral("The project name must not contain path separators or control characters."));
        }
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

QT_END_NAMESPACE
