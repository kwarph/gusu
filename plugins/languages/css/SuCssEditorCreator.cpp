// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCssEditorCreator.h"

#include "PluginInfo.h"

#include "SuCssEditor.h"
#include "SuCssTreeSitter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuCssEditorCreator, SuEditorViewTypes::CssEditor)

QString SuCssEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuCssEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileText);
}

bool SuCssEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("css");
}

SuTextHighlightSpans SuCssEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suCssHighlightSnapshot(text);
}

QcwView* SuCssEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuCssEditor { parent };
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

void SuCssEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("css");
    fileType.name = tr("CSS Stylesheet");
    fileType.extensions = { QStringLiteral("css") };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::CssEditor });
}

QT_END_NAMESPACE
