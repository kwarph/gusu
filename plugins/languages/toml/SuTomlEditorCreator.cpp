// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTomlEditorCreator.h"

#include "PluginInfo.h"

#include "SuTomlEditor.h"
#include "SuTomlTreeSitter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuTomlEditorCreator, SuEditorViewTypes::TomlEditor)

QString SuTomlEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuTomlEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileText);
}

bool SuTomlEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("toml");
}

SuTextHighlightSpans SuTomlEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suTomlHighlightSnapshot(text);
}

QcwView* SuTomlEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    // A historical snapshot editor is created live by SuEditorService::openSnapshot() with no
    // arguments and a null parent. Session restore calls the creator with the window as parent;
    // drop that tab instead of restoring an empty editor.
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuTomlEditor { parent };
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

void SuTomlEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("toml");
    fileType.name = tr("TOML File");
    fileType.extensions = { QStringLiteral("toml") };
    fileType.fileNames = { QStringLiteral("Cargo.lock") };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::TomlEditor });
}

QT_END_NAMESPACE
