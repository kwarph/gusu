// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuXmlEditorCreator.h"

#include "PluginInfo.h"

#include "SuXmlEditor.h"
#include "SuXmlTreeSitter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuXmlEditorCreator, SuEditorViewTypes::XmlEditor)

QString SuXmlEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuXmlEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileText);
}

bool SuXmlEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("xml");
}

SuTextHighlightSpans SuXmlEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suXmlHighlightSnapshot(text);
}

QcwView* SuXmlEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuXmlEditor { parent };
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

void SuXmlEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("xml");
    fileType.name = tr("XML File");
    fileType.extensions = { QStringLiteral("xml"), QStringLiteral("xsd"), QStringLiteral("xsl"), QStringLiteral("xslt"),
                            QStringLiteral("plist") };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::XmlEditor });
}

QT_END_NAMESPACE
