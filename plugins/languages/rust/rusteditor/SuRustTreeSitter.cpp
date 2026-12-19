// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustTreeSitter.h"

#include <QFile>

extern "C" const TSLanguage* tree_sitter_rust(void);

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

const SuTreeSitterLanguage& suRustTreeSitterLanguage()
{
    static const SuTreeSitterLanguage language = []
    {
        SuTreeSitterLanguage rust;
        rust.id = QStringLiteral("rust");
        rust.grammarFn = &tree_sitter_rust;
        rust.lineCommentPrefix = QStringLiteral("//");
        rust.foldFallback = SuTreeSitterLanguage::FoldFallback::Braces;
        rust.queries.insert(QStringLiteral("highlights"),
                            queryText(QStringLiteral(":/gusu/treesitter/rust/highlights.scm")));
        rust.queries.insert(QStringLiteral("folds"), queryText(QStringLiteral(":/gusu/treesitter/rust/folds.scm")));
        // The default vocabulary maps comment/string/number/type/function/variable/keyword; these
        // are the Rust-specific names it does not know.
        rust.captureRoles.insert(QStringLiteral("type.builtin"), SuHighlightRole::Builtin);
        rust.captureRoles.insert(QStringLiteral("variable.builtin"), SuHighlightRole::Builtin);
        rust.captureRoles.insert(QStringLiteral("function.macro"), SuHighlightRole::Macro);
        rust.captureRoles.insert(QStringLiteral("attribute"), SuHighlightRole::Preprocessor);
        rust.captureRoles.insert(QStringLiteral("label"), SuHighlightRole::Type);
        rust.refineCaptureRoles = true;
        return rust;
    }();
    return language;
}

QT_END_NAMESPACE
