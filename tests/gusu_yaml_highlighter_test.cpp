// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The lexical YAML fallback: block scalar bodies stay plain, nested header-like lines inside a
// scalar are content, and scrolling near the end of a large indented file scans the prefix once
// instead of walking it again for every visible block.

#include "SuEditorTheme.h"
#include "SuYamlHighlighter.h"

#include <QApplication>
#include <QCoreApplication>
#include <QColor>
#include <QElapsedTimer>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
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

QColor colorAt(const QTextBlock& block, int position)
{
    if (!block.isValid() || !block.layout())
    {
        return {};
    }
    for (const QTextLayout::FormatRange& range : block.layout()->formats())
    {
        if (position >= range.start && position < range.start + range.length)
        {
            return range.format.foreground().color();
        }
    }
    return {};
}

bool hasFormat(const QTextBlock& block)
{
    if (!block.isValid() || !block.layout())
    {
        return false;
    }
    const QString text = block.text();
    for (const QTextLayout::FormatRange& range : block.layout()->formats())
    {
        for (int index = range.start; index < range.start + range.length && index < text.size(); ++index)
        {
            // Highlighters now always tint visible whitespace glyphs; that is not a syntax role.
            if (!text.at(index).isSpace())
            {
                return true;
            }
        }
    }
    return false;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-yaml-highlighter-test"));
    const SuEditorTheme light = SuEditorTheme::light();

    {
        QTextDocument document;
        document.setPlainText(QStringLiteral("root: |\n"
                                             "  first\n"
                                             "  nested: |\n"
                                             "    deeper\n"
                                             "  last\n"
                                             "next: value\n"));
        document.adjustSize();

        SuYamlHighlighter highlighter { &document };
        highlighter.setViewportBlockRange(0, document.blockCount() - 1);
        highlighter.setTheme(light);

        check(!hasFormat(document.findBlockByNumber(1)),
              QStringLiteral("a block scalar body line is left unformatted"));
        check(!hasFormat(document.findBlockByNumber(2)),
              QStringLiteral("a header-looking line inside a block scalar is still content"));
        check(!hasFormat(document.findBlockByNumber(3)),
              QStringLiteral("a deeper line inside a nested block scalar stays unformatted"));
        check(!hasFormat(document.findBlockByNumber(4)),
              QStringLiteral("the last body line of the scalar stays unformatted"));
        check(colorAt(document.findBlockByNumber(5), 1) == light.color(SuHighlightRole::Field),
              QStringLiteral("normal highlighting resumes after the scalar"));
        check(colorAt(document.findBlockByNumber(5), 7) == light.color(SuHighlightRole::String),
              QStringLiteral("a normal scalar after the block scalar is highlighted"));

        // Changing the header back to a normal value must invalidate the classification cache.
        document.setPlainText(QStringLiteral("root: value\n"
                                             "  first\n"
                                             "  nested: |\n"
                                             "    deeper\n"
                                             "  last\n"
                                             "next: value\n"));
        document.adjustSize();
        highlighter.setViewportBlockRange(0, document.blockCount() - 1);
        highlighter.setTheme(light);

        check(hasFormat(document.findBlockByNumber(1)),
              QStringLiteral("a former block scalar body is highlighted after the edit"));
        check(!hasFormat(document.findBlockByNumber(3)),
              QStringLiteral("a new block scalar body is left unformatted after the edit"));
        check(hasFormat(document.findBlockByNumber(4)),
              QStringLiteral("a line outside the edited block scalar is highlighted after the edit"));
    }

    {
        // The old per-visible-block backward scan walked the whole prefix for each block on the
        // first refresh at the end and again for every new scroll window. A 60k-line indented
        // list makes that quadratic cost obvious while the prefix scan stays a single linear
        // pass followed by vector lookups.
        constexpr int LineCount = 60000;
        constexpr int VisibleBlocks = 80;
        constexpr int ScrollWindows = 10;
        constexpr int ScrollStep = 60;

        QString text;
        text.reserve(LineCount * 16 + 16);
        text += QStringLiteral("root:\n");
        for (int index = 0; index < LineCount; ++index)
        {
            text += QStringLiteral("  item");
            text += QString::number(index);
            text += QStringLiteral(": value\n");
        }

        QTextDocument document;
        document.setPlainText(text);
        document.adjustSize();

        SuYamlHighlighter highlighter { &document };
        highlighter.setThemeWithoutRehighlight(light);

        int lastBlock = document.blockCount() - 1;
        while (lastBlock > 0 && document.findBlockByNumber(lastBlock).text().isEmpty())
        {
            --lastBlock;
        }
        int windowEnd = lastBlock;
        highlighter.setViewportBlockRange(qMax(0, windowEnd - VisibleBlocks + 1), windowEnd);

        QElapsedTimer timer;
        timer.start();
        highlighter.refreshVisibleBlocks();
        for (int window = 1; window < ScrollWindows && windowEnd > 0; ++window)
        {
            windowEnd = qMax(0, windowEnd - ScrollStep);
            highlighter.setViewportBlockRange(qMax(0, windowEnd - VisibleBlocks + 1), windowEnd);
            highlighter.refreshVisibleBlocks();
        }
        const qint64 elapsed = timer.elapsed();

        check(colorAt(document.findBlockByNumber(lastBlock), 2) == light.color(SuHighlightRole::Field),
              QStringLiteral("the end of the large YAML list is highlighted"));
        check(elapsed < 5000,
              QStringLiteral("scrolling near the end scans the block-scalar prefix once (%1 ms)").arg(elapsed));
    }

    return failures == 0 ? 0 : 1;
}
