// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSqlTreeSitter.h"

#include "SuDocumentSyntax.h"
#include "SuSyntaxTree.h"
#include "SuTreeSitterHighlighter.h"

#include <QFile>
#include <QTextDocument>

#include <memory>

extern "C" const TSLanguage* tree_sitter_sql(void);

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

const SuTreeSitterLanguage& suSqlTreeSitterLanguage()
{
    static const SuTreeSitterLanguage language = []
    {
        SuTreeSitterLanguage language;
        language.id = QStringLiteral("sql");
        language.grammarFn = &tree_sitter_sql;
        language.foldFallback = SuTreeSitterLanguage::FoldFallback::Braces;
        language.foldBrackets = true;
        language.lineCommentPrefix = QStringLiteral("--");
        language.queries.insert(QStringLiteral("highlights"),
                                queryText(QStringLiteral(":/gusu/treesitter/sql/highlights.scm")));
        language.queries.insert(QStringLiteral("folds"), queryText(QStringLiteral(":/gusu/treesitter/sql/folds.scm")));
        language.captureRoles.insert(QStringLiteral("attribute"), SuHighlightRole::Keyword);
        language.captureRoles.insert(QStringLiteral("storageclass"), SuHighlightRole::Keyword);
        language.captureRoles.insert(QStringLiteral("conditional"), SuHighlightRole::Keyword);
        language.captureRoles.insert(QStringLiteral("boolean"), SuHighlightRole::Builtin);
        language.captureRoles.insert(QStringLiteral("parameter"), SuHighlightRole::Variable);
        language.captureRoles.insert(QStringLiteral("float"), SuHighlightRole::Number);
        return language;
    }();
    return language;
}

SuTextHighlightSpans suSqlHighlightSnapshot(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    QTextDocument document;
    document.setPlainText(text);

    // Declaration order keeps the highlighter alive longer than the session and the session
    // longer than the document, which is what SuDocumentSyntax requires.
    std::unique_ptr<SuDocumentSyntax> syntax = std::make_unique<SuDocumentSyntax>(&document, suSqlTreeSitterLanguage());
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
