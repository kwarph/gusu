// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// md4c -> HTML renderer: extended CommonMark features, heading ids, code-block copy wrappers and
// HTML pass-through.

#include "SuMarkdownRenderer.h"

#include <QGuiApplication>
#include <QTextStream>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}
} // namespace

int main(int argc, char** argv)
{
    // QTextHtmlParser (used for the heading plain text) accesses QFontDatabase for <code> and
    // QGuiApplication::palette() for links, so the renderer needs a GUI application instance.
    // Without one Qt 6.10.1 on Windows crashes while rendering the first heading.
    QGuiApplication app { argc, argv };

    const QString markdown = QStringLiteral("# Title\n"
                                            "\n"
                                            "- [x] done\n"
                                            "- [ ] open\n"
                                            "\n"
                                            "| a | b |\n"
                                            "| --- | --- |\n"
                                            "| 1 | 2 |\n"
                                            "\n"
                                            "~~gone~~ and https://example.com/page\n"
                                            "\n"
                                            "```cpp\n"
                                            "int main() { return 0; }\n"
                                            "```\n"
                                            "\n"
                                            "<div class=\"raw\">raw html</div>\n"
                                            "\n"
                                            "## **Bold** `code`\n"
                                            "\n"
                                            "# Title\n");

    const SuMarkdownRenderer::Result result = SuMarkdownRenderer::render(markdown);
    const QString html = result.html;
    check(html.contains(QStringLiteral("<h1 id=\"title\">Title</h1>")), QStringLiteral("heading gets a stable id"));
    check(html.contains(QStringLiteral("id=\"title-1\"")), QStringLiteral("a duplicate heading gets a numeric suffix"));
    check(html.contains(QStringLiteral("id=\"bold-code\"")), QStringLiteral("heading id uses the rendered text"));
    check(html.contains(QStringLiteral("task-list-item-checkbox")), QStringLiteral("task list checkbox is emitted"));
    check(html.contains(QStringLiteral("<table>")), QStringLiteral("Markdown table is rendered"));
    check(html.contains(QStringLiteral("<div class=\"gusu-table-wrap\"><table>")) &&
              html.contains(QStringLiteral("</table></div>")),
          QStringLiteral("tables are wrapped in a horizontal scroller"));
    check(html.contains(QStringLiteral("<del>gone</del>")), QStringLiteral("strikethrough is rendered"));
    check(html.contains(QStringLiteral("href=\"https://example.com/page\"")),
          QStringLiteral("permissive autolink becomes an anchor"));
    check(html.contains(QStringLiteral("<pre><code class=\"language-cpp\">")),
          QStringLiteral("fenced code keeps its language class"));
    check(html.contains(QStringLiteral("class=\"gusu-code-block\"")),
          QStringLiteral("code blocks are wrapped for the copy link"));
    check(html.contains(QStringLiteral("href=\"gusu-copy:0\"")),
          QStringLiteral("the first code block gets copy index 0"));
    check(html.contains(QStringLiteral("<div class=\"raw\">raw html</div>")),
          QStringLiteral("raw HTML is passed through"));
    check(result.codeBlocks.size() == 1 && result.codeBlocks.at(0) == QStringLiteral("int main() { return 0; }"),
          QStringLiteral("code block text is decoded for copying"));
    check(!result.html.contains(QStringLiteral("data-md4c-heading")),
          QStringLiteral("the internal heading marker does not leak into the HTML"));
    check(result.headings.size() == 3, QStringLiteral("one metadata entry per Markdown heading"));
    if (result.headings.size() == 3)
    {
        check(result.headings.at(0).id == QStringLiteral("title") &&
                  result.headings.at(1).id == QStringLiteral("bold-code") &&
                  result.headings.at(2).id == QStringLiteral("title-1"),
              QStringLiteral("heading ids are returned in document order"));
        check(result.headings.at(0).text == QStringLiteral("Title") &&
                  result.headings.at(1).text == QStringLiteral("Bold code") && result.headings.at(0).level == 1 &&
                  result.headings.at(1).level == 2,
              QStringLiteral("heading metadata carries rendered text and levels"));
        check(result.headings.at(0).position == 2 && result.headings.at(0).textEnd == 7 &&
                  result.headings.at(0).lineStart == 0,
              QStringLiteral("heading metadata carries source positions"));
    }

    const int boldIndex = markdown.indexOf(QStringLiteral("## **Bold**"));
    const int duplicateIndex = markdown.lastIndexOf(QStringLiteral("# Title"));
    if (result.headings.size() == 3)
    {
        check(result.headings.at(1).position == boldIndex + 3 &&
                  result.headings.at(1).textEnd == markdown.indexOf(QLatin1Char('\n'), boldIndex),
              QStringLiteral("formatted heading positions cover the Markdown source text"));
        check(result.headings.at(2).position == duplicateIndex + 2,
              QStringLiteral("later headings map after earlier markup"));
    }

    const SuMarkdownRenderer::Result rawHtml = SuMarkdownRenderer::render(QStringLiteral("<h2>Raw</h2>\n\n# Real\n"));
    check(rawHtml.headings.size() == 1 && rawHtml.headings.at(0).text == QStringLiteral("Real"),
          QStringLiteral("raw HTML headings are not Markdown Outline rows"));
    check(rawHtml.html.contains(QStringLiteral("<h2 id=\"raw\">Raw</h2>")),
          QStringLiteral("raw HTML headings still receive a preview id"));
    check(rawHtml.headings.size() == 1 &&
              rawHtml.headings.at(0).position ==
                  QStringLiteral("<h2>Raw</h2>\n\n# Real\n").indexOf(QStringLiteral("Real")),
          QStringLiteral("a Markdown heading after a raw HTML heading keeps its source position"));
    check(rawHtml.html.contains(QStringLiteral("<h1 id=\"real\">Real</h1>")),
          QStringLiteral("the Markdown heading after raw HTML still gets an id"));

    const QString structured = QStringLiteral("引言\n\n> ## 引用 **标题**\n\n- ### 列表\n\nSetext\n------\n");
    const SuMarkdownRenderer::Result nested = SuMarkdownRenderer::render(structured);
    check(nested.headings.size() == 3,
          QStringLiteral("headings in blockquotes/lists and setext headings are reported"));
    if (nested.headings.size() == 3)
    {
        check(nested.headings.at(0).level == 2 && nested.headings.at(0).text == QStringLiteral("引用 标题") &&
                  nested.headings.at(0).id == QStringLiteral("引用-标题") &&
                  nested.headings.at(0).position == structured.indexOf(QStringLiteral("引用")),
              QStringLiteral("the blockquote heading keeps its text, id and UTF-16 position"));
        check(nested.headings.at(0).lineStart == structured.indexOf(QLatin1Char('>')),
              QStringLiteral("the blockquote heading's range starts at its physical line"));
        check(nested.headings.at(1).level == 3 && nested.headings.at(1).text == QStringLiteral("列表") &&
                  nested.headings.at(1).position == structured.indexOf(QStringLiteral("列表")),
              QStringLiteral("the list-item heading is reported with its source position"));
        const int setext = structured.indexOf(QStringLiteral("Setext"));
        check(nested.headings.at(2).level == 2 && nested.headings.at(2).text == QStringLiteral("Setext") &&
                  nested.headings.at(2).position == setext && nested.headings.at(2).textEnd == setext + 6 &&
                  nested.headings.at(2).lineStart == setext,
              QStringLiteral("the setext heading metadata covers its text line"));
    }

    const QString bom = QString(QChar(0xFEFF)) + QStringLiteral("# 标题\n");
    const SuMarkdownRenderer::Result withBom = SuMarkdownRenderer::render(bom);
    check(withBom.headings.size() == 1 && withBom.headings.at(0).position == bom.indexOf(QStringLiteral("标题")) &&
              !withBom.html.contains(QChar(0xFEFF)),
          QStringLiteral("a UTF-8 BOM is stripped and heading positions stay in input coordinates"));

    const SuMarkdownRenderer::Result escaped = SuMarkdownRenderer::render(QStringLiteral("```\na < b && c\n```\n"));
    check(escaped.codeBlocks.size() == 1 && escaped.codeBlocks.at(0) == QStringLiteral("a < b && c"),
          QStringLiteral("HTML entities in code are decoded for copying"));

    check(SuMarkdownRenderer::toHtml(QString()).isEmpty(), QStringLiteral("empty input produces empty output"));

    QTextStream { failures == 0 ? stdout : stderr }
        << (failures == 0 ? "All Markdown renderer checks passed.\n" : "Markdown renderer checks failed.\n");
    return failures == 0 ? 0 : 1;
}
