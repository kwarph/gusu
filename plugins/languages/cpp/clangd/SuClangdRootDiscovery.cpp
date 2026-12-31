// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuClangdRootDiscovery.h"

#include "SuTextEncoding.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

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

bool isFile(const QDir& directory, const QString& relativePath)
{
    return QFileInfo { directory.filePath(relativePath) }.isFile();
}

/// A CMakeLists in a source subdirectory is not a project root. A top-level project file
/// declares project(); accepting every CMakeLists would make clangd choose e.g. core/ and miss
/// the build/compile_commands.json at the repository root.
bool isCMakeProject(const QDir& directory)
{
    const QString cmakeLists = directory.filePath(QStringLiteral("CMakeLists.txt"));
    QFile file { cmakeLists };
    if (!file.open(QIODevice::ReadOnly))
    {
        return false;
    }

    const QString contents =
        SuTextEncoding::decode(file.read(64 * 1024), SuTextEncoding::defaultForPath(cmakeLists), false).text;
    static const QRegularExpression projectCommand { QStringLiteral("(^|\\n)\\s*project\\s*\\("),
                                                     QRegularExpression::CaseInsensitiveOption };
    return projectCommand.match(contents).hasMatch();
}
} // namespace

SuClangdRoot SuClangdRootDiscovery::discover(const QString& filePath, const QList<SuClangdProjectRoot>& projects)
{
    const QString absoluteFile = normalized(filePath);
    if (absoluteFile.isEmpty())
    {
        return {};
    }

    QString projectName;
    QString boundary;
    for (const SuClangdProjectRoot& project : projects)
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
        if (isFile(directory, QStringLiteral("compile_commands.json")))
        {
            return { directory.absolutePath(), directory.absolutePath(), projectName };
        }

        if (isFile(directory, QStringLiteral("compile_flags.txt")))
        {
            return { directory.absolutePath(), {}, projectName };
        }

        if (isFile(directory, QStringLiteral("build/compile_commands.json")))
        {
            return { directory.absolutePath(), directory.filePath(QStringLiteral("build")), projectName };
        }

        if (isFile(directory, QStringLiteral(".clangd")))
        {
            return { directory.absolutePath(), {}, projectName };
        }

        if (isCMakeProject(directory))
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

bool SuClangdRootDiscovery::useBuildDirectory(SuClangdRoot& root, const QString& buildDirectory)
{
    if (buildDirectory.isEmpty())
    {
        return false;
    }

    const QDir directory { buildDirectory };
    if (!isFile(directory, QStringLiteral("compile_commands.json")))
    {
        return false;
    }

    root.compileCommandsDir = directory.absolutePath();
    return true;
}

QT_END_NAMESPACE
