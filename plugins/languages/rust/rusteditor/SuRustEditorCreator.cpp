// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustEditorCreator.h"

#include "PluginInfo.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuRustEditor.h"
#include "SuRustSnapshotHighlighter.h"
#include "SuServices.h"

#include <QFileInfo>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuRustEditorCreator, SuEditorViewTypes::RustEditor)

QString SuRustEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuRustEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileCode);
}

bool SuRustEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("rust");
}

SuTextHighlightSpans SuRustEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suRustHighlightSnapshot(text);
}

QcwView* SuRustEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    // A historical snapshot editor is created live by SuEditorService::openSnapshot() with no
    // arguments and a null parent. On session restore the creator is called with the window as
    // parent; drop that tab instead of restoring an empty "Untitled" editor.
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuRustEditor { parent };

    // args[1] is the language context the editor service passes for navigation-opened files.
    if (args.size() > 1)
    {
        editor->setLanguageContextPath(args.at(1).toString());
    }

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

bool SuRustEditorCreator::restoreLazily(const QList<QVariant>& args) const
{
    return !args.isEmpty() && QFileInfo { args.first().toString() }.isFile();
}

void SuRustEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("rust");
    fileType.name = tr("Rust Source File");
    fileType.extensions = { QStringLiteral("rs") };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::RustEditor });
}

QT_END_NAMESPACE
