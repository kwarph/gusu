// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuHighlighter.h"

QT_BEGIN_NAMESPACE

class QTextDocument;

/// True when @p token is one of the C++ keywords the lexical and tree-sitter highlighters share.
GUSU_EXPORT bool suCppIsKeyword(const QString& token);

/**
 * @class SuCppHighlighter
 * @brief The lexical C/C++ highlighter used as the viewport fallback engine.
 *
 * @details It colors comments, strings, numbers, preprocessor lines, keywords, builtin types,
 * builtin constants, function-looking identifiers and macro-like uppercase names. It keeps one
 * block state bit for an unterminated block comment. Type, namespace and variable resolution is
 * provided by the tree-sitter engine.
 */
class GUSU_EXPORT SuCppHighlighter : public SuHighlighter
{
    Q_OBJECT
public:
    explicit SuCppHighlighter(QTextDocument* document);

protected:
    void highlightBlock(const QString& text) override;

private:
    /// Scans one block and returns its ending lexer state. @p formatRoles is false for offscreen
    /// blocks: they only advance the block-comment state for the viewport-driven mode.
    int scanBlock(const QString& text, int initialState, bool formatRoles);

    static SuHighlightRole classify(const QString& token, const QString& text, int tokenEnd);
};

QT_END_NAMESPACE
