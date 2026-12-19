// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCmakeEditorCreator.h"

#include "PluginInfo.h"

#include "SuCmakeEditor.h"
#include "SuCmakeProjectSync.h"
#include "SuCmakeTreeSitter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuProjectBuildFileSync.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuCmakeEditorCreator, SuEditorViewTypes::CmakeEditor)

QString SuCmakeEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuCmakeEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileText);
}

bool SuCmakeEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("cmake");
}

SuTextHighlightSpans SuCmakeEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suCmakeHighlightSnapshot(text);
}

QcwView* SuCmakeEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    // A historical snapshot editor is created live by SuEditorService::openSnapshot() with no
    // arguments and a null parent. Session restore calls the creator with the window as parent;
    // drop that tab instead of restoring an empty editor.
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuCmakeEditor { parent };
    const QString path = args.isEmpty() ? QString() : args.first().toString();
    if (!path.isEmpty() && !QFileInfo { path }.isFile())
    {
        delete editor;
        return nullptr;
    }
    if (!path.isEmpty())
    {
        editor->openPath(path);
    }

    if (auto* service = SuServices::get<SuEditorService>())
    {
        service->trackEditor(editor);
    }
    return editor;
}

bool SuCmakeEditorCreator::restoreLazily(const QList<QVariant>& args) const
{
    return !args.isEmpty() && QFileInfo { args.first().toString() }.isFile();
}

void SuCmakeEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("cmake");
    fileType.name = tr("CMake File");
    fileType.extensions = { QStringLiteral("cmake"), QStringLiteral("cmake.in") };
    // CMakeLists.txt shares the builtin txt suffix; only its exact name identifies it.
    fileType.fileNames = { QStringLiteral("CMakeLists.txt") };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::CmakeEditor });

    // The project build-file synchronizer ships with the same language plugin: it needs this
    // grammar and no other plugin may claim CMake.
    suRegisterProjectBuildFileSync(std::make_unique<SuCmakeProjectSync>());
}

QT_END_NAMESPACE
