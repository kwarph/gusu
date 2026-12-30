// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonProjectCreator.h"

#include "PluginInfo.h"
#include "SuProject.h"
#include "SuInterpreterStore.h"
#include "SuPythonInterpreterScanner.h"
#include "SuPythonProjectCreatingPanel.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
QString distributionName(const QString& projectName)
{
    QString name;
    name.reserve(projectName.size());
    for (const QChar character : projectName)
    {
        const bool allowed =
            character.isLetterOrNumber() || character == QLatin1Char('_') || character == QLatin1Char('-');
        name.append(allowed ? character.toLower() : QLatin1Char('_'));
    }
    if (name.isEmpty())
    {
        name = QStringLiteral("project");
    }
    if (name.front().isDigit())
    {
        name.prepend(QLatin1Char('_'));
    }
    return name;
}

QByteArray pyproject(const QString& projectName)
{
    return QStringLiteral("[project]\n"
                          "name = \"%1\"\n"
                          "version = \"0.1.0\"\n"
                          "description = \"A gusu Python project\"\n"
                          "requires-python = \">=3.9\"\n")
        .arg(distributionName(projectName))
        .toUtf8();
}

QByteArray mainSource()
{
    return QByteArrayLiteral("def main():\n"
                             "    print(\"Hello, world!\")\n"
                             "\n"
                             "\n"
                             "if __name__ == \"__main__\":\n"
                             "    main()\n");
}

bool hasPythonProjectFiles(const QDir& directory)
{
    if (QFileInfo { directory.filePath(QStringLiteral("pyproject.toml")) }.isFile() ||
        QFileInfo { directory.filePath(QStringLiteral("setup.py")) }.isFile() ||
        QFileInfo { directory.filePath(QStringLiteral("setup.cfg")) }.isFile() ||
        QFileInfo { directory.filePath(QStringLiteral("requirements.txt")) }.isFile() ||
        QFileInfo { directory.filePath(QStringLiteral("Pipfile")) }.isFile())
    {
        return true;
    }
    return !directory.entryList({ QStringLiteral("*.py"), QStringLiteral("*.pyi") }, QDir::Files).isEmpty();
}
} // namespace

namespace
{
void rememberProjectInterpreters(const QString& location)
{
    const QList<SuInterpreterEntry> detected = SuPythonInterpreterScanner::projectEnvironments(location);
    if (detected.isEmpty())
    {
        return;
    }
    QList<SuInterpreterEntry> merged = SuInterpreterStore::entries(QStringLiteral("python"));
    QSet<QString> known;
    for (const SuInterpreterEntry& entry : std::as_const(merged))
    {
        known.insert(entry.executable);
    }
    for (const SuInterpreterEntry& entry : detected)
    {
        if (entry.isValid() && !known.contains(entry.executable))
        {
            known.insert(entry.executable);
            merged.append(entry);
        }
    }
    SuInterpreterStore::setEntries(QStringLiteral("python"), merged);
}
} // namespace

QCW_PLUGIN_IMPLEMENT(SuPythonProjectCreator, "gusu.SuPythonProject")

QString SuPythonProjectCreator::projectCategory() const
{
    return QStringLiteral("Python");
}

QString SuPythonProjectCreator::typeDisplayText() const
{
    return QStringLiteral("Python");
}

QString SuPythonProjectCreator::buildSystemId() const
{
    return QStringLiteral("python");
}

QString SuPythonProjectCreator::toolchainProviderId() const
{
    return QStringLiteral("python");
}

SuProjectCreatingPanel* SuPythonProjectCreator::createCreatingPanel()
{
    return new SuPythonProjectCreatingPanel { this };
}

bool SuPythonProjectCreator::hasExistingProject(const QString& location) const
{
    return SuProjectCreator::hasExistingProject(location) || hasPythonProjectFiles(QDir { location });
}

bool SuPythonProjectCreator::validate(const QString& name, const QString& location, QString* error) const
{
    if (!SuProjectCreator::validate(name, location, error))
    {
        return false;
    }
    if (hasPythonProjectFiles(QDir { location }))
    {
        if (error)
        {
            *error = QStringLiteral("The project directory already contains Python project files. "
                                    "Choose an empty directory or add the existing project.");
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuPythonProjectCreator::validateAddition(const QString& name, const QString& location, QString* error) const
{
    if (!SuProjectCreator::validateAddition(name, location, error))
    {
        return false;
    }
    if (!hasPythonProjectFiles(QDir { location }))
    {
        if (error)
        {
            *error = QStringLiteral("The directory does not contain Python project files: %1").arg(location);
        }
        return false;
    }
    rememberProjectInterpreters(location);
    return true;
}

bool SuPythonProjectCreator::validateExisting(const SuProjectContext& context, QString* error) const
{
    if (!SuProjectCreator::validateExisting(context, error))
    {
        return false;
    }
    if (!hasPythonProjectFiles(QDir { context.location }))
    {
        if (error)
        {
            *error = QStringLiteral("The directory does not contain Python project files: %1").arg(context.location);
        }
        return false;
    }
    rememberProjectInterpreters(context.location);
    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuPythonProjectCreator::postCreate(SuProject* project, QString* error)
{
    mCreatedFiles.clear();
    mCreatedDirectory.clear();

    QDir directory { project->location() };
    const bool directoryExisted = directory.exists();
    if (!directoryExisted && !directory.mkpath(QStringLiteral(".")))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot create the project directory: %1").arg(project->location());
        }
        return false;
    }
    if (!directoryExisted)
    {
        mCreatedDirectory = project->location();
    }

    const auto write = [this, error](const QString& path, const QByteArray& content)
    {
        QFile file { path };
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        {
            if (error)
            {
                *error = QStringLiteral("Cannot write %1: %2").arg(path, file.errorString());
            }
            return false;
        }
        if (file.write(content) != content.size())
        {
            if (error)
            {
                *error = QStringLiteral("Cannot write %1: %2").arg(path, file.errorString());
            }
            return false;
        }
        mCreatedFiles.append(path);
        return true;
    };

    if (!write(directory.filePath(QStringLiteral("pyproject.toml")), pyproject(project->name())))
    {
        return false;
    }
    if (!write(directory.filePath(QStringLiteral("requirements.txt")), {}))
    {
        return false;
    }
    if (!write(directory.filePath(QStringLiteral("main.py")), mainSource()))
    {
        return false;
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

void SuPythonProjectCreator::cleanupAfterFailedCreate(SuProject* project)
{
    Q_UNUSED(project);
    for (const QString& path : mCreatedFiles)
    {
        QFile::remove(path);
    }
    mCreatedFiles.clear();
    if (!mCreatedDirectory.isEmpty())
    {
        QDir { mCreatedDirectory }.removeRecursively();
        mCreatedDirectory.clear();
    }
}

QT_END_NAMESPACE
