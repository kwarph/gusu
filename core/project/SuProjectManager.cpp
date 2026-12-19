// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectManager.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuWorkspace.h"
#include "SuWorkspacePaths.h"

#include <QcwPluginManager.h>

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QGlobalStatic>

#include <qfileinfo.h>
#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

/// Removing a directory needs write access on the directory itself and on every directory
/// below it. A read-only top directory (or a read-only nested directory) must be refused before
/// the workspace project file is removed, otherwise the entry would disappear while its files
/// remain on disk.
bool directoryTreeWritable(const QString& path, QString* error)
{
    const QFileInfo info { path };
    if (!info.exists() || info.isSymLink() || !info.isDir())
    {
        return true;
    }

    if (!info.isWritable())
    {
        if (error)
        {
            *error = QObject::tr("The project directory is not writable: %1").arg(path);
        }
        return false;
    }

    const QFileInfoList entries = QDir { path }.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo& entry : entries)
    {
        if (entry.isDir() && !entry.isSymLink() && !directoryTreeWritable(entry.absoluteFilePath(), error))
        {
            return false;
        }
    }

    return true;
}

} // namespace

Q_GLOBAL_STATIC(SuProjectManager, projectManagerInstance);

SuProjectManager* SuProjectManager::instance()
{
    return projectManagerInstance;
}

SuProjectManager::~SuProjectManager()
{
    for (SuProject* project : std::as_const(mProjects))
    {
        delete project;
    }
    mProjects.clear();
}

bool SuProjectManager::initialize(const QString& workspaceName, QString* error)
{
    if (mInitialized)
    {
        if (mWorkspaceName == workspaceName)
        {
            if (error)
            {
                error->clear();
            }
            return true;
        }
        if (error)
        {
            *error = tr("The project manager is already initialized with workspace '%1'.").arg(mWorkspaceName);
        }
        return false;
    }

    auto workspace = std::make_unique<SuWorkspace>(workspaceName);
    if (!workspace->isValid())
    {
        if (error)
        {
            *error = tr("The workspace directory does not exist: %1").arg(SuWorkspacePaths::pathFor(workspaceName));
        }
        return false;
    }

    QString readError;
    const QList<SuWorkspaceProject> entries = workspace->projects(&readError);
    if (!readError.isEmpty())
    {
        if (error)
        {
            *error = readError;
        }
        return false;
    }

    mProjects.clear();
    const QString fallbackSettingsDirectory = SuWorkspacePaths::projectSettingsDirectory(workspaceName);
    for (const SuWorkspaceProject& entry : entries)
    {
        const auto creator = pluginManager->getPluginT<SuProjectCreator>(entry.type);
        if (!creator)
        {
            qWarning() << "SuProjectManager::initialize(): project creator not found:" << entry.type;
            continue;
        }

        const SuProjectContext context { entry.name, entry.location, entry.settingsFile, fallbackSettingsDirectory };
        QString loadError;
        auto* project = creator->load(context, &loadError);
        if (!project)
        {
            qWarning() << "SuProjectManager::initialize(): cannot load project" << entry.name << ":" << loadError;
            continue;
        }

        project->setOpened(entry.opened);
        mProjects.insert(entry.name, project);

        // A new project, or one saved before this refactor, has no settingsFile yet. Persist
        // the path the project resolved so a later rename does not lose it.
        if (project->settingsFilePath() != entry.settingsFile)
        {
            QString writeError;
            if (!workspace->writeProject(entry.name, entry.type, entry.location, project->settingsFilePath(),
                                         entry.opened, &writeError))
            {
                qWarning() << "SuProjectManager::initialize(): cannot store the settings path of project" << entry.name
                           << ":" << writeError;
            }
        }
    }

    mWorkspace = std::move(workspace);
    mWorkspaceName = workspaceName;
    mInitialized = true;

    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuProjectManager::isInitialized() const
{
    return mInitialized;
}

QString SuProjectManager::workspaceName() const
{
    return mWorkspaceName;
}

QPair<bool, QString> SuProjectManager::add(SuProject* project)
{
    if (!mInitialized || !mWorkspace)
    {
        return { false, tr("No workspace is open.") };
    }

    if (!project)
    {
        return { false, tr("Invalid project") };
    }

    // Name and location uniqueness belong to SuProjectCreator::validate(), the only place
    // that may create a SuProject. add() only records an already validated project.
    const QString name = project->name();
    const QString location = project->location();

    QString writeError;
    if (!mWorkspace->writeProject(name, project->type(), location, project->settingsFilePath(), true, &writeError))
    {
        return { false, writeError };
    }

    mProjects.insert(name, project);
    emit projectAdded(name);

    return { true, {} };
}

bool SuProjectManager::remove(const QString& name, bool deleteDirectory, QString* error)
{
    if (!mWorkspace || !mProjects.contains(name))
    {
        if (error)
        {
            *error = tr("The project does not exist: %1").arg(name);
        }
        return false;
    }

    SuProject* project = mProjects.value(name);
    const QString location = project->location();

    if (deleteDirectory)
    {
        const QFileInfo info { location };
        if (info.exists() && !info.isSymLink() && !info.isDir())
        {
            if (error)
            {
                *error = tr("The project location is not a directory: %1").arg(location);
            }
            return false;
        }

        const QString canonicalLocation = info.canonicalFilePath();
        const QString canonicalWorkspace = QFileInfo { mWorkspace->path() }.canonicalFilePath();
        const bool unsafeLocation =
            !canonicalLocation.isEmpty() &&
            (canonicalLocation == QDir::rootPath() ||
             (!canonicalWorkspace.isEmpty() && (canonicalLocation == canonicalWorkspace ||
                                                canonicalWorkspace.startsWith(canonicalLocation + QLatin1Char('/')) ||
                                                canonicalLocation.startsWith(canonicalWorkspace + QLatin1Char('/')))));
        if (unsafeLocation)
        {
            if (error)
            {
                *error = tr("Refusing to delete the workspace or an unsafe project directory: %1").arg(location);
            }
            return false;
        }

        if (info.exists() && !info.isSymLink())
        {
            const QFileInfo parent { info.absolutePath() };
            if (!parent.isWritable())
            {
                if (error)
                {
                    *error = tr("The parent directory is not writable; the project was not removed: %1")
                                 .arg(info.absolutePath());
                }
                return false;
            }

            QString permissionError;
            if (!directoryTreeWritable(location, &permissionError))
            {
                if (error)
                {
                    *error = tr("%1 The project was not removed; uncheck 'delete directory' to remove only "
                                "the workspace entry.")
                                 .arg(permissionError);
                }
                return false;
            }
        }
    }

    QString fileError;
    if (!mWorkspace->removeProject(name, &fileError))
    {
        if (error)
        {
            *error = fileError;
        }
        return false;
    }

    delete mProjects.take(name);
    emit projectRemoved(name);

    if (deleteDirectory)
    {
        const QFileInfo info { location };
        if (info.exists())
        {
            const bool removed = info.isSymLink() ? QFile::remove(location) : QDir { location }.removeRecursively();
            if (!removed)
            {
                if (error)
                {
                    *error =
                        tr("The project was removed from the workspace, but its directory could not be deleted: %1")
                            .arg(location);
                }
                return false;
            }
        }
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuProjectManager::rename(const QString& newName, const QString& oldName, QString* error)
{
    const auto fail = [error](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        return false;
    };

    if (!mInitialized || !mWorkspace)
    {
        return fail(tr("No workspace is open."));
    }
    if (newName == oldName)
    {
        return fail(tr("The new project name is the same as the old name."));
    }
    if (!SuWorkspace::isValidProjectName(newName, error))
    {
        return false;
    }
    if (mProjects.contains(newName))
    {
        return fail(tr("A project named '%1' already exists.").arg(newName));
    }

    SuProject* project = mProjects.value(oldName);
    if (!project)
    {
        return fail(tr("The project does not exist: %1").arg(oldName));
    }

    const QFileInfo oldInfo { project->location() };
    if (!oldInfo.exists() || !oldInfo.isDir())
    {
        return fail(tr("The project directory does not exist: %1").arg(project->location()));
    }

    const QString parentPath = oldInfo.absolutePath();
    const QString oldLocation = QDir::cleanPath(oldInfo.absoluteFilePath());
    const QString newLocation = QDir { parentPath }.filePath(newName);

    if (newLocation != oldLocation && QFileInfo::exists(newLocation))
    {
        return fail(tr("The target project directory already exists: %1").arg(newLocation));
    }

    const QString workspacePath = QDir { mWorkspace->path() }.absolutePath();
    if (newLocation == workspacePath || newLocation.startsWith(workspacePath + QLatin1Char('/')) ||
        workspacePath.startsWith(newLocation + QLatin1Char('/')))
    {
        return fail(tr("The project directory cannot be inside the workspace configuration directory."));
    }

    for (SuProject* other : std::as_const(mProjects))
    {
        if (!other || other == project)
        {
            continue;
        }

        const QString otherLocation = QDir::cleanPath(QFileInfo { other->location() }.absoluteFilePath());
        if (newLocation == otherLocation || newLocation.startsWith(otherLocation + QLatin1Char('/')) ||
            otherLocation.startsWith(newLocation + QLatin1Char('/')))
        {
            return fail(tr("The project directory is nested with another project: %1").arg(newLocation));
        }
    }

    if (!QFileInfo { parentPath }.isWritable())
    {
        return fail(tr("The parent directory is not writable: %1").arg(parentPath));
    }

    if (QFileInfo::exists(mWorkspace->projectFilePath(newName)))
    {
        return fail(tr("The target project file already exists: %1").arg(mWorkspace->projectFilePath(newName)));
    }

    QString settingsFile = QDir::cleanPath(project->settingsFilePath());
    const QString oldPrefix = oldLocation + QLatin1Char('/');
    if (settingsFile.startsWith(oldPrefix))
    {
        settingsFile = QDir::cleanPath(QDir { newLocation }.filePath(settingsFile.mid(oldPrefix.size())));
    }

    const bool moveDirectory = newLocation != oldLocation;
    if (moveDirectory && !QDir { parentPath }.rename(oldInfo.fileName(), newName))
    {
        return fail(tr("Cannot rename the project directory: %1").arg(project->location()));
    }

    const auto rollbackDirectory = [&]
    {
        if (moveDirectory)
        {
            QDir { parentPath }.rename(newName, oldInfo.fileName());
        }
    };

    QString writeError;
    if (!mWorkspace->writeProject(newName, project->type(), newLocation, settingsFile, project->isOpened(),
                                  &writeError))
    {
        rollbackDirectory();
        return fail(writeError);
    }

    if (!mWorkspace->removeProject(oldName, &writeError))
    {
        mWorkspace->removeProject(newName);
        rollbackDirectory();
        return fail(writeError);
    }

    mProjects.remove(oldName);
    project->relocate(newName, newLocation, settingsFile);
    mProjects.insert(newName, project);

    if (newLocation != oldLocation)
    {
        emit projectRelocated(oldLocation, newLocation);
    }

    emit projectRenamed(newName, oldName);
    if (error)
    {
        error->clear();
    }
    return true;
}

void SuProjectManager::close(const QString& name)
{
    SuProject* project = mProjects.value(name);
    if (!project || !project->isOpened() || !mWorkspace)
    {
        return;
    }

    QString error;
    if (!mWorkspace->setProjectOpened(name, false, &error))
    {
        qWarning() << "SuProjectManager::close():" << error;
        return;
    }

    project->setOpened(false);
    emit projectClosed(name);
}

void SuProjectManager::open(const QString& name)
{
    SuProject* project = mProjects.value(name);
    if (!project || project->isOpened() || !mWorkspace)
    {
        return;
    }

    QString error;
    if (!mWorkspace->setProjectOpened(name, true, &error))
    {
        qWarning() << "SuProjectManager::open():" << error;
        return;
    }

    project->setOpened(true);
    emit projectOpened(name);
}

SuProject* SuProjectManager::getByName(const QString& name) const
{
    return mProjects.value(name);
}

SuProject* SuProjectManager::containingProject(const QString& path) const
{
    if (path.isEmpty())
    {
        return nullptr;
    }

    const QString absolute = QDir::cleanPath(path);
    SuProject* best = nullptr;
    int bestLength = -1;
    for (SuProject* project : mProjects)
    {
        if (!project)
        {
            continue;
        }

        const QString location = QDir::cleanPath(project->location());
        if (location.isEmpty())
        {
            continue;
        }

        const bool inside = absolute == location || absolute.startsWith(location + QLatin1Char { '/' });
        if (inside && location.size() > bestLength)
        {
            best = project;
            bestLength = location.size();
        }
    }

    return best;
}

QString SuProjectManager::displayPathFor(const QString& path) const
{
    SuProject* project = containingProject(path);
    if (!project)
    {
        return path;
    }

    const QString relative = QDir::fromNativeSeparators(QDir { project->location() }.relativeFilePath(path));
    if (relative.isEmpty() || relative.startsWith(QLatin1String("..")))
    {
        return path;
    }

    return project->name() + QLatin1Char { '/' } + relative;
}

SuProject* SuProjectManager::getByLocation(const QString& location) const
{
    const QDir searchDir { location };
    if (!searchDir.exists())
    {
        return nullptr;
    }

    for (auto* project : std::as_const(mProjects))
    {
        if (QDir { project->location() } == searchDir)
        {
            return project;
        }
    }

    return nullptr;
}

const QMap<QString, SuProject*>& SuProjectManager::allProjects() const
{
    return mProjects;
}

bool SuProjectManager::isLocationUsed(const QString& location) const
{
    return getByLocation(location) != nullptr;
}

bool SuProjectManager::exists(const QString& name) const
{
    return mProjects.contains(name);
}

QString SuProjectManager::currentWorkspace() const
{
    return mWorkspaceName;
}

QList<QString> SuProjectManager::listProjects(const QString& workspaceName) const
{
    QDir dir { SuWorkspacePaths::pathFor(workspaceName) };
    if (!dir.exists())
    {
        return {};
    }

    QStringList projects;
    const QStringList entries = dir.entryList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& entry : entries)
    {
        if (!entry.startsWith(QLatin1Char('.')))
        {
            projects.append(entry);
        }
    }

    return projects;
}

QT_END_NAMESPACE
