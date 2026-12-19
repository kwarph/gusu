// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustAnalyzerRootDiscovery.h"

#include <QDir>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{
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

bool isFile(const QDir& directory, const QString& name)
{
    return QFileInfo { directory.filePath(name) }.isFile();
}
} // namespace

SuLspRoot SuRustAnalyzerRootDiscovery::discover(const QString& filePath, const QList<SuLspProject>& projects)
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
        if (isFile(directory, QStringLiteral("Cargo.toml")) ||
            isFile(directory, QStringLiteral("rust-project.json")))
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
