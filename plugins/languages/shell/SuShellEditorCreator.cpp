// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuShellEditorCreator.h"

#include "PluginInfo.h"

#include "SuShellEditor.h"
#include "SuShellTreeSitter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QFileInfo>
#include <QList>

namespace
{
bool isShellName(const QByteArray& token)
{
    const qsizetype slash = token.lastIndexOf('/');
    const QByteArray name = slash >= 0 ? token.mid(slash + 1) : token;
    return name == "sh" || name == "bash" || name == "zsh" || name == "ksh" || name == "dash";
}

bool hasShellShebang(const QByteArray& head)
{
    if (!head.startsWith("#!"))
    {
        return false;
    }
    const qsizetype newline = head.indexOf('\n');
    const QByteArray line = (newline < 0 ? head : head.left(newline)).mid(2).simplified();
    const QList<QByteArray> tokens = line.split(' ');
    if (tokens.isEmpty())
    {
        return false;
    }
    if (isShellName(tokens.first()))
    {
        return true;
    }
    const qsizetype slash = tokens.first().lastIndexOf('/');
    const QByteArray firstBase = slash >= 0 ? tokens.first().mid(slash + 1) : tokens.first();
    if (firstBase != "env")
    {
        return false;
    }
    for (qsizetype index = 1; index < tokens.size(); ++index)
    {
        const QByteArray& token = tokens.at(index);
        if (token == "-u" || token == "-C" || token == "--unset" || token == "--chdir")
        {
            ++index;
            continue;
        }
        if (token.startsWith('-') || token.contains('='))
        {
            continue;
        }
        return isShellName(token);
    }
    return false;
}
} // namespace

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuShellEditorCreator, SuEditorViewTypes::ShellEditor)

QString SuShellEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuShellEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileText);
}

bool SuShellEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("shell");
}

SuTextHighlightSpans SuShellEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suShellHighlightSnapshot(text);
}

QcwView* SuShellEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuShellEditor { parent };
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

void SuShellEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("shell");
    fileType.name = tr("Shell Script");
    fileType.extensions = { QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("zsh"),
                            QStringLiteral("ksh") };
    fileType.fileNames = { QStringLiteral(".bashrc"), QStringLiteral(".bash_profile"), QStringLiteral(".bash_login"),
                           QStringLiteral(".zshrc"),  QStringLiteral(".zprofile"),     QStringLiteral(".zlogin") };
    fileType.contentScore = [](const QString&, const QByteArray& head)
    {
        return hasShellShebang(head) ? 8 : 0;
    };

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::ShellEditor });
}

QT_END_NAMESPACE
