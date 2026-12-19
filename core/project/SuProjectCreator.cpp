// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectCreator.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuWorkspace.h"
#include "SuWorkspacePaths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{

constexpr QLatin1String GusuDirectory { ".gusu" };
constexpr QLatin1String SettingsFileName { "GusuProject.ini" };
constexpr int MaxFallbackSuffix { 1000 };

QString absolutePath(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }

    const QFileInfo info { path };
    return info.isAbsolute() ? info.absoluteFilePath() : QString {};
}

bool isWritableDirectory(const QString& path)
{
    const QFileInfo info { path };
    return info.exists() && info.isDir() && info.isWritable();
}

/// The closest existing entry on the way to @p path.
QFileInfo nearestExistingEntry(const QString& path)
{
    QFileInfo info { QFileInfo { path }.absoluteFilePath() };
    while (!info.exists())
    {
        const QString parent = info.absolutePath();
        if (parent == info.absoluteFilePath())
        {
            return {};
        }
        info = QFileInfo { parent };
    }

    return info;
}

bool canEnsureDirectory(const QString& path)
{
    if (isWritableDirectory(path))
    {
        return true;
    }
    if (QFileInfo::exists(path))
    {
        return false;
    }

    const QFileInfo parent = nearestExistingEntry(path);
    return parent.exists() && parent.isDir() && parent.isWritable();
}

bool ensureDirectory(const QString& path)
{
    if (isWritableDirectory(path))
    {
        return true;
    }
    if (QFileInfo::exists(path))
    {
        return false;
    }

    return QDir {}.mkpath(path) && isWritableDirectory(path);
}

bool createEmptySettingsFile(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
    {
        return false;
    }
    file.close();
    return true;
}

bool canUseSettingsFile(const QString& path)
{
    if (path.isEmpty())
    {
        return false;
    }

    const QFileInfo info { path };
    if (!info.isAbsolute())
    {
        return false;
    }

    const QFileInfo parent { info.absolutePath() };
    if (!parent.exists() || !parent.isDir() || !parent.isWritable())
    {
        return false;
    }

    return !info.exists() || (info.isFile() && info.isReadable() && info.isWritable());
}

bool ensureSettingsFile(const QString& path)
{
    if (!canUseSettingsFile(path))
    {
        return false;
    }

    return QFileInfo::exists(path) || createEmptySettingsFile(path);
}

bool copySettingsFile(const QString& source, const QString& target)
{
    const QFileInfo sourceInfo { source };
    if (!sourceInfo.isFile() || !sourceInfo.isReadable() || QFileInfo::exists(target))
    {
        return false;
    }

    // Copy content instead of QFile::copy(): a read-only source permission must not make the
    // fallback file unwritable.
    QFile sourceFile { source };
    if (!sourceFile.open(QIODevice::ReadOnly))
    {
        return false;
    }

    QFile targetFile { target };
    if (!targetFile.open(QIODevice::WriteOnly | QIODevice::NewOnly))
    {
        return false;
    }

    const QByteArray content = sourceFile.readAll();
    if (targetFile.write(content) != content.size())
    {
        targetFile.close();
        targetFile.remove();
        return false;
    }

    targetFile.close();
    return true;
}

bool isInDirectory(const QString& filePath, const QString& directory)
{
    if (filePath.isEmpty() || directory.isEmpty())
    {
        return false;
    }

    return QFileInfo { filePath }.absolutePath() == QDir { directory }.absolutePath();
}

QString uniqueFallbackFile(const QString& directory, const QString& projectName)
{
    if (projectName.contains(QLatin1Char('/')) || projectName.contains(QLatin1Char('\\')))
    {
        return {};
    }

    const QDir dir { directory };
    const QString baseName = projectName.isEmpty() ? QStringLiteral("project") : projectName;
    const QString basePath = dir.filePath(baseName + QStringLiteral(".ini"));
    if (!QFileInfo::exists(basePath))
    {
        return basePath;
    }

    for (int index = 1; index < MaxFallbackSuffix; ++index)
    {
        const QString candidate = dir.filePath(QStringLiteral("%1-%2.ini").arg(baseName).arg(index));
        if (!QFileInfo::exists(candidate))
        {
            return candidate;
        }
    }

    return {};
}

bool isInside(const QString& path, const QString& directory)
{
    if (path == directory)
    {
        return true;
    }

    const QString prefix = directory.endsWith(QLatin1Char('/')) ? directory : directory + QLatin1Char('/');
    return path.startsWith(prefix);
}

bool isNestedWithExistingProject(const QString& directory)
{
    const QString candidate = QDir::cleanPath(QFileInfo { directory }.absoluteFilePath());
    for (auto* project : projectManager->allProjects())
    {
        const QString existing = QDir::cleanPath(QFileInfo { project->location() }.absoluteFilePath());
        if (candidate == existing)
        {
            continue;
        }

        if (isInside(candidate, existing) || isInside(existing, candidate))
        {
            return true;
        }
    }

    return false;
}

bool isLocationUsedByCanonicalPath(const QString& directory)
{
    const QString canonical = QFileInfo { directory }.canonicalFilePath();
    if (canonical.isEmpty())
    {
        return false;
    }

    for (auto* project : projectManager->allProjects())
    {
        if (QFileInfo { project->location() }.canonicalFilePath() == canonical)
        {
            return true;
        }
    }

    return false;
}

struct SettingsPlan
{
    enum class Action
    {
        None,
        CreateEmpty,
        CopyLocal,
        CopyStored
    };

    QString filePath;
    QString directoryToEnsure;
    QString sourcePath;
    Action action { Action::None };
};

bool planSettings(const SuProjectContext& context, bool projectWritable, SettingsPlan& plan, QString* error)
{
    const auto fail = [error](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        return false;
    };

    const QFileInfo locationInfo { context.location };
    const QString location = locationInfo.absoluteFilePath();
    const QString localSettings = QDir { location }.filePath(QStringLiteral(".gusu/GusuProject.ini"));
    const QString storedSettings = absolutePath(context.settingsFile);

    if (projectWritable)
    {
        const QString gusuDirectory = QFileInfo { localSettings }.absolutePath();
        plan.filePath = localSettings;

        if (QFileInfo::exists(localSettings))
        {
            if (!canUseSettingsFile(localSettings))
            {
                return fail(QStringLiteral("The project settings file is not writable: %1").arg(localSettings));
            }
        }
        else
        {
            if (!canEnsureDirectory(gusuDirectory))
            {
                return fail(QStringLiteral("The project settings directory is not writable: %1").arg(gusuDirectory));
            }

            plan.directoryToEnsure = gusuDirectory;

            // A project with a writable directory belongs to .gusu. If it currently has a
            // workspace fallback (for example when it was added from a read-only state), move
            // its content to the local settings file instead of keeping the fallback forever.
            if (!storedSettings.isEmpty() && storedSettings != localSettings && QFileInfo::exists(storedSettings) &&
                canUseSettingsFile(storedSettings))
            {
                plan.sourcePath = storedSettings;
                plan.action = SettingsPlan::Action::CopyStored;
            }
            else
            {
                plan.action = SettingsPlan::Action::CreateEmpty;
            }
        }

        if (error)
        {
            error->clear();
        }
        return true;
    }

    // A read-only project keeps a previously stored usable path if there is one (for example
    // a fallback that already holds its settings).
    if (!storedSettings.isEmpty() && QFileInfo::exists(storedSettings) && canUseSettingsFile(storedSettings))
    {
        plan.filePath = storedSettings;
        if (error)
        {
            error->clear();
        }
        return true;
    }

    const QString fallbackDirectory = context.fallbackSettingsDirectory;
    if (fallbackDirectory.isEmpty())
    {
        return fail(QStringLiteral("No workspace settings directory is available."));
    }

    if (!canEnsureDirectory(fallbackDirectory))
    {
        return fail(QStringLiteral("The workspace settings directory is not writable: %1").arg(fallbackDirectory));
    }

    QString target;
    if (isInDirectory(storedSettings, fallbackDirectory) && QFileInfo::exists(storedSettings))
    {
        if (canUseSettingsFile(storedSettings))
        {
            plan.filePath = storedSettings;
            if (error)
            {
                error->clear();
            }
            return true;
        }

        // The stored fallback became read-only; keep its content in a fresh file.
        const QString previous = storedSettings;
        if (!QFileInfo { previous }.isFile() || !QFileInfo { previous }.isReadable())
        {
            return fail(QStringLiteral("The project settings file cannot be read: %1").arg(previous));
        }
        target = uniqueFallbackFile(fallbackDirectory, context.name);
        if (target.isEmpty())
        {
            return fail(QStringLiteral("Cannot choose a settings file name in: %1").arg(fallbackDirectory));
        }
        plan.filePath = target;
        plan.directoryToEnsure = fallbackDirectory;
        plan.sourcePath = previous;
        plan.action = SettingsPlan::Action::CopyStored;
        if (error)
        {
            error->clear();
        }
        return true;
    }

    if (isInDirectory(storedSettings, fallbackDirectory))
    {
        target = storedSettings;
    }
    else
    {
        target = uniqueFallbackFile(fallbackDirectory, context.name);
        if (target.isEmpty())
        {
            return fail(QStringLiteral("Cannot choose a settings file name in: %1").arg(fallbackDirectory));
        }
    }

    if (QFileInfo::exists(target))
    {
        if (canUseSettingsFile(target))
        {
            plan.filePath = target;
            if (error)
            {
                error->clear();
            }
            return true;
        }
        return fail(QStringLiteral("The project settings file is not writable: %1").arg(target));
    }

    plan.filePath = target;
    plan.directoryToEnsure = fallbackDirectory;

    const QFileInfo localInfo { localSettings };
    if (localInfo.exists())
    {
        if (!localInfo.isFile() || !localInfo.isReadable())
        {
            return fail(QStringLiteral("The project settings file cannot be read: %1").arg(localSettings));
        }
        plan.sourcePath = localSettings;
        plan.action = SettingsPlan::Action::CopyLocal;
    }
    else
    {
        plan.action = SettingsPlan::Action::CreateEmpty;
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

bool applySettingsPlan(const SettingsPlan& plan, QString* error)
{
    const auto fail = [error](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        return false;
    };

    if (!plan.directoryToEnsure.isEmpty() && !ensureDirectory(plan.directoryToEnsure))
    {
        return fail(QStringLiteral("Cannot create the settings directory: %1").arg(plan.directoryToEnsure));
    }

    bool applied = true;
    switch (plan.action)
    {
    case SettingsPlan::Action::None:
        applied = canUseSettingsFile(plan.filePath);
        break;
    case SettingsPlan::Action::CreateEmpty:
        applied = ensureSettingsFile(plan.filePath);
        break;
    case SettingsPlan::Action::CopyLocal:
    case SettingsPlan::Action::CopyStored:
        applied = copySettingsFile(plan.sourcePath, plan.filePath);
        break;
    }

    if (!applied)
    {
        return fail(QStringLiteral("Cannot create the project settings file: %1").arg(plan.filePath));
    }

    if (!canUseSettingsFile(plan.filePath))
    {
        return fail(QStringLiteral("The project settings file is not writable: %1").arg(plan.filePath));
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

void removeSettingsPlanArtifacts(const SettingsPlan& plan)
{
    if (plan.action == SettingsPlan::Action::CreateEmpty || plan.action == SettingsPlan::Action::CopyLocal ||
        plan.action == SettingsPlan::Action::CopyStored)
    {
        QFile::remove(plan.filePath);
    }
}

bool projectWritable(const QString& location)
{
    const QFileInfo info { location };
    return info.exists() ? info.isWritable() : true;
}

/// Whether an existing project can use its local settings file. A read-only directory, a
/// read-only .gusu directory or a read-only settings file all select the workspace fallback.
bool settingsWritable(const QString& location)
{
    if (!projectWritable(location))
    {
        return false;
    }

    const QString localSettings = QDir { location }.filePath(QStringLiteral(".gusu/GusuProject.ini"));
    const QFileInfo localInfo { localSettings };
    const QFileInfo gusuInfo { localInfo.absolutePath() };
    if (!gusuInfo.exists())
    {
        // A writable project without .gusu can create it while adding/loading the project.
        return true;
    }

    return gusuInfo.isDir() && gusuInfo.isWritable() && canUseSettingsFile(localSettings);
}

bool hasGusuProject(const QString& location)
{
    if (location.trimmed().isEmpty())
    {
        return false;
    }

    const QString projectLocation = QDir::cleanPath(QFileInfo { location }.absoluteFilePath());
    return QFileInfo::exists(QDir { projectLocation }.filePath(QStringLiteral(".gusu/GusuProject.ini")));
}

/// The context the creator needs for a new project; the panel supplies only name and location.
SuProjectContext contextFor(const QString& name, const QString& location)
{
    SuProjectContext context;
    context.name = name;
    context.location = location;
    if (projectManager->isInitialized())
    {
        context.fallbackSettingsDirectory =
            SuWorkspacePaths::projectSettingsDirectory(projectManager->currentWorkspace());
    }
    return context;
}

/// Extra creation data belongs to one create() call; do not leak it into the next one.
class ExtraDataReset
{
public:
    explicit ExtraDataReset(QVariantMap& data) :
        mData { data }
    {
    }
    ~ExtraDataReset()
    {
        mData.clear();
    }

private:
    QVariantMap& mData;
};

bool validateProjectTarget(const QString& name, const QString& location, bool existingProject, QString* error)
{
    const auto fail = [error](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        return false;
    };

    if (!projectManager->isInitialized())
    {
        return fail(QStringLiteral("No workspace is open."));
    }

    const QString projectName = name.trimmed();
    if (projectName.isEmpty())
    {
        return fail(QStringLiteral("Enter a project name."));
    }

    QString nameError;
    if (!SuWorkspace::isValidProjectName(projectName, &nameError))
    {
        return fail(nameError);
    }

    if (projectManager->exists(projectName))
    {
        return fail(QStringLiteral("A project named '%1' already exists in this workspace.").arg(projectName));
    }

    if (location.trimmed().isEmpty())
    {
        return fail(QStringLiteral("Choose a project directory."));
    }

    const QString projectLocation = QDir::cleanPath(QFileInfo { location }.absoluteFilePath());
    const QFileInfo locationInfo { projectLocation };
    if (QFileInfo { projectLocation }.fileName() != projectName)
    {
        return fail(QStringLiteral("The project name must match the project directory name: %1")
                        .arg(QFileInfo { projectLocation }.fileName()));
    }

    if (locationInfo.exists() && !locationInfo.isDir())
    {
        return fail(QStringLiteral("The project path is not a directory: %1").arg(projectLocation));
    }

    const QFileInfo settingsInfo { QDir { projectLocation }.filePath(QStringLiteral(".gusu/GusuProject.ini")) };
    if (existingProject)
    {
        // A creator recognizes an existing project through its own marker (for example a
        // CMakeLists.txt); a .gusu directory is not required for a normal project that is
        // being added to this workspace for the first time.
        if (!locationInfo.exists() || !locationInfo.isDir())
        {
            return fail(QStringLiteral("The project directory does not exist: %1").arg(projectLocation));
        }
    }
    else
    {
        if (settingsInfo.exists())
        {
            return fail(QStringLiteral("The directory already contains a gusu project; add it as an existing "
                                       "project instead."));
        }

        if (!locationInfo.exists())
        {
            const QFileInfo parent = nearestExistingEntry(projectLocation);
            if (!parent.exists() || !parent.isDir() || !parent.isWritable())
            {
                return fail(QStringLiteral("Cannot create the project directory: %1").arg(projectLocation));
            }
        }
    }

    if (projectManager->isLocationUsed(projectLocation) || isLocationUsedByCanonicalPath(projectLocation))
    {
        return fail(QStringLiteral("The project path is already used by another project: %1").arg(projectLocation));
    }

    if (isNestedWithExistingProject(projectLocation))
    {
        return fail(
            QStringLiteral("The project directory is nested with an existing project: %1").arg(projectLocation));
    }

    const QString workspaceDirectory =
        QDir { SuWorkspacePaths::pathFor(projectManager->currentWorkspace()) }.absolutePath();
    if (projectLocation == workspaceDirectory || projectLocation.startsWith(workspaceDirectory + QLatin1Char('/')))
    {
        return fail(QStringLiteral("The project directory cannot be inside the workspace configuration directory."));
    }

    const SuProjectContext context = contextFor(projectName, projectLocation);
    SettingsPlan plan;
    const bool writable = existingProject ? settingsWritable(projectLocation) : projectWritable(projectLocation);
    return planSettings(context, writable, plan, error);
}

} // namespace

// -----------------------------------------------------------------------------

bool SuProjectCreator::validate(const QString& name, const QString& location, QString* error) const
{
    return validateProjectTarget(name, location, false, error);
}

bool SuProjectCreator::validateAddition(const QString& name, const QString& location, QString* error) const
{
    return validateProjectTarget(name, location, true, error);
}

bool SuProjectCreator::validateExisting(const SuProjectContext& context, QString* error) const
{
    const auto fail = [error](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        return false;
    };

    // load() is also called by SuProjectManager::initialize() while mInitialized is still
    // false. The context is complete at that point, so this low-level path must not depend on
    // the manager state; the workspace checks live in validate()/validateAddition().
    const QFileInfo locationInfo { context.location };
    if (context.location.trimmed().isEmpty() || !locationInfo.exists() || !locationInfo.isDir())
    {
        return fail(QStringLiteral("The project directory does not exist: %1").arg(context.location));
    }

    if (locationInfo.fileName() != context.name.trimmed())
    {
        return fail(
            QStringLiteral("The project name must match the project directory name: %1").arg(locationInfo.fileName()));
    }

    SettingsPlan plan;
    return planSettings(context, projectWritable(locationInfo.absoluteFilePath()), plan, error);
}

SuProject* SuProjectCreator::create(const QString& name, const QString& location, QString* error)
{
    const ExtraDataReset resetExtraData { mExtraData };

    if (!validate(name, location, error))
    {
        return nullptr;
    }

    const SuProjectContext context = contextFor(name, location);
    const QString projectLocation = QDir::cleanPath(QFileInfo { location }.absoluteFilePath());
    SettingsPlan plan;
    if (!planSettings(context, projectWritable(projectLocation), plan, error))
    {
        return nullptr;
    }

    SuProjectContext resolved = context;
    resolved.location = projectLocation;
    resolved.settingsFile = plan.filePath;

    auto* project = new SuProject { resolved, type(), true };
    if (!postCreate(project, error))
    {
        cleanupAfterFailedCreate(project);
        delete project;
        return nullptr;
    }

    if (!QFileInfo { projectLocation }.isDir())
    {
        cleanupAfterFailedCreate(project);
        delete project;
        if (error)
        {
            *error = QStringLiteral("The project directory was not created: %1").arg(projectLocation);
        }
        return nullptr;
    }

    if (!applySettingsPlan(plan, error))
    {
        removeSettingsPlanArtifacts(plan);
        cleanupAfterFailedCreate(project);
        delete project;
        return nullptr;
    }

    if (error)
    {
        error->clear();
    }
    return project;
}

SuProject* SuProjectCreator::load(const SuProjectContext& context, QString* error)
{
    if (!validateExisting(context, error))
    {
        return nullptr;
    }

    const QString location = QDir::cleanPath(QFileInfo { context.location }.absoluteFilePath());
    SettingsPlan plan;
    if (!planSettings(context, projectWritable(location), plan, error))
    {
        return nullptr;
    }

    if (!applySettingsPlan(plan, error))
    {
        return nullptr;
    }

    SuProjectContext resolved = context;
    resolved.location = location;
    resolved.settingsFile = plan.filePath;
    return new SuProject { resolved, type(), false };
}

SuProject* SuProjectCreator::addExisting(const QString& name, const QString& location, QString* error)
{
    const ExtraDataReset resetExtraData { mExtraData };

    if (!validateAddition(name, location, error))
    {
        return nullptr;
    }

    const SuProjectContext context = contextFor(name, location);
    const QString projectLocation = QDir::cleanPath(QFileInfo { location }.absoluteFilePath());
    SettingsPlan plan;
    if (!planSettings(context, settingsWritable(projectLocation), plan, error))
    {
        return nullptr;
    }

    if (!applySettingsPlan(plan, error))
    {
        removeSettingsPlanArtifacts(plan);
        return nullptr;
    }

    SuProjectContext resolved = context;
    resolved.location = projectLocation;
    resolved.settingsFile = plan.filePath;
    return new SuProject { resolved, type(), false };
}

bool SuProjectCreator::hasExistingProject(const QString& location) const
{
    return hasGusuProject(location);
}

bool SuProjectCreator::validateTarget(const QString& name, const QString& location, QString* error) const
{
    if (hasExistingProject(location))
    {
        return validateAddition(name, location, error);
    }

    return validate(name, location, error);
}

SuProject* SuProjectCreator::createOrAdd(const QString& name, const QString& location, QString* error)
{
    const ExtraDataReset resetExtraData { mExtraData };

    if (hasExistingProject(location))
    {
        return addExisting(name, location, error);
    }

    return create(name, location, error);
}

void SuProjectCreator::discardProject(SuProject* project)
{
    if (!project)
    {
        return;
    }

    // Only a project created by create() owns files that cleanupAfterFailedCreate() may
    // remove. A project added from another workspace must never be deleted from disk here.
    if (project->shouldCleanupOnDiscard())
    {
        cleanupAfterFailedCreate(project);
    }
    delete project;
}

void SuProjectCreator::cleanupAfterFailedCreate(SuProject* project)
{
    Q_UNUSED(project);
}

QT_END_NAMESPACE
