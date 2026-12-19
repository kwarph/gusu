// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuYamlEditorCreator.h"

#include "PluginInfo.h"

#include "SuYamlEditor.h"
#include "SuYamlTreeSitter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuYamlEditorCreator, SuEditorViewTypes::YamlEditor)

QString SuYamlEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuYamlEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileText);
}

bool SuYamlEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("yaml");
}

SuTextHighlightSpans SuYamlEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suYamlHighlightSnapshot(text);
}

QcwView* SuYamlEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    // A historical snapshot editor is created live by SuEditorService::openSnapshot() with no
    // arguments and a null parent. Session restore calls the creator with the window as parent;
    // drop that tab instead of restoring an empty editor.
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuYamlEditor { parent };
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

void SuYamlEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("yaml");
    fileType.name = tr("YAML File");
    fileType.extensions = { QStringLiteral("yaml"), QStringLiteral("yml") };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::YamlEditor });
}

QT_END_NAMESPACE
