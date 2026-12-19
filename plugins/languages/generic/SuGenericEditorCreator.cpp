// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuGenericEditorCreator.h"

#include "PluginInfo.h"
#include "SuTextEditor.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuGenericEditorCreator, SuEditorViewTypes::GenericEditor)

QString SuGenericEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuGenericEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::File);
}

QcwView* SuGenericEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    // A historical snapshot editor is created live by SuEditorService::openSnapshot() with no
    // arguments and a null parent. On session restore the creator is called with the window as
    // parent; drop that tab instead of restoring an empty "Untitled" editor.
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuTextEditor { parent };

    const QString path = args.isEmpty() ? QString() : args.first().toString();
    if (!path.isEmpty() && !QFileInfo { path }.isFile())
    {
        // Session restore can retain a debug frame's synthetic source path; do not create a tab
        // for a file that does not exist.
        delete editor;
        return nullptr;
    }
    if (!path.isEmpty())
    {
        editor->openPath(path);
    }

    // Session restore also lands here, so tracking here is what makes the restored editors
    // visible to editorForFile() and the project lifecycle.
    if (auto* service = SuServices::get<SuEditorService>())
    {
        service->trackEditor(editor);
    }

    return editor;
}

bool SuGenericEditorCreator::restoreLazily(const QList<QVariant>& args) const
{
    return !args.isEmpty() && QFileInfo { args.first().toString() }.isFile();
}

void SuGenericEditorCreator::doRegisterContributions()
{
    // No file type claims a generic editor; it is the fallback for everything unclaimed.
    SuFileTypeRegistry::instance()->setDefaultEditor(QString(SuEditorViewTypes::GenericEditor));
}

QT_END_NAMESPACE
