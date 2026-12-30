// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The lexical Rust fallback: roles, nested block comments, raw strings across lines, lifetimes
// versus character literals, macro calls, attributes and viewport-driven formatting.

#include "SuRustHighlighter.h"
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

QColor colorAt(const QTextDocument& document, int lineNumber, const QString& token)
{
    QTextBlock block = document.firstBlock();
    for (int line = 1; line < lineNumber && block.isValid(); ++line)
    {
        block = block.next();
    }
    if (!block.isValid() || !block.layout())
    {
        return {};
    }
    const int index = block.text().indexOf(token);
    if (index < 0)
    {
        return {};
    }
    for (const QTextLayout::FormatRange& range : block.layout()->formats())
    {
        if (index >= range.start && index < range.start + range.length)
        {
            return range.format.foreground().color();
        }
    }
    return {};
}

QColor colorAtBlock(const QTextBlock& block, int position)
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
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-lexical-highlighter-test"));

    const SuEditorTheme lightTheme = SuEditorTheme::light();
    QTextDocument document;
    const QString source = QStringLiteral("// note\n"
                                          "fn add_bonus(score: u32) -> u32 {\n"
                                          "    let s = \"a // b\";\n"
                                          "    let raw = r#\"raw\n"
                                          "still raw // no comment\"#; let after_raw = 1;\n"
                                          "    let c = 'x';\n"
                                          "    let life: &'a str = \"x\";\n"
                                          "    /* outer /* nested */ still comment\n"
                                          "    */ let after = 1_000_u32;\n"
                                          "    assert_eq!(add_bonus(80), 85);\n"
                                          "    let ok = true;\n"
                                          "    #[test]\n"
                                          "    let v = obj.field;\n"
                                          "}\n");
    document.setPlainText(source);
    const QString original = document.toPlainText();

    SuRustHighlighter highlighter { &document };
    highlighter.setTheme(lightTheme);
    highlighter.rehighlight();
    document.adjustSize();

    check(colorAt(document, 1, QStringLiteral("// note")) == lightTheme.color(SuHighlightRole::Comment),
          QStringLiteral("a line comment uses the Comment role"));
    check(colorAt(document, 2, QStringLiteral("fn")) == lightTheme.color(SuHighlightRole::Keyword),
          QStringLiteral("keywords use the Keyword role"));
    check(colorAt(document, 2, QStringLiteral("add_bonus")) == lightTheme.color(SuHighlightRole::Function),
          QStringLiteral("a function definition name uses the Function role"));
    check(colorAt(document, 2, QStringLiteral("u32")) == lightTheme.color(SuHighlightRole::Builtin),
          QStringLiteral("a primitive type uses the Builtin role"));
    check(colorAt(document, 3, QStringLiteral("//")) == lightTheme.color(SuHighlightRole::String),
          QStringLiteral("comment markers inside a string stay String"));
    check(colorAt(document, 4, QStringLiteral("r#")) == lightTheme.color(SuHighlightRole::String) &&
              colorAt(document, 5, QStringLiteral("//")) == lightTheme.color(SuHighlightRole::String) &&
              colorAt(document, 5, QStringLiteral("let")) == lightTheme.color(SuHighlightRole::Keyword),
          QStringLiteral("a raw string spans lines and the code after it is highlighted again"));
    check(colorAt(document, 6, QStringLiteral("'x'")) == lightTheme.color(SuHighlightRole::String),
          QStringLiteral("a character literal uses the String role"));
    check(colorAt(document, 7, QStringLiteral("'a")) == lightTheme.color(SuHighlightRole::Type),
          QStringLiteral("a lifetime uses the Type role"));
    check(colorAt(document, 8, QStringLiteral("outer")) == lightTheme.color(SuHighlightRole::Comment) &&
              colorAt(document, 9, QStringLiteral("let")) == lightTheme.color(SuHighlightRole::Keyword) &&
              colorAt(document, 9, QStringLiteral("1_000_u32")) == lightTheme.color(SuHighlightRole::Number),
          QStringLiteral("nested block comments are tracked and code after the close is highlighted"));
    check(colorAt(document, 10, QStringLiteral("assert_eq")) == lightTheme.color(SuHighlightRole::Macro) &&
              colorAt(document, 10, QStringLiteral("add_bonus")) == lightTheme.color(SuHighlightRole::Function),
          QStringLiteral("a macro name and its function call use Macro and Function"));
    check(colorAt(document, 11, QStringLiteral("true")) == lightTheme.color(SuHighlightRole::Builtin),
          QStringLiteral("boolean literals use the Builtin role"));
    check(colorAt(document, 12, QStringLiteral("#[test]")) == lightTheme.color(SuHighlightRole::Preprocessor),
          QStringLiteral("attributes use the Preprocessor role"));
    check(colorAt(document, 13, QStringLiteral("field")) == lightTheme.color(SuHighlightRole::Field),
          QStringLiteral("a field access uses the Field role"));
    check(document.toPlainText() == original, QStringLiteral("highlighting does not change the document text"));

    // Viewport-driven formatting: only the visible range gets formats, while the lexer state
    // still advances through every block (the long block comment spans the whole gap).
    QTextDocument lazyDocument;
    QString lazyText = QStringLiteral("/* long comment\n");
    for (int line = 1; line < 120; ++line)
    {
        lazyText += QStringLiteral("comment line %1\n").arg(line);
    }
    lazyText += QStringLiteral("*/ fn visible() {}\n");
    lazyDocument.setPlainText(lazyText);
    SuRustHighlighter lazyHighlighter { &lazyDocument };
    lazyHighlighter.setViewportBlockRange(100, 101);
    lazyHighlighter.setTheme(lightTheme);
    lazyDocument.adjustSize();
    const QTextBlock lazyOffscreen = lazyDocument.findBlockByNumber(1);
    check(colorAtBlock(lazyDocument.findBlockByNumber(100), 0) == lightTheme.color(SuHighlightRole::Comment),
          QStringLiteral("a visible block inside an offscreen block comment is formatted"));
    check(!lazyOffscreen.layout() || lazyOffscreen.layout()->formats().isEmpty(),
          QStringLiteral("an offscreen block gets no format ranges"));

    lazyHighlighter.setViewportBlockRange(120, 120);
    lazyHighlighter.refreshVisibleBlocks();
    lazyDocument.adjustSize();
    check(colorAtBlock(lazyDocument.findBlockByNumber(120), 3) == lightTheme.color(SuHighlightRole::Keyword),
          QStringLiteral("scrolling into the terminator line formats the code after the comment"));

    return failures == 0 ? 0 : 1;
}
