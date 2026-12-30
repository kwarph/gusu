// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonTreeSitter.h"

#include <QFile>

extern "C" const TSLanguage* tree_sitter_python(void);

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

const SuTreeSitterLanguage& suPythonTreeSitterLanguage()
{
    static const SuTreeSitterLanguage language = []
    {
        SuTreeSitterLanguage python;
        python.id = QStringLiteral("python");
        python.grammarFn = &tree_sitter_python;
        python.lineCommentPrefix = QStringLiteral("#");
        python.foldFallback = SuTreeSitterLanguage::FoldFallback::Indentation;
        python.queries.insert(QStringLiteral("highlights"),
                              queryText(QStringLiteral(":/gusu/treesitter/python/highlights.scm")));
        python.queries.insert(QStringLiteral("folds"), queryText(QStringLiteral(":/gusu/treesitter/python/folds.scm")));
        python.captureRoles.insert(QStringLiteral("type.builtin"), SuHighlightRole::Builtin);
        python.captureRoles.insert(QStringLiteral("variable.builtin"), SuHighlightRole::Builtin);
        python.captureRoles.insert(QStringLiteral("constant.builtin"), SuHighlightRole::Builtin);
        python.refineCaptureRoles = true;
        return python;
    }();
    return language;
}

QT_END_NAMESPACE
