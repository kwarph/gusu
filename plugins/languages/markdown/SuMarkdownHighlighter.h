// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuHighlighter.h"
#include "SuTextHighlight.h"

QT_BEGIN_NAMESPACE

class QTextDocument;

/**
 * @class SuMarkdownHighlighter
 * @brief The Markdown source highlighter: headings, fences, links, inline code and markers.
 *
 * @details It is a lexical highlighter rather than a full parser. Fenced code blocks are the
 * only multi-line state; headings, blockquotes, list markers, inline code and link/image
 * delimiters are recognised within a block. Inside a fence every line is painted as code so a
 * Markdown document with a large code sample stays readable.
 */
class SuMarkdownHighlighter : public SuHighlighter
{
    Q_OBJECT
public:
    explicit SuMarkdownHighlighter(QTextDocument* document);

    /// The theme-independent roles of a text snapshot, for diff/History highlighting.
    static SuTextHighlightSpans highlightSnapshot(const QString& text);

protected:
    void highlightBlock(const QString& text) override;

private:
    void highlightInline(const QString& text,
                         int start,
                         int end,
                         bool format,
                         bool bold = false,
                         SuHighlightRole baseRole = SuHighlightRole::Normal);
    void highlightStrong(int start, int length, bool format, SuHighlightRole baseRole);
};

QT_END_NAMESPACE
