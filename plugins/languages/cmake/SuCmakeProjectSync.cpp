// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCmakeProjectSync.h"

#include "SuCmakeFileModel.h"

#include "SuBuildSettings.h"
#include "SuDocument.h"
#include "SuTextEncoding.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuProblemManager.h"
#include "SuProblems.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuTextTypes.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <functional>

QT_BEGIN_NAMESPACE

namespace
{

/// The settings the CMake build page declares; both are read through SuBuildSettings.
constexpr QLatin1String CmakeSettingPrefix { "build/cmake" };
constexpr QLatin1String ManageBuildFilesKey { "manageBuildFiles" };

QString normalizedText(const QString& text)
{
    QString normalized = text;
    normalized.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return normalized;
}

QString normalizePath(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return QDir::cleanPath(path);
}

QString pathDirectory(const QString& path)
{
    const QString normalized = normalizePath(path);
    const int slash = normalized.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? QString() : normalized.left(slash);
}

/// How specifically @p list's BASE_DIRS contain @p value. A longer matching base directory wins;
/// -1 means none of the list's base directories contains the file.
int headerBaseDirMatch(const SuCmakeSourceList& list, const QString& value)
{
    const QString directory = pathDirectory(value);
    int best = -1;
    for (const SuCmakeArgument& base : list.baseDirectories)
    {
        QString baseDirectory = normalizePath(base.value);
        if (baseDirectory == QLatin1String("."))
        {
            baseDirectory.clear();
        }
        if (baseDirectory.isEmpty())
        {
            best = qMax(best, 0);
        }
        else if (directory == baseDirectory ||
                 directory.startsWith(baseDirectory + QLatin1Char('/')))
        {
            best = qMax(best, static_cast<int>(baseDirectory.size()));
        }
    }
    return best;
}

bool sameValue(const QString& left, const QString& right)
{
    return normalizePath(left) == normalizePath(right);
}

/// Every literal source value of @p target across its lists, normalized and sorted, so a plan's
/// result can be compared as a multiset.
QStringList sourceValues(const SuCmakeFileModel& model, const QString& target)
{
    QStringList values;
    for (const SuCmakeSourceList& list : model.sourceLists())
    {
        if (list.targetName != target)
        {
            continue;
        }
        for (const SuCmakeArgument& source : list.sources)
        {
            values.append(normalizePath(source.value));
        }
    }
    values.sort();
    return values;
}

QStringList normalized(const QStringList& values)
{
    QStringList result;
    for (const QString& value : values)
    {
        result.append(normalizePath(value));
    }
    result.sort();
    return result;
}

/// The list an added file belongs to: a header prefers the `FILE_SET ... TYPE HEADERS` block
/// whose BASE_DIRS contains the file, a source prefers the plain `target_sources` run; the
/// `add_*` command is the fallback.
const SuCmakeSourceList* chooseList(const SuCmakeFileModel& model, const QString& target, bool header,
                                    const QString& value)
{
    const SuCmakeSourceList* plain = nullptr;
    const SuCmakeSourceList* firstHeaderSet = nullptr;
    const SuCmakeSourceList* matchingHeaderSet = nullptr;
    const SuCmakeSourceList* addCommand = nullptr;
    int bestHeaderMatch = -1;
    for (const SuCmakeSourceList& list : model.sourceLists())
    {
        if (list.targetName != target)
        {
            continue;
        }
        if (list.kind == SuCmakeSourceList::Kind::TargetSources)
        {
            if (!list.fileSetName.isEmpty())
            {
                if (header && list.fileSetIsHeaders)
                {
                    if (!firstHeaderSet)
                    {
                        firstHeaderSet = &list;
                    }
                    const int match = headerBaseDirMatch(list, value);
                    if (match > bestHeaderMatch)
                    {
                        bestHeaderMatch = match;
                        matchingHeaderSet = &list;
                    }
                }
            }
            else if (!plain)
            {
                plain = &list;
            }
        }
        else if (!addCommand)
        {
            addCommand = &list;
        }
    }
    if (header && matchingHeaderSet)
    {
        return matchingHeaderSet;
    }
    if (header && firstHeaderSet)
    {
        return firstHeaderSet;
    }
    if (plain)
    {
        return plain;
    }
    return addCommand;
}

int countAddSubdirectory(const SuCmakeFileModel& model, const QString& value)
{
    int count = 0;
    for (const SuCmakeCommand& command : model.commandsNamed(QStringLiteral("add_subdirectory")))
    {
        if (!command.arguments.isEmpty() && sameValue(command.arguments.first().value, value))
        {
            ++count;
        }
    }
    return count;
}

int countBaseDirectories(const SuCmakeFileModel& model, const QString& value)
{
    int count = 0;
    for (const SuCmakeSourceList& list : model.sourceLists())
    {
        for (const SuCmakeArgument& directory : list.baseDirectories)
        {
            if (sameValue(directory.value, value))
            {
                ++count;
            }
        }
    }
    return count;
}

} // namespace

SuCmakeProjectSync::SuCmakeProjectSync(QObject* parent) :
    QObject { parent }
{
}

bool SuCmakeProjectSync::isDirectory(const QString& path)
{
    return QFileInfo { path }.isDir();
}

bool SuCmakeProjectSync::isAvailableFor(const QString& path) const
{
    return !nearestBuildFile(path).isEmpty();
}

bool SuCmakeProjectSync::isManaging(const QString& path) const
{
    auto* project = SuProjectManager::instance() ? SuProjectManager::instance()->containingProject(path) : nullptr;
    if (!project)
    {
        return false;
    }
    return SuBuildSettings::option(project, CmakeSettingPrefix, ManageBuildFilesKey, true).toBool();
}

bool SuCmakeProjectSync::setManaging(const QString& path, bool enabled)
{
    auto* project = SuProjectManager::instance() ? SuProjectManager::instance()->containingProject(path) : nullptr;
    if (!project)
    {
        return false;
    }
    const bool stored = project->setSettingValue(QStringLiteral("build/cmake/manageBuildFiles"), enabled);
    if (stored)
    {
        clearFailures(path);
    }
    return stored;
}

QString SuCmakeProjectSync::actionText(const QString& path) const
{
    Q_UNUSED(path)
    return tr("Add Existing Files to CMakeLists.txt...");
}

QString SuCmakeProjectSync::fileDialogFilter(const QString& path) const
{
    Q_UNUSED(path)
    return tr("C/C++ sources and headers (*.c *.cc *.cpp *.cxx *.c++ *.h *.hh *.hpp *.hxx *.h++ *.inl *.ipp *.tpp)"
              ";;All files (*)");
}

SuProjectBuildFileSyncResult SuCmakeProjectSync::addExistingFiles(const QStringList& files)
{
    Batch batch;
    for (const QString& file : files)
    {
        if (!SuCmakeFileModel::isSourcePath(file))
        {
            batch.skipped.append(file);
            batch.messages.append(tr("%1 is not a C/C++ source or header.").arg(QFileInfo { file }.fileName()));
            continue;
        }
        addFile(file, &batch);
    }

    SuProjectBuildFileSyncResult result;
    result.added = batch.added;
    result.skipped = batch.skipped;
    result.messages = batch.messages;
    for (auto it = batch.failures.cbegin(); it != batch.failures.cend(); ++it)
    {
        const QString buildFileName = it.key().isEmpty() ? tr("the build file") : QFileInfo { it.key() }.fileName();
        result.messages.append(QStringLiteral("%1: %2").arg(buildFileName, it.value().join(QLatin1String("; "))));
    }
    return result;
}

void SuCmakeProjectSync::pathsCreated(const QStringList& paths)
{
    if (paths.isEmpty())
    {
        return;
    }
    Batch batch;
    for (const QString& path : paths)
    {
        if (!SuCmakeFileModel::isSourcePath(path) || !managedFor(path))
        {
            continue;
        }
        addFile(path, &batch);
    }
    if (batch.failures.isEmpty())
    {
        clearFailures(paths.first());
        return;
    }
    reportFailures(batch);
}

void SuCmakeProjectSync::pathsRemoved(const QStringList& paths)
{
    Batch batch;
    for (const QString& path : paths)
    {
        if (!SuCmakeFileModel::isSourcePath(path) || !managedFor(path))
        {
            continue;
        }
        removeFile(path, &batch);
    }
    if (batch.failures.isEmpty())
    {
        clearFailures(paths.isEmpty() ? QString() : paths.first());
        return;
    }
    reportFailures(batch);
}

void SuCmakeProjectSync::pathsMoved(const QString& oldPath, const QString& newPath)
{
    const bool managed = managedFor(oldPath) || managedFor(newPath);
    if (!managed)
    {
        return;
    }

    Batch batch;
    if (isDirectory(newPath))
    {
        moveDirectory(oldPath, newPath, &batch);
    }
    else
    {
        moveFile(oldPath, newPath, &batch);
    }
    if (batch.failures.isEmpty())
    {
        clearFailures(newPath);
        return;
    }
    reportFailures(batch);
}

bool SuCmakeProjectSync::managedFor(const QString& path) const
{
    auto* project = SuProjectManager::instance() ? SuProjectManager::instance()->containingProject(path) : nullptr;
    if (!project)
    {
        return false;
    }
    return SuBuildSettings::option(project, CmakeSettingPrefix, ManageBuildFilesKey, true).toBool();
}

QString SuCmakeProjectSync::projectRootFor(const QString& path) const
{
    auto* manager = SuProjectManager::instance();
    const SuProject* project = manager ? manager->containingProject(path) : nullptr;
    return project ? QDir::cleanPath(project->location()) : QString {};
}

QString SuCmakeProjectSync::projectNameFor(const QString& path) const
{
    auto* manager = SuProjectManager::instance();
    const SuProject* project = manager ? manager->containingProject(path) : nullptr;
    return project ? project->name() : QString {};
}

QString SuCmakeProjectSync::nearestBuildFile(const QString& path) const
{
    const QString root = projectRootFor(path);
    if (root.isEmpty())
    {
        return {};
    }

    QDir directory = isDirectory(path) ? QDir { path } : QFileInfo { path }.absoluteDir();
    while (true)
    {
        const QString candidate = directory.filePath(QStringLiteral("CMakeLists.txt"));
        if (QFileInfo { candidate }.isFile())
        {
            return QDir::cleanPath(candidate);
        }
        const QString current = QDir::cleanPath(directory.absolutePath());
        if (current == root || !current.startsWith(root + QLatin1Char('/')))
        {
            break;
        }
        if (!directory.cdUp())
        {
            break;
        }
    }
    return {};
}

QString SuCmakeProjectSync::relativePath(const QString& buildFile, const QString& file) const
{
    const QDir directory { QFileInfo { buildFile }.absolutePath() };
    return normalizePath(directory.relativeFilePath(QDir::cleanPath(QFileInfo { file }.absoluteFilePath())));
}

QString SuCmakeProjectSync::ownerIdFor(const QString& path) const
{
    const QString projectName = projectNameFor(path);
    return QStringLiteral("cmake-sync/") + (projectName.isEmpty() ? QStringLiteral("(none)") : projectName);
}

void SuCmakeProjectSync::reportFailures(const Batch& batch) const
{
    auto* problems = SuProblemManager::instance();
    if (!problems)
    {
        return;
    }
    // One owner per project: collect every build file's reasons first so a second failure does
    // not replace the first one.
    QHash<QString, QList<SuProblem>> byOwner;
    for (auto it = batch.failures.cbegin(); it != batch.failures.cend(); ++it)
    {
        if (it.value().isEmpty())
        {
            continue;
        }
        const QString owner = ownerIdFor(it.key());
        SuProblem problem;
        problem.ownerId = owner;
        problem.projectName = projectNameFor(it.key());
        problem.path = it.key();
        problem.line = 1;
        problem.column = 1;
        problem.severity = SuProblemSeverity::Warning;
        problem.source = QStringLiteral("CMake sync");
        problem.message = it.value().join(QLatin1Char('\n'));
        byOwner[owner].append(problem);
    }
    for (auto it = byOwner.cbegin(); it != byOwner.cend(); ++it)
    {
        problems->replaceProblems(it.key(), it.value());
    }
}

void SuCmakeProjectSync::clearFailures(const QString& path) const
{
    if (auto* problems = SuProblemManager::instance())
    {
        problems->removeProblems(ownerIdFor(path));
    }
}

void SuCmakeProjectSync::addFile(const QString& file, Batch* batch)
{
    if (!SuCmakeFileModel::isSourcePath(file))
    {
        return;
    }
    const QString buildFile = nearestBuildFile(file);
    if (buildFile.isEmpty())
    {
        batch->failures[projectRootFor(file)].append(
            tr("No CMakeLists.txt covers %1.").arg(QFileInfo { file }.fileName()));
        return;
    }
    const QString value = relativePath(buildFile, file);
    const bool header = SuCmakeFileModel::isHeaderPath(file);

    bool changed = false;
    QString target;
    const bool ok = mutate(buildFile,
                           [&](const SuCmakeFileModel& model, QList<SuTextEdit>* edits) -> QString
    {
        if (model.hasErrors())
        {
            return tr("The build file has a syntax error; it was not modified.");
        }
        const QStringList targets = model.targetNames();
        if (targets.isEmpty())
        {
            return tr("The build file defines no target gusu can edit.");
        }
        if (targets.size() > 1)
        {
            return tr("The build file defines %1 targets; gusu edits a file with exactly one.").arg(targets.size());
        }
        target = targets.first();
        for (const SuCmakeSourceList& list : model.sourceLists())
        {
            if (list.targetName != target)
            {
                continue;
            }
            for (const SuCmakeArgument& source : list.sources)
            {
                if (sameValue(source.value, value))
                {
                    batch->skipped.append(file);
                    batch->messages.append(
                        tr("%1 is already listed in %2.").arg(value, QFileInfo { buildFile }.fileName()));
                    return {};
                }
            }
        }
        const SuCmakeSourceList* chosen = chooseList(model, target, header, value);
        if (!chosen)
        {
            return tr("Target '%1' has no source list gusu can edit.").arg(target);
        }
        const SuCmakeEditPlan plan = model.planAdd(*chosen, value);
        if (!plan.ok())
        {
            return plan.refusal;
        }
        *edits = plan.edits;
        return {};
    }, [&](const SuCmakeFileModel& before, const SuCmakeFileModel& after) -> QString
    {
        QStringList expected = sourceValues(before, target);
        expected.append(normalizePath(value));
        if (normalized(expected) == sourceValues(after, target))
        {
            return {};
        }
        return tr("The edit would corrupt the target's source list; nothing was changed.");
    }, &changed, batch);

    if (ok && changed)
    {
        batch->added.append(file);
    }
}

bool SuCmakeProjectSync::removeFile(const QString& file, Batch* batch)
{
    if (!SuCmakeFileModel::isSourcePath(file))
    {
        return false;
    }
    const QString buildFile = nearestBuildFile(file);
    if (buildFile.isEmpty())
    {
        return false;
    }
    const QString value = relativePath(buildFile, file);

    bool changed = false;
    QString target;
    const bool ok = mutate(buildFile,
                           [&](const SuCmakeFileModel& model, QList<SuTextEdit>* edits) -> QString
    {
        if (model.hasErrors())
        {
            return tr("The build file has a syntax error; it was not modified.");
        }
        const QStringList targets = model.targetNames();
        if (targets.size() != 1)
        {
            return targets.isEmpty() ?
                       tr("The build file defines no target gusu can edit.") :
                       tr("The build file defines %1 targets; gusu edits a file with exactly one.").arg(targets.size());
        }
        target = targets.first();

        int total = 0;
        int occurrences = 0;
        for (const SuCmakeSourceList& list : model.sourceLists())
        {
            if (list.targetName != target)
            {
                continue;
            }
            total += static_cast<int>(list.sources.size());
            for (const SuCmakeArgument& source : list.sources)
            {
                if (sameValue(source.value, value))
                {
                    ++occurrences;
                }
            }
        }
        if (occurrences == 0)
        {
            return {};
        }
        if (total - occurrences <= 0)
        {
            return tr("Removing the last source of target '%1' would leave it empty; edit the build file manually.")
                .arg(target);
        }
        for (const SuCmakeSourceList& list : model.sourceLists())
        {
            if (list.targetName != target)
            {
                continue;
            }
            const SuCmakeEditPlan plan = model.planRemove(list, value);
            if (!plan.ok())
            {
                return plan.refusal;
            }
            *edits += plan.edits;
        }
        return {};
    }, [&](const SuCmakeFileModel& before, const SuCmakeFileModel& after) -> QString
    {
        QStringList expected;
        for (const QString& candidate : sourceValues(before, target))
        {
            if (!sameValue(candidate, value))
            {
                expected.append(candidate);
            }
        }
        if (normalized(expected) == sourceValues(after, target))
        {
            return {};
        }
        return tr("The edit would corrupt the target's source list; nothing was changed.");
    }, &changed, batch);
    Q_UNUSED(ok)
    return changed;
}

bool SuCmakeProjectSync::replaceInBuildFile(const QString& buildFile,
                                            const QString& oldValue,
                                            const QString& newValue,
                                            Batch* batch)
{
    bool changed = false;
    QString target;
    mutate(buildFile,
           [&](const SuCmakeFileModel& model, QList<SuTextEdit>* edits) -> QString
    {
        if (model.hasErrors())
        {
            return tr("The build file has a syntax error; it was not modified.");
        }
        const QStringList targets = model.targetNames();
        if (targets.size() != 1)
        {
            return targets.isEmpty() ?
                       tr("The build file defines no target gusu can edit.") :
                       tr("The build file defines %1 targets; gusu edits a file with exactly one.").arg(targets.size());
        }
        target = targets.first();
        for (const SuCmakeSourceList& list : model.sourceLists())
        {
            if (list.targetName != target)
            {
                continue;
            }
            const SuCmakeEditPlan plan = model.planReplace(list, oldValue, newValue);
            if (!plan.ok())
            {
                return plan.refusal;
            }
            *edits += plan.edits;
        }
        return {};
    }, [&](const SuCmakeFileModel& before, const SuCmakeFileModel& after) -> QString
    {
        QStringList expected;
        for (const QString& candidate : sourceValues(before, target))
        {
            expected.append(sameValue(candidate, oldValue) ? normalizePath(newValue) : candidate);
        }
        if (normalized(expected) == sourceValues(after, target))
        {
            return {};
        }
        return tr("The edit would corrupt the target's source list; nothing was changed.");
    }, &changed, batch);
    return changed;
}

void SuCmakeProjectSync::moveFile(const QString& oldPath, const QString& newPath, Batch* batch)
{
    const bool oldIsSource = SuCmakeFileModel::isSourcePath(oldPath);
    const bool newIsSource = SuCmakeFileModel::isSourcePath(newPath);
    if (!oldIsSource && !newIsSource)
    {
        return;
    }
    // Renaming a source to a non-source name (demo.cpp.bak) means it leaves the target; the
    // reverse renames a file that was not listed into one that is.
    if (oldIsSource && !newIsSource)
    {
        removeFile(oldPath, batch);
        return;
    }
    if (!oldIsSource && newIsSource)
    {
        addFile(newPath, batch);
        return;
    }
    const QString oldBuild = nearestBuildFile(oldPath);
    const QString newBuild = nearestBuildFile(newPath);

    if (!oldBuild.isEmpty() && oldBuild == newBuild)
    {
        const QString oldValue = relativePath(oldBuild, oldPath);
        const QString newValue = relativePath(oldBuild, newPath);
        const int failuresBefore = batch->failures.value(oldBuild).size();
        if (replaceInBuildFile(oldBuild, oldValue, newValue, batch))
        {
            batch->added.append(newPath);
            return;
        }
        if (batch->failures.value(oldBuild).size() != failuresBefore)
        {
            return; // The rename was refused; an add would be a second, wrong repair.
        }
        // Not listed in that file: treat the new path as created.
        addFile(newPath, batch);
        return;
    }

    if (!oldBuild.isEmpty())
    {
        removeFile(oldPath, batch);
    }
    addFile(newPath, batch);
}

void SuCmakeProjectSync::moveDirectory(const QString& oldPath, const QString& newPath, Batch* batch)
{
    const QString parentBuild = nearestBuildFile(oldPath);
    if (!parentBuild.isEmpty())
    {
        const QString oldValue = relativePath(parentBuild, oldPath);
        const QString newValue = relativePath(parentBuild, newPath);
        if (!oldValue.isEmpty() && oldValue != QLatin1String(".") && oldValue != newValue)
        {
            mutate(parentBuild,
                   [&](const SuCmakeFileModel& model, QList<SuTextEdit>* edits) -> QString
            {
                if (model.hasErrors())
                {
                    return tr("The build file has a syntax error; it was not modified.");
                }
                // The parent's add_subdirectory() entry.
                for (const SuCmakeCommand& command : model.commandsNamed(QStringLiteral("add_subdirectory")))
                {
                    if (command.arguments.isEmpty() || !sameValue(command.arguments.first().value, oldValue))
                    {
                        continue;
                    }
                    const SuCmakeEditPlan plan = model.planRenameSubdirectory(command, newValue);
                    if (!plan.ok())
                    {
                        return plan.refusal;
                    }
                    *edits += plan.edits;
                }
                // A FILE_SET that includes the moved directory itself (BASE_DIRS build).
                for (const SuCmakeSourceList& list : model.sourceLists())
                {
                    if (list.baseDirectories.isEmpty())
                    {
                        continue;
                    }
                    const SuCmakeEditPlan plan = model.planReplaceArguments(list.baseDirectories, oldValue, newValue);
                    if (!plan.ok())
                    {
                        return plan.refusal;
                    }
                    *edits += plan.edits;
                }
                return {};
            }, [&](const SuCmakeFileModel& before, const SuCmakeFileModel& after) -> QString
            {
                if (countAddSubdirectory(after, newValue) == countAddSubdirectory(before, oldValue) &&
                    countAddSubdirectory(after, oldValue) == 0 &&
                    countBaseDirectories(after, newValue) == countBaseDirectories(before, oldValue) &&
                    countBaseDirectories(after, oldValue) == 0)
                {
                    return {};
                }
                return tr("The edit would corrupt the directory references; nothing was changed.");
            }, nullptr, batch);
        }
    }

    // Every file under the new directory: the nearest build file may be the same one (only the
    // relative path changed) or a different one (the entry moves with the file).
    QDirIterator iterator { newPath, QDir::Files, QDirIterator::Subdirectories };
    const QDir newRoot { newPath };
    while (iterator.hasNext())
    {
        const QString file = iterator.next();
        if (!SuCmakeFileModel::isSourcePath(file))
        {
            continue;
        }
        const QString suffix = newRoot.relativeFilePath(file);
        const QString oldFile = QDir { oldPath }.filePath(suffix);
        const QString oldBuild = nearestBuildFile(oldFile);
        const QString newBuild = nearestBuildFile(file);
        if (oldBuild.isEmpty() && newBuild.isEmpty())
        {
            continue;
        }
        if (oldBuild == newBuild)
        {
            // Same build file: rename the entry in place. A directory that has its own
            // CMakeLists.txt keeps every relative path and produces no edit.
            const QString oldValue = relativePath(oldBuild, oldFile);
            const QString newValue = relativePath(newBuild, file);
            if (oldValue != newValue)
            {
                replaceInBuildFile(oldBuild, oldValue, newValue, batch);
            }
            continue;
        }
        // Across build files: only an entry that was managed before moves with the file.
        if (!oldBuild.isEmpty() && removeFile(oldFile, batch))
        {
            addFile(file, batch);
        }
    }
}

bool SuCmakeProjectSync::mutate(const QString& buildFile,
                                const std::function<QString(const SuCmakeFileModel&, QList<SuTextEdit>*)>& plan,
                                const VerifyPlan& verify,
                                bool* changed,
                                Batch* batch)
{
    const auto refuse = [&](const QString& reason)
    {
        if (!reason.isEmpty())
        {
            batch->failures[buildFile].append(reason);
            return false;
        }
        return true;
    };

    auto* editorService = SuServices::get<SuEditorService>();
    SuEditor* editor = editorService ? editorService->editorForFile(buildFile) : nullptr;
    if (editor)
    {
        const SuCmakeFileModel model { normalizedText(editor->text()) };
        QList<SuTextEdit> edits;
        const QString refusal = plan(model, &edits);
        if (!refuse(refusal))
        {
            return false;
        }
        if (edits.isEmpty())
        {
            return true;
        }
        if (verify && !edits.isEmpty())
        {
            const auto afterText = model.textAfterEdits(edits);
            if (!afterText.has_value())
            {
                return refuse(tr("The build file changed while the edit was planned; it was not modified."));
            }
            const SuCmakeFileModel after { *afterText };
            if (after.hasErrors())
            {
                return refuse(tr("The edit would leave the build file invalid; it was not modified."));
            }
            const QString reason = verify(model, after);
            if (!reason.isEmpty())
            {
                return refuse(reason);
            }
        }
        if (editor->applyTextEdits(edits) != edits.size())
        {
            return refuse(tr("The build file changed while it was being edited; the change was not applied."));
        }
        if (changed)
        {
            *changed = true;
        }
        return true;
    }

    QFile file { buildFile };
    if (!file.open(QIODevice::ReadOnly))
    {
        return refuse(tr("The build file could not be read."));
    }
    const SuTextEncoding::Decoded decoded =
        SuTextEncoding::decode(file.readAll(), SuTextEncoding::defaultForPath(buildFile), false);
    file.close();
    if (!decoded.ok)
    {
        return refuse(tr("The build file could not be decoded with its encoding."));
    }
    const QString text = normalizedText(decoded.text);

    const SuCmakeFileModel model { text };
    QList<SuTextEdit> edits;
    const QString refusal = plan(model, &edits);
    if (!refuse(refusal))
    {
        return false;
    }
    if (edits.isEmpty())
    {
        return true;
    }
    if (verify && !edits.isEmpty())
    {
        const auto afterText = model.textAfterEdits(edits);
        if (!afterText.has_value())
        {
            return refuse(tr("The build file changed while the edit was planned; it was not modified."));
        }
        const SuCmakeFileModel after { *afterText };
        if (after.hasErrors())
        {
            return refuse(tr("The edit would leave the build file invalid; it was not modified."));
        }
        const QString reason = verify(model, after);
        if (!reason.isEmpty())
        {
            return refuse(reason);
        }
    }

    // SuDocument normalizes the same way the model did, keeps the BOM/newline convention, and
    // re-checks each edit's expected text, so a concurrent external change is refused.
    SuDocument document;
    if (!document.load(buildFile))
    {
        return refuse(tr("The build file could not be read."));
    }
    if (document.applyTextEdits(edits) != edits.size())
    {
        return refuse(tr("The build file changed while it was being written; the change was not applied."));
    }
    QString saveError;
    if (!document.save(&saveError))
    {
        return refuse(saveError.isEmpty() ? tr("The build file could not be saved.") : saveError);
    }
    if (changed)
    {
        *changed = true;
    }
    return true;
}

QT_END_NAMESPACE
