// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuHighlighter.h"

QT_BEGIN_NAMESPACE

class QTextDocument;

/**
 * @class SuJsonHighlighter
 * @brief The lexical JSON/JSONC fallback used when the tree-sitter session is size-capped.
 *
 * @details It recognizes object keys (a string followed by a colon), string values, numbers,
 * true/false/null and single-line JSONC comments. It is stateless: a block comment spanning lines
 * is still left to the tree-sitter engine. The viewport range from SuHighlighter keeps format
 * ranges offscreen, so a large file can format only its visible blocks without a state pass.
 */
class SuJsonHighlighter : public SuHighlighter
{
    Q_OBJECT
public:
    explicit SuJsonHighlighter(QTextDocument* document);

protected:
    void highlightBlock(const QString& text) override;

private:
    void scanBlock(const QString& text, bool formatRoles);
};

QT_END_NAMESPACE
