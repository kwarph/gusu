// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMesonTreeSitter.h"

#include "SuDocumentSyntax.h"
#include "SuSyntaxTree.h"
#include "SuTreeSitterHighlighter.h"

#include <QFile>
#include <QTextDocument>

#include <memory>

extern "C" const TSLanguage* tree_sitter_meson(void);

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

const SuTreeSitterLanguage& suMesonTreeSitterLanguage()
{
    static const SuTreeSitterLanguage language = []
    {
        SuTreeSitterLanguage meson;
        meson.id = QStringLiteral("meson");
        meson.grammarFn = &tree_sitter_meson;
        meson.queries.insert(QStringLiteral("highlights"),
                             queryText(QStringLiteral(":/gusu/treesitter/meson/highlights.scm")));
        meson.queries.insert(QStringLiteral("folds"),
                             queryText(QStringLiteral(":/gusu/treesitter/meson/folds.scm")));
        // tree-sitter-meson names control-flow captures conditional/repeat and booleans boolean;
        // the generic vocabulary has no such roles.
        meson.captureRoles.insert(QStringLiteral("conditional"), SuHighlightRole::Keyword);
        meson.captureRoles.insert(QStringLiteral("repeat"), SuHighlightRole::Keyword);
        meson.captureRoles.insert(QStringLiteral("boolean"), SuHighlightRole::Builtin);
        return meson;
    }();
    return language;
}

SuTextHighlightSpans suMesonHighlightSnapshot(const QString& text)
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
        std::make_unique<SuDocumentSyntax>(&document, suMesonTreeSitterLanguage());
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
