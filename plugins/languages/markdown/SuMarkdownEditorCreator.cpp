// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMarkdownEditorCreator.h"

#include "PluginInfo.h"

#include "SuMarkdownEditor.h"
#include "SuMarkdownHighlighter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuMarkdownEditorCreator, SuEditorViewTypes::MarkdownEditor)

QString SuMarkdownEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuMarkdownEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewMarkdown);
}

bool SuMarkdownEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("markdown");
}

SuTextHighlightSpans SuMarkdownEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return SuMarkdownHighlighter::highlightSnapshot(text);
}

QcwView* SuMarkdownEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuMarkdownEditor { parent };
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

void SuMarkdownEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("markdown");
    fileType.name = tr("Markdown File");
    fileType.extensions = { QStringLiteral("md"), QStringLiteral("markdown") };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::MarkdownEditor });
}

QT_END_NAMESPACE
