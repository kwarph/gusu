// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMesonEditorCreator.h"

#include "PluginInfo.h"

#include "SuMesonEditor.h"
#include "SuMesonProjectSync.h"
#include "SuMesonTreeSitter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuProjectBuildFileSync.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuMesonEditorCreator, SuEditorViewTypes::MesonEditor)

QString SuMesonEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuMesonEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileText);
}

bool SuMesonEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("meson");
}

SuTextHighlightSpans SuMesonEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suMesonHighlightSnapshot(text);
}

QcwView* SuMesonEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    // A historical snapshot editor is created live by SuEditorService::openSnapshot() with no
    // arguments and a null parent. Session restore calls the creator with the window as parent;
    // drop that tab instead of restoring an empty editor.
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuMesonEditor { parent };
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

void SuMesonEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("meson");
    fileType.name = tr("Meson Build File");
    // Meson project files have no dedicated suffix; only the exact names identify them.
    fileType.fileNames = { QStringLiteral("meson.build"), QStringLiteral("meson.options"),
                           QStringLiteral("meson_options.txt") };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::MesonEditor });

    // The host router owns one backend per language; CMake registers its own in gscmakeeditor.
    suRegisterProjectBuildFileSync(std::make_unique<SuMesonProjectSync>());
}

QT_END_NAMESPACE
