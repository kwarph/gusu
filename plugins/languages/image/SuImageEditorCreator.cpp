// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuImageEditorCreator.h"

#include "PluginInfo.h"
#include "SuImageEditor.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuImageEditorCreator, SuEditorViewTypes::ImageEditor)

QString SuImageEditorCreator::defaultWindowTitle() const
{
    return tr("Image");
}

QIcon SuImageEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileMedia);
}

QcwView* SuImageEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuImageEditor { parent };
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

bool SuImageEditorCreator::restoreLazily(const QList<QVariant>& args) const
{
    return !args.isEmpty() && QFileInfo { args.first().toString() }.isFile();
}

void SuImageEditorCreator::doRegisterContributions()
{
    SuFileType image;
    image.id = QStringLiteral("image");
    image.name = tr("Image File");
    image.text = false;
    image.extensions = { QStringLiteral("png"),  QStringLiteral("jpg"),  QStringLiteral("jpeg"), QStringLiteral("gif"),
                         QStringLiteral("bmp"),  QStringLiteral("webp"), QStringLiteral("ico"),  QStringLiteral("tif"),
                         QStringLiteral("tiff"), QStringLiteral("svg") };
    SuFileTypeRegistry* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(image);
    registry->associateEditor(image.id, QString(SuEditorViewTypes::ImageEditor));
}

QT_END_NAMESPACE
