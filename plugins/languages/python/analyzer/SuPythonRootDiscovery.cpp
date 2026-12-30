// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonRootDiscovery.h"

#include <QDir>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{
const QStringList& rootMarkers()
{
    static const QStringList markers {
        QStringLiteral("pyproject.toml"),   QStringLiteral("setup.py"),   QStringLiteral("setup.cfg"),
        QStringLiteral("requirements.txt"), QStringLiteral("Pipfile"),    QStringLiteral("poetry.lock"),
        QStringLiteral("uv.lock"),          QStringLiteral("hatch.toml"),
    };
    return markers;
}

QString normalized(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }
    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

bool isUnder(const QString& path, const QString& directory)
{
    if (path.isEmpty() || directory.isEmpty())
    {
        return false;
    }
    if (path == directory)
    {
        return true;
    }
    if (directory == QStringLiteral("/"))
    {
        return path.startsWith(QLatin1Char { '/' });
    }
    return path.startsWith(directory + QLatin1Char { '/' });
}

bool isMarkerDirectory(const QDir& directory)
{
    if (QFileInfo { directory.filePath(QStringLiteral(".git")) }.exists())
    {
        return true;
    }
    for (const QString& marker : rootMarkers())
    {
        if (QFileInfo { directory.filePath(marker) }.isFile())
        {
            return true;
        }
    }
    return false;
}
} // namespace

SuLspRoot SuPythonRootDiscovery::discover(const QString& filePath, const QList<SuLspProject>& projects)
{
    const QString absoluteFile = normalized(filePath);
    if (absoluteFile.isEmpty())
    {
        return {};
    }

    QString projectName;
    QString boundary;
    for (const SuLspProject& project : projects)
    {
        const QString location = normalized(project.location);
        if (!isUnder(absoluteFile, location))
        {
            continue;
        }
        if (boundary.isEmpty() || location.size() > boundary.size())
        {
            boundary = location;
            projectName = project.name;
        }
    }

    QDir directory = QFileInfo { absoluteFile }.absoluteDir();
    for (;;)
    {
        if (isMarkerDirectory(directory))
        {
            return { directory.absolutePath(), {}, projectName };
        }
        if (!boundary.isEmpty() && QDir::cleanPath(directory.absolutePath()) == boundary)
        {
            break;
        }
        if (!directory.cdUp())
        {
            break;
        }
    }

    if (!boundary.isEmpty())
    {
        return { boundary, {}, projectName };
    }
    return { QFileInfo { absoluteFile }.absolutePath(), {}, {} };
}

QT_END_NAMESPACE
