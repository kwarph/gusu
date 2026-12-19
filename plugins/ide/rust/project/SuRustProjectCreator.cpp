// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustProjectCreator.h"

#include "PluginInfo.h"
#include "SuProject.h"
#include "SuRustProjectCreatingPanel.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{
QString cargoPackageName(const QString& projectName)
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

QByteArray cargoManifest(const QString& projectName)
{
    return QStringLiteral("[package]\n"
                          "name = \"%1\"\n"
                          "version = \"0.1.0\"\n"
                          "edition = \"2024\"\n"
                          "\n"
                          "[dependencies]\n")
        .arg(cargoPackageName(projectName))
        .toUtf8();
}

QByteArray mainSource()
{
    return QByteArrayLiteral("fn main()\n"
                             "{\n"
                             "    println!(\"Hello, world!\");\n"
                             "}\n");
}
} // namespace

QCW_PLUGIN_IMPLEMENT(SuRustProjectCreator, "gusu.SuRustProject")

QString SuRustProjectCreator::projectCategory() const
{
    return QStringLiteral("Rust");
}

QString SuRustProjectCreator::typeDisplayText() const
{
    return QStringLiteral("Rust / Cargo");
}

QString SuRustProjectCreator::buildSystemId() const
{
    return QStringLiteral("cargo");
}

QString SuRustProjectCreator::toolchainProviderId() const
{
    return QStringLiteral("rust");
}

SuProjectCreatingPanel* SuRustProjectCreator::createCreatingPanel()
{
    return new SuRustProjectCreatingPanel { this };
}

bool SuRustProjectCreator::hasExistingProject(const QString& location) const
{
    return SuProjectCreator::hasExistingProject(location) ||
           QFileInfo { QDir { location }.filePath(QStringLiteral("Cargo.toml")) }.isFile();
}

bool SuRustProjectCreator::validate(const QString& name, const QString& location, QString* error) const
{
    if (!SuProjectCreator::validate(name, location, error))
    {
        return false;
    }

    if (QFileInfo::exists(QDir { location }.filePath(QStringLiteral("Cargo.toml"))))
    {
        if (error)
        {
            *error = QStringLiteral("The project directory already contains Cargo.toml. "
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

bool SuRustProjectCreator::validateAddition(const QString& name, const QString& location, QString* error) const
{
    if (!SuProjectCreator::validateAddition(name, location, error))
    {
        return false;
    }

    if (!QFileInfo { QDir { location }.filePath(QStringLiteral("Cargo.toml")) }.isFile())
    {
        if (error)
        {
            *error = QStringLiteral("The directory does not contain Cargo.toml: %1").arg(location);
        }
        return false;
    }
    return true;
}

bool SuRustProjectCreator::validateExisting(const SuProjectContext& context, QString* error) const
{
    if (!SuProjectCreator::validateExisting(context, error))
    {
        return false;
    }

    // This path runs from SuProjectManager::initialize() before the manager is marked
    // initialized, so it must not call validateAddition()/validateProjectTarget(): those require
    // an initialized manager and would reject every restored Rust project.
    if (!QFileInfo { QDir { context.location }.filePath(QStringLiteral("Cargo.toml")) }.isFile())
    {
        if (error)
        {
            *error = QStringLiteral("The directory does not contain Cargo.toml: %1").arg(context.location);
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuRustProjectCreator::postCreate(SuProject* project, QString* error)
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

    if (!directory.mkpath(QStringLiteral("src")))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot create the source directory: %1/src").arg(project->location());
        }
        return false;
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

    if (!write(directory.filePath(QStringLiteral("Cargo.toml")), cargoManifest(project->name())))
    {
        return false;
    }
    if (!write(directory.filePath(QStringLiteral("src/main.rs")), mainSource()))
    {
        return false;
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

void SuRustProjectCreator::cleanupAfterFailedCreate(SuProject* project)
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
