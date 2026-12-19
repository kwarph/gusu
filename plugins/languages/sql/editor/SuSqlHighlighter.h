// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuHighlighter.h"

QT_BEGIN_NAMESPACE

class QTextDocument;

/**
 * @class SuSqlHighlighter
 * @brief The lexical SQL fallback used when the tree-sitter session is size-capped.
 *
 * @details It recognizes `--` line comments, single-line block comments, quoted strings
 * and identifiers, numbers, common SQL keywords/types and function calls. It is stateless, so
 * a block comment that spans lines is left to the tree-sitter engine; the viewport range from
 * SuHighlighter keeps format ranges offscreen, so a large file formats only its visible blocks
 * without a state pass.
 */
class SuSqlHighlighter : public SuHighlighter
{
    Q_OBJECT
public:
    explicit SuSqlHighlighter(QTextDocument* document);

protected:
    void highlightBlock(const QString& text) override;

private:
    void scanBlock(const QString& text, bool formatRoles);
};

QT_END_NAMESPACE
