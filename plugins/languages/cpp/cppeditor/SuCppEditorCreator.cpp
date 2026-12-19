// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppEditorCreator.h"

#include "PluginInfo.h"

#include <QFileInfo>
#include "SuCppEditor.h"
#include "SuCppEditorPreferencesPage.h"
#include "SuCppIncludeSync.h"
#include "SuCppSnapshotHighlighter.h"

#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuProjectIncludeSync.h"
#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QDir>

#include <QcwPreferencesManager.h>

#include <memory>

QT_BEGIN_NAMESPACE

namespace
{
/**
 * @brief Confidence that an extension-less file is a C/C++ header.
 *
 * @details The registry only asks this for a path with no suffix, which is exactly the
 * standard-library/Qt/Eigen case: `vector`, `QString`, `Eigen/Core`. A header is recognized by
 * C/C++-specific constructs, not by a single token: a document may quote one `#include`, so
 * outside an include-like directory two independent signals are required. A shebang rules the
 * file out outright, which keeps extension-less scripts out of the C++ editor.
 */
int suCppHeaderScore(const QString& path, const QByteArray& head)
{
    if (head.isEmpty() || head.startsWith("#!"))
    {
        return 0;
    }

    const QString normalized = QDir::fromNativeSeparators(path);
    const bool includePath =
        normalized.contains(QLatin1String("/include/")) || normalized.contains(QLatin1String("/inc/")) ||
        normalized.contains(QLatin1String("/c++/")) || normalized.contains(QLatin1String("/eigen3/")) ||
        normalized.contains(QLatin1String("/Qt"));

    int score = 0;
    if (head.contains("#pragma once"))
    {
        score += 2;
    }
    if (head.contains("#ifndef") && (head.contains("_H") || head.contains("_HPP") || head.contains("_INCLUDED")))
    {
        score += 2;
    }
    if (head.contains("#include"))
    {
        score += 1;
    }
    if (head.contains("namespace") && head.contains('{'))
    {
        score += 2;
    }
    if (head.contains("template") && head.contains('<'))
    {
        score += 2;
    }
    if (head.contains("extern \"C\""))
    {
        score += 2;
    }
    if (head.contains("std::"))
    {
        score += 1;
    }
    if (head.contains("#define") || head.contains("#ifdef") || head.contains("#ifndef") || head.contains("#endif"))
    {
        score += 1;
    }
    if (head.contains("class ") || head.contains("struct ") || head.contains("enum ") || head.contains("union "))
    {
        score += 1;
    }
    if (head.contains("typedef") || head.contains("constexpr") || head.contains("inline "))
    {
        score += 1;
    }

    if (score >= 2 || (includePath && score >= 1))
    {
        return score;
    }
    return 0;
}
} // namespace

QCW_PLUGIN_IMPLEMENT(SuCppEditorCreator, SuEditorViewTypes::CppEditor)

QString SuCppEditorCreator::defaultWindowTitle() const
{
    return tr("Editor");
}

QIcon SuCppEditorCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::FileCode);
}

bool SuCppEditorCreator::supportsPath(const QString& path) const
{
    return !path.isEmpty() && SuFileTypeRegistry::instance()->fileTypeForPath(path) == QStringLiteral("cpp");
}

SuTextHighlightSpans SuCppEditorCreator::highlight(const QString& path, const QString& text) const
{
    Q_UNUSED(path)
    return suCppHighlightSnapshot(text);
}

QcwView* SuCppEditorCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    // A historical snapshot editor is created live by SuEditorService::openSnapshot() with no
    // arguments and a null parent. On session restore the creator is called with the window as
    // parent; drop that tab instead of restoring an empty "Untitled" editor.
    if (args.isEmpty() && parent)
    {
        return nullptr;
    }

    auto* editor = new SuCppEditor { parent };

    // args[1] is the language context the editor service passes for navigation-opened files.
    // Session restore creates the editor with the path alone, so the context is optional.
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

bool SuCppEditorCreator::restoreLazily(const QList<QVariant>& args) const
{
    return !args.isEmpty() && QFileInfo { args.first().toString() }.isFile();
}

void SuCppEditorCreator::doRegisterContributions()
{
    SuFileType fileType;
    fileType.id = QStringLiteral("cpp");
    fileType.name = tr("C/C++ Source File");
    fileType.extensions = {
        QStringLiteral("c"),   QStringLiteral("cc"),  QStringLiteral("cpp"), QStringLiteral("cxx"),
        QStringLiteral("c++"), QStringLiteral("h"),   QStringLiteral("hh"),  QStringLiteral("hpp"),
        QStringLiteral("hxx"), QStringLiteral("h++"), QStringLiteral("inl"), QStringLiteral("ipp"),
        QStringLiteral("tpp"), QStringLiteral("tcc"), QStringLiteral("h.in"),
    };
    // System and framework headers such as <vector> or <QString> have no suffix; the content
    // probe is the only suffix-independent way to claim them for this editor.
    fileType.contentScore = suCppHeaderScore;

    auto* registry = SuFileTypeRegistry::instance();
    registry->registerFileType(fileType);
    registry->associateEditor(fileType.id, QString { SuEditorViewTypes::CppEditor });

    SuServices::add<SuProjectIncludeSync>(std::make_unique<SuCppIncludeSync>());

    if (!preferencesManager->getPage(QStringLiteral("editor/cpp")))
    {
        auto* page = new SuCppEditorPreferencesPage;
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }
}

QT_END_NAMESPACE
