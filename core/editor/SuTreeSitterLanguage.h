// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuGlobal.h"
#include "SuSyntaxTree.h"

#include <QByteArray>
#include <QHash>
#include <QString>

struct TSLanguage;

QT_BEGIN_NAMESPACE

/**
 * @struct SuTreeSitterLanguage
 * @brief The tree-sitter language data a document needs: grammar, queries and limits.
 *
 * @details The engine classes never name a grammar. A language plugin fills this value and the
 * document syntax session owns it. Queries are keyed by purpose (`highlights`, `folds`), so
 * consumers add data rather than engine code. captureRoles overrides the default capture
 * vocabulary, which suTreeSitterCaptureRole() describes.
 */
struct SuTreeSitterLanguage
{
    using GrammarFn = const TSLanguage* (*)();

    QString id;                                      ///< "cpp"; used in log messages.
    GrammarFn grammarFn { nullptr };                 ///< e.g. &tree_sitter_cpp.
    QHash<QString, QByteArray> queries;              ///< query purpose -> .scm contents.
    QHash<QString, SuHighlightRole> captureRoles;    ///< language overrides of the default mapping.
    SuSyntaxTree::SourceNormalizer sourceNormalizer; ///< length-preserving parse mirror rewrite.
    int sizeLimit { SuSyntaxTreeDefaultSizeLimit };  ///< UTF-8 byte cap; -1 disables it.

    /// How a size-capped session (no tree) derives fold ranges. Brace languages keep the
    /// opening/closing lines visible; indentation-significant formats (YAML) hide the body.
    enum class FoldFallback
    {
        Indentation,
        Braces
    };
    FoldFallback foldFallback { FoldFallback::Indentation };
    bool foldBrackets { false };       ///< Brace fallback also folds `[`/`]` (JSON).
    bool foldPreprocessor { false };   ///< Brace fallback folds `#if`/`#ifdef`/`#ifndef` blocks.

    /**
     * @brief Prefix of a line comment (for example "//" or "#").
     * @details Consecutive single-line comments that start with this prefix are folded as one
     * paragraph once there are at least three lines. Empty disables comment-paragraph folding.
     */
    QString lineCommentPrefix;

    /**
     * @brief Asks the highlighter to let the language re-color individual captures by node text.
     * @details Queries are predicate-free by design, so a language cannot select a node by its
     * value (CMake keywords such as PRIVATE or FILE_SET are plain arguments). A language that
     * needs this sets the flag and overrides SuTreeSitterHighlighter::refineCaptureRole(); the
     * engine then calls it for every capture. Off by default, so languages that do not need it
     * (C/C++) pay nothing.
     */
    bool refineCaptureRoles { false };

    bool isValid() const
    {
        return !id.isEmpty() && grammarFn != nullptr;
    }

    /// Invokes the grammar function; nullptr when the language has no grammar.
    const TSLanguage* language() const
    {
        return grammarFn ? grammarFn() : nullptr;
    }

    /// The query for @p purpose, or an empty array when the language does not provide it.
    const QByteArray& query(const QString& purpose) const
    {
        static const QByteArray empty;
        const auto it = queries.constFind(purpose);
        return it == queries.cend() ? empty : it.value();
    }
};

/**
 * @brief Maps a tree-sitter capture name onto an editor highlight role.
 *
 * @details Exact overrides win, then the exact default, then the longest dotted prefix, so
 * `type.builtin` and `variable.parameter` resolve without listing every leaf. This default
 * vocabulary is the contract every language's highlights query is written against: comment,
 * string/char/escape, number, keyword, type, function, variable, constant, namespace,
 * preproc/preprocessor, macro and operator. Anything else (punctuation, brackets, attributes)
 * stays Normal and is deliberately not colored.
 */
GUSU_EXPORT SuHighlightRole suTreeSitterCaptureRole(const QString& capture,
                                                    const QHash<QString, SuHighlightRole>& overrides = {});

QT_END_NAMESPACE
