// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMakeEditorCreator.h"

#include "PluginInfo.h"

#include "SuMakeEditor.h"
#include "SuMakeTreeSitter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuMakeEditorCreator, SuEditorViewTypes::MakeEditor)

QString SuMakeEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuMakeEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileText);
}

bool SuMakeEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("make");
}

SuTextHighlightSpans SuMakeEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suMakeHighlightSnapshot(text);
}

QcwView* SuMakeEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    // A historical snapshot editor is created live by SuEditorService::openSnapshot() with no
    // arguments and a null parent. Session restore calls the creator with the window as parent;
    // drop that tab instead of restoring an empty editor.
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuMakeEditor { parent };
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

void SuMakeEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("make");
    fileType.name = tr("Make Build File");
    // Make project files have no dedicated suffix; only the exact names identify them.
    fileType.fileNames = { QStringLiteral("GNUmakefile"), QStringLiteral("Makefile"),
                           QStringLiteral("makefile") };
    fileType.extensions = { QStringLiteral("mk") };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::MakeEditor });
}

QT_END_NAMESPACE
