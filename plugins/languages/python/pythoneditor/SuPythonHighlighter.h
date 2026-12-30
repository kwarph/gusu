// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuHighlighter.h"

QT_BEGIN_NAMESPACE

class QTextDocument;

/**
 * @class SuPythonHighlighter
 * @brief The lexical Python fallback used when the tree-sitter session is unavailable or capped.
 *
 * @details It colors `#` comments, single/double/triple-quoted strings (the block state carries
 * an unterminated triple-quoted or backslash-continued string across lines), string prefixes
 * (r/b/f/u and combinations), numbers, keywords, builtins, function/class names, decorators,
 * function calls and attribute fields. Uppercase constants and classes are approximated.
 */
class SuPythonHighlighter : public SuHighlighter
{
    Q_OBJECT
public:
    explicit SuPythonHighlighter(QTextDocument* document);

protected:
    void highlightBlock(const QString& text) override;

private:
    int scanBlock(const QString& text, int initialState, bool formatRoles);
    static SuHighlightRole classify(const QString& token,
                                    const QString& text,
                                    int tokenEnd,
                                    bool functionName,
                                    bool className,
                                    bool decoratorName,
                                    bool afterDot);
};

QT_END_NAMESPACE
