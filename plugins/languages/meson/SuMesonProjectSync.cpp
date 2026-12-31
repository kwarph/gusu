// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMesonProjectSync.h"

#include "SuMesonFileModel.h"

#include "SuBuildSettings.h"
#include "SuDocument.h"
#include "SuTextEncoding.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuTextTypes.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{
constexpr QLatin1String MesonSettings { "build/meson" };
constexpr QLatin1String ManageKey { "manageBuildFiles" };

SuTextPosition endPosition(const QString& text)
{
    SuTextPosition end;
    for (const QChar c : text)
    {
        if (c == QLatin1Char('\n'))
        {
            ++end.line;
            end.character = 0;
        }
        else
        {
            ++end.character;
        }
    }
    return end;
}
} // namespace

SuMesonProjectSync::SuMesonProjectSync(QObject* parent) :
    QObject { parent }
{
}

bool SuMesonProjectSync::isAvailableFor(const QString& path) const
{
    return SuMesonFileModel::isSourcePath(path) && !buildFileFor(path).isEmpty();
}

bool SuMesonProjectSync::isManaging(const QString& path) const
{
    auto* project = SuProjectManager::instance() ? SuProjectManager::instance()->containingProject(path) : nullptr;
    return project && SuBuildSettings::option(project, MesonSettings, ManageKey, true).toBool();
}

bool SuMesonProjectSync::setManaging(const QString& path, bool enabled)
{
    auto* project = SuProjectManager::instance() ? SuProjectManager::instance()->containingProject(path) : nullptr;
    return project && project->setSettingValue(QStringLiteral("build/meson/manageBuildFiles"), enabled);
}

QString SuMesonProjectSync::actionText(const QString& path) const
{
    Q_UNUSED(path)
    return tr("Add Existing Files to meson.build...");
}

QString SuMesonProjectSync::fileDialogFilter(const QString& path) const
{
    Q_UNUSED(path)
    return tr("C/C++ sources and headers (*.c *.cc *.cpp *.cxx *.c++ *.h *.hh *.hpp *.hxx *.h++ *.inl *.ipp *.tpp)"
              ";;All files (*)");
}

SuProjectBuildFileSyncResult SuMesonProjectSync::addExistingFiles(const QStringList& files)
{
    Batch batch;
    for (const QString& file : files)
    {
        if (!SuMesonFileModel::isSourcePath(file))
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
    for (const QString& failure : batch.failures)
    {
        result.messages.append(failure);
    }
    return result;
}

void SuMesonProjectSync::pathsCreated(const QStringList& paths)
{
    Batch batch;
    for (const QString& path : paths)
    {
        if (managedFor(path) && isAvailableFor(path))
        {
            addFile(path, &batch);
        }
    }
}

void SuMesonProjectSync::pathsRemoved(const QStringList& paths)
{
    Batch batch;
    for (const QString& path : paths)
    {
        if (managedFor(path) && isAvailableFor(path))
        {
            removeFile(path, &batch);
        }
    }
}

void SuMesonProjectSync::pathsMoved(const QString& oldPath, const QString& newPath)
{
    if (!managedFor(oldPath) && !managedFor(newPath))
    {
        return;
    }
    Batch batch;
    if (QFileInfo { newPath }.isDir())
    {
        const QString buildFile = buildFileFor(oldPath);
        if (buildFile.isEmpty())
        {
            return;
        }
        const QString oldPrefix = relativeToBuildFile(buildFile, oldPath) + QLatin1Char('/');
        const QString newPrefix = relativeToBuildFile(buildFile, newPath) + QLatin1Char('/');
        for (int guard = 0; guard < 100; ++guard)
        {
            bool readable = false;
            const QString before = currentText(buildFile, &readable);
            if (!readable)
            {
                break;
            }
            const SuMesonFileModel model { before };
            if (model.hasErrors())
            {
                break;
            }
            const SuMesonSource* found = nullptr;
            for (const SuMesonSource& source : model.sources())
            {
                if (source.value.startsWith(oldPrefix))
                {
                    found = &source;
                    break;
                }
            }
            if (!found)
            {
                break;
            }
            const QString replacement = newPrefix + found->value.mid(oldPrefix.size());
            if (!apply(buildFile, before, model.withSourceReplaced(*found, replacement), &batch))
            {
                break;
            }
        }
        return;
    }
    moveFile(oldPath, newPath, &batch);
}

void SuMesonProjectSync::addFile(const QString& file, Batch* batch)
{
    const QString buildFile = buildFileFor(file);
    if (buildFile.isEmpty())
    {
        batch->skipped.append(file);
        batch->messages.append(tr("No meson.build covers %1.").arg(QFileInfo { file }.fileName()));
        return;
    }
    bool readable = false;
    const QString before = currentText(buildFile, &readable);
    if (!readable)
    {
        batch->failures.append(tr("%1 could not be read.").arg(buildFile));
        return;
    }
    const SuMesonFileModel model { before };
    if (model.hasErrors())
    {
        batch->failures.append(model.error());
        return;
    }
    if (model.targets().first().dynamic)
    {
        batch->failures.append(tr("The meson.build target uses variable or generated sources; it was not modified."));
        return;
    }
    const QString relative = relativeToBuildFile(buildFile, file);
    if (model.sourceFor(SuMesonFileModel::normalizePath(relative)))
    {
        batch->skipped.append(file);
        batch->messages.append(tr("%1 is already listed in meson.build.").arg(QFileInfo { file }.fileName()));
        return;
    }
    if (!apply(buildFile, before, model.withSourceAdded(relative), batch))
    {
        return;
    }
    if (!batch->added.contains(file))
    {
        batch->added.append(file);
    }
}

void SuMesonProjectSync::removeFile(const QString& file, Batch* batch)
{
    const QString buildFile = buildFileFor(file);
    if (buildFile.isEmpty())
    {
        return;
    }
    bool readable = false;
    const QString before = currentText(buildFile, &readable);
    if (!readable)
    {
        batch->failures.append(tr("%1 could not be read.").arg(buildFile));
        return;
    }
    const SuMesonFileModel model { before };
    if (model.hasErrors() || model.targets().first().dynamic)
    {
        return;
    }
    const SuMesonSource* source = model.sourceFor(SuMesonFileModel::normalizePath(relativeToBuildFile(buildFile, file)));
    if (!source)
    {
        return;
    }
    const QString after = model.withSourceRemoved(*source);
    if (after.isEmpty())
    {
        batch->failures.append(tr("The last source of the meson.build target was not removed."));
        return;
    }
    apply(buildFile, before, after, batch);
}

void SuMesonProjectSync::moveFile(const QString& oldPath, const QString& newPath, Batch* batch)
{
    const QString buildFile = buildFileFor(newPath);
    if (buildFile.isEmpty())
    {
        return;
    }
    bool readable = false;
    const QString before = currentText(buildFile, &readable);
    if (!readable)
    {
        return;
    }
    const SuMesonFileModel model { before };
    if (model.hasErrors() || model.targets().first().dynamic)
    {
        return;
    }
    const SuMesonSource* source =
        model.sourceFor(SuMesonFileModel::normalizePath(relativeToBuildFile(buildFile, oldPath)));
    if (!source)
    {
        return;
    }
    apply(buildFile, before, model.withSourceReplaced(*source, relativeToBuildFile(buildFile, newPath)), batch);
}

bool SuMesonProjectSync::apply(const QString& buildFile, const QString& before, const QString& after, Batch* batch)
{
    if (after.isEmpty() || after == before)
    {
        return false;
    }
    if (auto* service = SuServices::get<SuEditorService>())
    {
        if (auto* editor = service->editorForFile(buildFile))
        {
            if (editor->text() != before)
            {
                batch->failures.append(tr("meson.build changed while the edit was planned; it was not modified."));
                return false;
            }
            SuTextEdit edit;
            edit.range.start = {};
            edit.range.end = endPosition(before);
            edit.expected = before;
            edit.replacement = after;
            if (editor->applyTextEdits({ edit }) != 1)
            {
                batch->failures.append(tr("meson.build changed while it was being edited; the change was not applied."));
                return false;
            }
            return true;
        }
    }
    SuDocument document;
    if (!document.load(buildFile))
    {
        batch->failures.append(tr("%1 could not be read.").arg(buildFile));
        return false;
    }
    SuTextEdit edit;
    edit.range.start = {};
    edit.range.end = endPosition(before);
    edit.expected = before;
    edit.replacement = after;
    if (document.applyTextEdits({ edit }) != 1)
    {
        batch->failures.append(tr("meson.build changed on disk; it was not modified."));
        return false;
    }
    QString error;
    if (!document.save(&error))
    {
        batch->failures.append(error.isEmpty() ? tr("meson.build could not be saved.") : error);
        return false;
    }
    return true;
}

QString SuMesonProjectSync::currentText(const QString& buildFile, bool* ok) const
{
    if (auto* service = SuServices::get<SuEditorService>())
    {
        if (auto* editor = service->editorForFile(buildFile))
        {
            if (ok)
            {
                *ok = true;
            }
            return editor->text();
        }
    }
    QFile file { buildFile };
    if (!file.open(QIODevice::ReadOnly))
    {
        if (ok)
        {
            *ok = false;
        }
        return {};
    }
    const SuTextEncoding::Decoded decoded =
        SuTextEncoding::decode(file.readAll(), SuTextEncoding::defaultForPath(buildFile), false);
    if (ok)
    {
        *ok = decoded.ok;
    }
    return decoded.ok ? decoded.text : QString {};
}

QString SuMesonProjectSync::buildFileFor(const QString& path) const
{
    auto* manager = SuProjectManager::instance();
    auto* project = manager ? manager->containingProject(path) : nullptr;
    if (!project)
    {
        return {};
    }
    QDir directory = QFileInfo { path }.isDir() ? QDir { path } : QFileInfo { path }.absoluteDir();
    const QString root = QDir { project->location() }.absolutePath();
    while (true)
    {
        const QString candidate = directory.filePath(QStringLiteral("meson.build"));
        if (QFileInfo { candidate }.isFile())
        {
            return QFileInfo { candidate }.absoluteFilePath();
        }
        if (QDir { directory.absolutePath() }.absolutePath() == root)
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

QString SuMesonProjectSync::relativeToBuildFile(const QString& buildFile, const QString& path) const
{
    return QDir { QFileInfo { buildFile }.absolutePath() }.relativeFilePath(path);
}

bool SuMesonProjectSync::managedFor(const QString& path) const
{
    return isManaging(path);
}

QT_END_NAMESPACE
