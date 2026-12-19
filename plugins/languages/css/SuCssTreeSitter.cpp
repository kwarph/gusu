// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCssTreeSitter.h"

#include "SuDocumentSyntax.h"
#include "SuSyntaxTree.h"
#include "SuTreeSitterHighlighter.h"

#include <QFile>
#include <QTextDocument>

#include <memory>

extern "C" const TSLanguage* tree_sitter_css(void);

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

const SuTreeSitterLanguage& suCssTreeSitterLanguage()
{
    static const SuTreeSitterLanguage language = []
    {
        SuTreeSitterLanguage language;
        language.id = QStringLiteral("css");
        language.grammarFn = &tree_sitter_css;
        language.queries.insert(QStringLiteral("highlights"),
                                queryText(QStringLiteral(":/gusu/treesitter/css/highlights.scm")));
        language.queries.insert(QStringLiteral("folds"), queryText(QStringLiteral(":/gusu/treesitter/css/folds.scm")));
        return language;
    }();
    return language;
}

SuTextHighlightSpans suCssHighlightSnapshot(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    QTextDocument document;
    document.setPlainText(text);

    std::unique_ptr<SuDocumentSyntax> syntax = std::make_unique<SuDocumentSyntax>(&document, suCssTreeSitterLanguage());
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
