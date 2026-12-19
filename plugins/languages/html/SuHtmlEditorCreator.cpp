// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuHtmlEditorCreator.h"

#include "PluginInfo.h"

#include "SuHtmlEditor.h"
#include "SuHtmlTreeSitter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuHtmlEditorCreator, SuEditorViewTypes::HtmlEditor)

QString SuHtmlEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuHtmlEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileText);
}

bool SuHtmlEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("html");
}

SuTextHighlightSpans SuHtmlEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suHtmlHighlightSnapshot(text);
}

QcwView* SuHtmlEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuHtmlEditor { parent };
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

void SuHtmlEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("html");
    fileType.name = tr("HTML File");
    fileType.extensions = { QStringLiteral("html"), QStringLiteral("htm") };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::HtmlEditor });
}

QT_END_NAMESPACE
