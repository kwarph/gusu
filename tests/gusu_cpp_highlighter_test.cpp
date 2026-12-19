// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The lexical C/C++ highlighter: roles, multi-line block comments, strings, Unicode positions and
// theme switching. It must never edit the document or the undo stack.

#include "SuCppHighlighter.h"
#include "SuEditorTheme.h"

#include <QApplication>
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

bool isItalicAt(const QTextBlock& block, int position)
{
    if (!block.isValid() || !block.layout())
    {
        return false;
    }
    for (const QTextLayout::FormatRange& range : block.layout()->formats())
    {
        if (position >= range.start && position < range.start + range.length)
        {
            return range.format.fontItalic();
        }
    }
    return false;
}

void layout(QTextDocument& document)
{
    document.adjustSize();
}

const SuEditorTheme lightTheme = SuEditorTheme::light();
const SuEditorTheme darkTheme = SuEditorTheme::dark();

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cpp-highlighter-test"));

    QTextDocument document;
    document.setPlainText(QStringLiteral("int main() { return 42; } // note\n"));
    SuCppHighlighter highlighter { &document };
    highlighter.setTheme(lightTheme);
    highlighter.rehighlight();
    layout(document);

    const QTextBlock first = document.firstBlock();
    check(colorAt(first, 0) == lightTheme.color(SuHighlightRole::Type),
          QStringLiteral("a builtin type takes the type color"));
    check(colorAt(first, 4) == lightTheme.color(SuHighlightRole::Function),
          QStringLiteral("an identifier followed by '(' is a function"));
    check(colorAt(first, 13) == lightTheme.color(SuHighlightRole::Keyword),
          QStringLiteral("a control keyword takes the keyword color"));
    check(colorAt(first, 20) == lightTheme.color(SuHighlightRole::Number),
          QStringLiteral("a number takes the number color"));
    check(colorAt(first, 26) == lightTheme.color(SuHighlightRole::Comment),
          QStringLiteral("a line comment takes the comment color"));
    check(isItalicAt(first, 26), QStringLiteral("comments are italic"));
    check(document.toPlainText() == QStringLiteral("int main() { return 42; } // note\n"),
          QStringLiteral("highlighting does not change the text"));
    check(!document.isUndoAvailable(), QStringLiteral("highlighting does not enter the undo stack"));

    // A block comment spans blocks; the code after its closing marker is highlighted again.
    QTextDocument blockCommentDocument;
    blockCommentDocument.setPlainText(QStringLiteral("/* first\nsecond */ int x;\n"));
    SuCppHighlighter blockCommentHighlighter { &blockCommentDocument };
    blockCommentHighlighter.setTheme(lightTheme);
    blockCommentHighlighter.rehighlight();
    layout(blockCommentDocument);
    const QTextBlock commentFirst = blockCommentDocument.firstBlock();
    const QTextBlock commentSecond = commentFirst.next();
    check(colorAt(commentFirst, 0) == lightTheme.color(SuHighlightRole::Comment) &&
              colorAt(commentSecond, 0) == lightTheme.color(SuHighlightRole::Comment),
          QStringLiteral("an unterminated block comment continues on the next block"));
    check(colorAt(commentSecond, 11) == lightTheme.color(SuHighlightRole::Type),
          QStringLiteral("code after a block-comment terminator is highlighted again"));

    // Escaped quotes stay inside one string literal.
    QTextDocument stringDocument;
    const QString stringText = QStringLiteral("const char* s = \"a\\\"b\";\n");
    stringDocument.setPlainText(stringText);
    SuCppHighlighter stringHighlighter { &stringDocument };
    stringHighlighter.setTheme(lightTheme);
    stringHighlighter.rehighlight();
    layout(stringDocument);
    const QTextBlock stringBlock = stringDocument.firstBlock();
    const int firstQuote = stringText.indexOf(QLatin1Char { '"' });
    check(colorAt(stringBlock, firstQuote) == lightTheme.color(SuHighlightRole::String) &&
              colorAt(stringBlock, firstQuote + 2) == lightTheme.color(SuHighlightRole::String),
          QStringLiteral("escaped quotes remain part of the string color"));

    // Preprocessor lines and the following code are independent.
    QTextDocument preprocessorDocument;
    preprocessorDocument.setPlainText(QStringLiteral("#include <vector>\nint x;\n"));
    SuCppHighlighter preprocessorHighlighter { &preprocessorDocument };
    preprocessorHighlighter.setTheme(lightTheme);
    preprocessorHighlighter.rehighlight();
    layout(preprocessorDocument);
    check(colorAt(preprocessorDocument.firstBlock(), 0) == lightTheme.color(SuHighlightRole::Preprocessor),
          QStringLiteral("a preprocessor directive takes the preprocessor color"));
    const QString includeLine = preprocessorDocument.firstBlock().text();
    check(colorAt(preprocessorDocument.firstBlock(), includeLine.indexOf(QLatin1Char('<'))) ==
              lightTheme.color(SuHighlightRole::String),
          QStringLiteral("an angle-bracket include path is a string in the fallback too"));
    check(colorAt(preprocessorDocument.firstBlock().next(), 0) == lightTheme.color(SuHighlightRole::Type),
          QStringLiteral("the line after a preprocessor directive is normal code"));

    // UTF-16 positions: the comment spans Chinese characters and the next line remains correct.
    QTextDocument unicodeDocument;
    unicodeDocument.setPlainText(QStringLiteral("// 中文注释\nint x;\n"));
    SuCppHighlighter unicodeHighlighter { &unicodeDocument };
    unicodeHighlighter.setTheme(lightTheme);
    unicodeHighlighter.rehighlight();
    layout(unicodeDocument);
    check(colorAt(unicodeDocument.firstBlock(), 3) == lightTheme.color(SuHighlightRole::Comment),
          QStringLiteral("a Unicode comment is colored at its UTF-16 position"));
    check(colorAt(unicodeDocument.firstBlock().next(), 0) == lightTheme.color(SuHighlightRole::Type),
          QStringLiteral("Unicode text does not shift the next line's highlight"));

    // A single-line raw string is not treated as a comment.
    QTextDocument rawDocument;
    rawDocument.setPlainText(QStringLiteral("auto s = R\"(a // not a comment)\";\n"));
    SuCppHighlighter rawHighlighter { &rawDocument };
    rawHighlighter.setTheme(lightTheme);
    rawHighlighter.rehighlight();
    layout(rawDocument);
    const QTextBlock rawBlock = rawDocument.firstBlock();
    const int slashes = rawDocument.toPlainText().indexOf(QStringLiteral("//"));
    check(colorAt(rawBlock, slashes) == lightTheme.color(SuHighlightRole::String),
          QStringLiteral("comment markers inside a raw string stay string-colored"));

    // Viewport-driven formatting: a large document formats only the visible block range but the
    // lexer state still advances through every offscreen block (the long block comment here
    // spans the whole gap), and scrolling re-applies the newly visible blocks.
    QTextDocument lazyDocument;
    QString lazyText = QStringLiteral("/* long comment\n");
    for (int line = 1; line < 120; ++line)
    {
        lazyText += QStringLiteral("comment line %1\n").arg(line);
    }
    lazyText += QStringLiteral("*/ int after;\n");
    lazyDocument.setPlainText(lazyText);
    SuCppHighlighter lazyHighlighter { &lazyDocument };
    lazyHighlighter.setViewportBlockRange(100, 101);
    lazyHighlighter.setTheme(lightTheme);
    layout(lazyDocument);
    const QTextBlock lazyVisible = lazyDocument.findBlockByNumber(100);
    const QTextBlock lazyOffscreen = lazyDocument.findBlockByNumber(1);
    check(colorAt(lazyVisible, 0) == lightTheme.color(SuHighlightRole::Comment),
          QStringLiteral("a visible block inside an offscreen block comment is formatted"));
    check(!lazyOffscreen.layout() || lazyOffscreen.layout()->formats().isEmpty(),
          QStringLiteral("an offscreen block gets no format ranges"));

    lazyHighlighter.setViewportBlockRange(120, 120);
    lazyHighlighter.refreshVisibleBlocks();
    layout(lazyDocument);
    const QTextBlock lazyAfter = lazyDocument.findBlockByNumber(120);
    check(colorAt(lazyAfter, 3) == lightTheme.color(SuHighlightRole::Type),
          QStringLiteral("scrolling into the terminator line formats the code after the comment"));

    // Theme switching rehighlights with the dark table.
    int contentsChanges = 0;
    int contentEdits = 0;
    QObject::connect(&document, &QTextDocument::contentsChanged, &document, [&contentsChanges]()
    {
        ++contentsChanges;
    });
    QObject::connect(&document, &QTextDocument::contentsChange, &document, [&contentEdits](int, int, int)
    {
        ++contentEdits;
    });
    highlighter.setTheme(darkTheme);
    // rehighlight() emits contentsChanged but no text edit; SuLspEditorSupport compares the
    // text with its last synchronized text for exactly this case.
    check(contentsChanges > 0, QStringLiteral("a theme switch reports a document-changed signal"));
    check(contentEdits == 0, QStringLiteral("a theme switch does not report a text edit"));
    layout(document);
    check(colorAt(first, 0) == darkTheme.color(SuHighlightRole::Type),
          QStringLiteral("switching to the dark theme changes the type color"));
    check(colorAt(first, 26) == darkTheme.color(SuHighlightRole::Comment),
          QStringLiteral("switching to the dark theme changes the comment color"));

    return failures == 0 ? 0 : 1;
}
