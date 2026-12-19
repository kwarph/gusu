// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMakeTreeSitter.h"

#include "SuDocumentSyntax.h"
#include "SuSyntaxTree.h"
#include "SuTreeSitterHighlighter.h"

#include <QFile>
#include <QTextDocument>

#include <memory>

extern "C" const TSLanguage* tree_sitter_make(void);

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

const SuTreeSitterLanguage& suMakeTreeSitterLanguage()
{
    static const SuTreeSitterLanguage language = []
    {
        SuTreeSitterLanguage make;
        make.id = QStringLiteral("make");
        make.grammarFn = &tree_sitter_make;
        make.queries.insert(QStringLiteral("highlights"),
                             queryText(QStringLiteral(":/gusu/treesitter/make/highlights.scm")));
        make.queries.insert(QStringLiteral("folds"),
                             queryText(QStringLiteral(":/gusu/treesitter/make/folds.scm")));
        make.captureRoles.insert(QStringLiteral("conditional"), SuHighlightRole::Keyword);
        return make;
    }();
    return language;
}

SuTextHighlightSpans suMakeHighlightSnapshot(const QString& text)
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
        std::make_unique<SuDocumentSyntax>(&document, suMakeTreeSitterLanguage());
    if (!syntax->isAvailable())
    {
        return {};
    }
    auto highlighter = std::make_unique<SuTreeSitterHighlighter>(&document, syntax.get());
    if (!highlighter->isAvailable())
    {
        return {};
    }
    return highlighter->highlightPass();
}

QT_END_NAMESPACE
