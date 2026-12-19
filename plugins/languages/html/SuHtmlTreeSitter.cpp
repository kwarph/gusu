// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuHtmlTreeSitter.h"

#include "SuDocumentSyntax.h"
#include "SuSyntaxTree.h"
#include "SuTreeSitterHighlighter.h"

#include <QFile>
#include <QTextDocument>

#include <memory>

extern "C" const TSLanguage* tree_sitter_html(void);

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

const SuTreeSitterLanguage& suHtmlTreeSitterLanguage()
{
    static const SuTreeSitterLanguage language = []
    {
        SuTreeSitterLanguage language;
        language.id = QStringLiteral("html");
        language.grammarFn = &tree_sitter_html;
        language.queries.insert(QStringLiteral("highlights"),
                                queryText(QStringLiteral(":/gusu/treesitter/html/highlights.scm")));
        language.queries.insert(QStringLiteral("folds"), queryText(QStringLiteral(":/gusu/treesitter/html/folds.scm")));
        return language;
    }();
    return language;
}

SuTextHighlightSpans suHtmlHighlightSnapshot(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    QTextDocument document;
    document.setPlainText(text);

    std::unique_ptr<SuDocumentSyntax> syntax =
        std::make_unique<SuDocumentSyntax>(&document, suHtmlTreeSitterLanguage());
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
