// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuHighlighter.h"

QT_BEGIN_NAMESPACE

class QTextDocument;

/**
 * @class SuRustHighlighter
 * @brief The lexical Rust fallback used when the tree-sitter session is unavailable or capped.
 *
 * @details It colors line comments, nested block comments, regular/raw/byte string literals,
 * character literals and lifetimes, numbers, keywords, primitive types, attributes, macros,
 * function definitions/calls and field accesses. An uppercase identifier is a constant or
 * constructor (Builtin), matching the tree-sitter value refinement. The fallback keeps the
 * nesting depth of an unterminated block comment and the delimiter of an unterminated raw
 * string in the block state, so both constructs survive line breaks.
 *
 * It is approximate by construction: user-defined types and variables in type positions are
 * not resolved, and a multi-line attribute is colored only through the end of its line.
 */
class SuRustHighlighter : public SuHighlighter
{
    Q_OBJECT
public:
    explicit SuRustHighlighter(QTextDocument* document);

protected:
    void highlightBlock(const QString& text) override;

private:
    int scanBlock(const QString& text, int initialState, bool formatRoles);
    static SuHighlightRole
    classify(const QString& token, const QString& text, int tokenEnd, bool functionName, bool macroName, bool afterDot);
};

QT_END_NAMESPACE
