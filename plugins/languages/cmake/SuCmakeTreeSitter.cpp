// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCmakeTreeSitter.h"

#include "SuCmakeHighlighter.h"
#include "SuDocumentSyntax.h"
#include "SuHighlighter.h"
#include "SuSyntaxTree.h"
#include "SuTreeSitterHighlighter.h"

#include <QFile>
#include <QTextDocument>

#include <memory>

extern "C" const TSLanguage* tree_sitter_cmake(void);

QT_BEGIN_NAMESPACE

namespace
{

QByteArray queryText(const QString& resource)
{
    QFile file { resource };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return file.readAll();
}

} // namespace

const SuTreeSitterLanguage& suCmakeTreeSitterLanguage()
{
    static const SuTreeSitterLanguage language = []
    {
        SuTreeSitterLanguage cmake;
        cmake.id = QStringLiteral("cmake");
        cmake.grammarFn = &tree_sitter_cmake;
        cmake.queries.insert(QStringLiteral("highlights"),
                             queryText(QStringLiteral(":/gusu/treesitter/cmake/highlights.scm")));
        cmake.queries.insert(QStringLiteral("folds"), queryText(QStringLiteral(":/gusu/treesitter/cmake/folds.scm")));
        // Source-list keywords are plain arguments; the plugin's highlighter re-colors them by
        // value (SuCmakeHighlighter::refineCaptureRole).
        cmake.refineCaptureRoles = true;
        return cmake;
    }();
    return language;
}

SuTextHighlightSpans suCmakeHighlightSnapshot(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    QTextDocument document;
    document.setPlainText(text);

    // Declaration order keeps the highlighter alive longer than the session and the session
    // longer than the document, which is what SuDocumentSyntax requires.
    std::unique_ptr<SuDocumentSyntax> syntax =
        std::make_unique<SuDocumentSyntax>(&document, suCmakeTreeSitterLanguage());
    if (!syntax->isAvailable())
    {
        return {};
    }
    auto highlighter = std::make_unique<SuCmakeHighlighter>(&document, syntax.get());
    if (!highlighter->isAvailable())
    {
        return {};
    }
    return highlighter->highlightPass();
}

QT_END_NAMESPACE
