// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QList>
#include <QString>
#include <QStringList>

/**
 * @class SuMarkdownRenderer
 * @brief Renders Markdown source to HTML with md4c, ready for SuHtmlView.
 *
 * @details Uses md4c's extended CommonMark features: tables, task lists, strikethrough, permissive autolinks,
 * admonitions and footnotes, with raw HTML passed through. A single md4c parse
 * produces both the HTML and the Markdown heading metadata consumed by the Outline:
 *
 * - every Markdown heading is reported with its level, rendered text, generated `id` and source
 *   offsets (UTF-16 character offsets in the input) through Result::headings;
 * - every heading in the final HTML (including raw HTML `<hN>` headings) gets a stable `id` (slug
 *   from its rendered text, `-1`/`-2` for duplicates) so in-page links and
 *   SuHtmlView::scrollToAnchor() work. Headings that do not come from Markdown are not included in
 *   Result::headings;
 * - every `<pre><code>` block is wrapped in a `.gusu-code-block` with a `.gusu-copy-code` link
 *   (`gusu-copy:N`) and its decoded text is returned in Result::codeBlocks. The Markdown editor
 *   handles that scheme in its link handler and copies the mapping entry.
 *
 * The renderer is independent of the editor UI; SuHtmlView can display Result::html directly.
 */
class SuMarkdownRenderer
{
public:
    struct Heading
    {
        int level { 1 };
        QString text;        ///< Rendered heading text (without Markdown markers).
        QString id;          ///< Generated id, or empty when the heading has no slug.
        int position { 0 };  ///< First character of the heading text.
        int textEnd { 0 };   ///< One past the last character of the heading text.
        int lineStart { 0 }; ///< First character of the physical source line.
    };

    struct Result
    {
        QString html;
        QStringList codeBlocks;
        /// Markdown headings in document order. Raw HTML headings are not included.
        QList<Heading> headings;
    };

    SuMarkdownRenderer() = delete;

    /// Renders @p markdown, including heading ids and code-block copy links.
    /// @note Heading plain text is extracted through Qt's HTML parser, so a QGuiApplication must
    /// exist (the GUI application already provides one; console tools and QCoreApplication-only
    /// tests must construct one too).
    static Result render(const QString& markdown);

    /// Convenience wrapper for render(markdown).html.
    static QString toHtml(const QString& markdown);
};
