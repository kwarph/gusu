// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Python syntax highlighting: the curated tree-sitter query, value refinements and the lexical
// fallback for large/unavailable grammars.

#include "SuDocumentSyntax.h"
#include "SuEditorTheme.h"
#include "SuFoldingController.h"
#include "SuHighlighter.h"
#include "SuPythonHighlighter.h"
#include "SuPythonTreeSitterHighlighter.h"
#include "SuTreeSitterLanguage.h"

#include <QApplication>
#include <QFile>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>

extern "C" const TSLanguage* tree_sitter_python(void);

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

QByteArray readFile(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray {};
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
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    SuTreeSitterLanguage language;
    language.id = QStringLiteral("python");
    language.grammarFn = &tree_sitter_python;
    language.lineCommentPrefix = QStringLiteral("#");
    language.queries.insert(QStringLiteral("highlights"), readFile(QStringLiteral(GUSU_PYTHON_HIGHLIGHTS)));
    language.queries.insert(QStringLiteral("folds"), readFile(QStringLiteral(GUSU_PYTHON_FOLDS)));
    language.captureRoles.insert(QStringLiteral("type.builtin"), SuHighlightRole::Builtin);
    language.captureRoles.insert(QStringLiteral("variable.builtin"), SuHighlightRole::Builtin);
    language.captureRoles.insert(QStringLiteral("constant.builtin"), SuHighlightRole::Builtin);
    language.refineCaptureRoles = true;

    const QString source = QStringLiteral("# comment\n"
                                          "import os\n"
                                          "MAX_SIZE = 3\n"
                                          "def add_bonus(score: int, bonus: int) -> int:\n"
                                          "    \"\"\"doc\"\"\"\n"
                                          "    total = score + bonus\n"
                                          "    print(total)\n"
                                          "    return total\n"
                                          "\n"
                                          "class Holder:\n"
                                          "    def value(self) -> int:\n"
                                          "        self.item = 1\n"
                                          "        return self.item\n"
                                          "\n"
                                          "f = lambda x: x\n");

    QTextDocument document;
    document.setPlainText(source);
    SuDocumentSyntax syntax { &document, language };
    check(syntax.isAvailable(), QStringLiteral("the Python grammar accepts the sample"));
    check(syntax.query(QStringLiteral("folds")) != nullptr, QStringLiteral("the Python folds query compiles"));

    SuFoldingController folding { &document, &syntax };
    const SuFoldRange* functionFold = folding.rangeStartingAt(3);
    check(functionFold && functionFold->endBlock == 7 && !functionFold->keepLastLine,
          QStringLiteral("a function fold starts at def and hides the last return line"));
    check(folding.rangeStartingAt(4) == nullptr,
          QStringLiteral("a function body has no duplicate fold marker on its first statement"));
    const SuFoldRange* classFold = folding.rangeStartingAt(9);
    check(classFold && classFold->endBlock == 12 && !classFold->keepLastLine,
          QStringLiteral("a class fold starts at class and hides its whole body"));
    check(folding.foldAt(3) != nullptr && !document.findBlockByNumber(7).isVisible(),
          QStringLiteral("folding a Python function hides its final return line"));
    folding.unfoldAt(3);

    QTextDocument controlDocument;
    controlDocument.setPlainText(QStringLiteral("if a:\n"
                                                "    x = 1\n"
                                                "elif b:\n"
                                                "    y = 2\n"
                                                "else:\n"
                                                "    z = 3\n"
                                                "if single:\n"
                                                "    only()\n"
                                                "while flag:\n"
                                                "    flag = False\n"
                                                "try:\n"
                                                "    work()\n"
                                                "except ValueError:\n"
                                                "    handle()\n"
                                                "finally:\n"
                                                "    done()\n"));
    SuDocumentSyntax controlSyntax { &controlDocument, language };
    SuFoldingController controlFolding { &controlDocument, &controlSyntax };
    const SuFoldRange* conditional = controlFolding.rangeStartingAt(0);
    check(conditional && conditional->endBlock == 1 && !conditional->keepLastLine,
          QStringLiteral("an if folds only its own body from the if line"));
    const SuFoldRange* elif = controlFolding.rangeStartingAt(2);
    check(elif && elif->endBlock == 3 && !elif->keepLastLine, QStringLiteral("an elif clause has its own fold"));
    const SuFoldRange* elseClause = controlFolding.rangeStartingAt(4);
    check(elseClause && elseClause->endBlock == 5 && !elseClause->keepLastLine,
          QStringLiteral("an else clause has its own fold"));
    const SuFoldRange* singleIf = controlFolding.rangeStartingAt(6);
    check(singleIf && singleIf->endBlock == 7 && !singleIf->keepLastLine,
          QStringLiteral("a one-statement if body is foldable from the if line"));
    const SuFoldRange* whileStatement = controlFolding.rangeStartingAt(8);
    check(whileStatement && whileStatement->endBlock == 9 && !whileStatement->keepLastLine,
          QStringLiteral("a while loop folds from the while line"));
    const SuFoldRange* tryStatement = controlFolding.rangeStartingAt(10);
    check(tryStatement && tryStatement->endBlock == 11 && !tryStatement->keepLastLine,
          QStringLiteral("a try fold hides only the try body"));
    const SuFoldRange* exceptClause = controlFolding.rangeStartingAt(12);
    check(exceptClause && exceptClause->endBlock == 13 && !exceptClause->keepLastLine,
          QStringLiteral("an except clause has its own fold"));
    const SuFoldRange* finallyClause = controlFolding.rangeStartingAt(14);
    check(finallyClause && finallyClause->endBlock == 15 && !finallyClause->keepLastLine,
          QStringLiteral("a finally clause has its own fold"));
    check(controlFolding.rangeStartingAt(1) == nullptr && controlFolding.rangeStartingAt(3) == nullptr &&
              controlFolding.rangeStartingAt(7) == nullptr && controlFolding.rangeStartingAt(9) == nullptr &&
              controlFolding.rangeStartingAt(11) == nullptr && controlFolding.rangeStartingAt(13) == nullptr &&
              controlFolding.rangeStartingAt(15) == nullptr,
          QStringLiteral("Python suite statements do not create duplicate body-line fold markers"));
    check(controlFolding.foldAt(6) != nullptr && !controlDocument.findBlockByNumber(7).isVisible(),
          QStringLiteral("folding a one-statement if keeps the header and hides the body"));
    controlFolding.unfoldAt(6);
    check(controlFolding.foldAt(0) != nullptr && !controlDocument.findBlockByNumber(1).isVisible() &&
              controlDocument.findBlockByNumber(2).isVisible(),
          QStringLiteral("folding an if leaves its elif/else clauses visible"));
    controlFolding.unfoldAt(0);
    check(controlFolding.foldAt(10) != nullptr && !controlDocument.findBlockByNumber(11).isVisible() &&
              controlDocument.findBlockByNumber(12).isVisible() && controlDocument.findBlockByNumber(14).isVisible(),
          QStringLiteral("folding a try leaves except and finally visible"));
    controlFolding.unfoldAt(10);

    QTextDocument decoratedDocument;
    decoratedDocument.setPlainText(QStringLiteral("@decorator\n"
                                                  "def decorated():\n"
                                                  "    return 1\n"));
    SuDocumentSyntax decoratedSyntax { &decoratedDocument, language };
    SuFoldingController decoratedFolding { &decoratedDocument, &decoratedSyntax };
    check(decoratedFolding.rangeStartingAt(0) == nullptr && decoratedFolding.rangeStartingAt(1) != nullptr,
          QStringLiteral("a decorated function folds at def without a duplicate marker on the decorator"));

    QTextDocument commentDocument;
    commentDocument.setPlainText(QStringLiteral("# one\n"
                                                "# two\n"
                                                "# three\n"
                                                "# four\n"
                                                "value = 1\n"
                                                "# only\n"
                                                "# two lines\n"
                                                "other = 2\n"));
    SuDocumentSyntax commentSyntax { &commentDocument, language };
    SuFoldingController commentFolding { &commentDocument, &commentSyntax };
    const SuFoldRange* commentParagraph = commentFolding.rangeStartingAt(0);
    check(commentParagraph && commentParagraph->endBlock == 3 && !commentParagraph->keepLastLine &&
              commentParagraph->isComment,
          QStringLiteral("three or more consecutive # comments form one comment paragraph"));
    check(commentFolding.rangeStartingAt(5) == nullptr, QStringLiteral("two consecutive # comments stay unfolded"));
    check(commentFolding.foldAt(0) != nullptr && commentDocument.findBlockByNumber(0).isVisible() &&
              !commentDocument.findBlockByNumber(1).isVisible() && !commentDocument.findBlockByNumber(3).isVisible(),
          QStringLiteral("folding a comment paragraph keeps only its first line"));

    QTextDocument docstringDocument;
    docstringDocument.setPlainText(QStringLiteral("\"\"\"Specific date/time and related types.\n"
                                                  "\n"
                                                  "See https://data.iana.org/time-zones/tz-link.html for\n"
                                                  "time zone and DST data sources.\n"
                                                  "\"\"\"\n"
                                                  "\n"
                                                  "value = \"\"\"assigned\"\"\"\n"
                                                  "print(\"\"\"argument\"\"\")\n"));
    SuDocumentSyntax docstringSyntax { &docstringDocument, language };
    SuFoldingController docstringFolding { &docstringDocument, &docstringSyntax };
    const SuFoldRange* docstring = docstringFolding.rangeStartingAt(0);
    check(docstring && docstring->endBlock == 4 && !docstring->keepLastLine && docstring->isComment,
          QStringLiteral("a standalone multiline triple-quoted string folds as a comment block"));
    check(docstringFolding.rangeStartingAt(6) == nullptr && docstringFolding.rangeStartingAt(7) == nullptr,
          QStringLiteral("assigned and argument triple-quoted strings are not comment folds"));
    check(docstringFolding.foldAt(0) != nullptr && docstringDocument.findBlockByNumber(0).isVisible() &&
              !docstringDocument.findBlockByNumber(4).isVisible(),
          QStringLiteral("folding a docstring hides its closing delimiter with the body"));

    SuPythonTreeSitterHighlighter highlighter { &document, &syntax };
    check(highlighter.isAvailable(), QStringLiteral("the Python tree-sitter highlighter is available"));
    const SuEditorTheme theme = SuEditorTheme::fromPalette(QApplication::palette());
    highlighter.setTheme(theme);

    check(colorAt(document, 1, QStringLiteral("# comment")) == theme.color(SuHighlightRole::Comment),
          QStringLiteral("comments use the Comment role"));
    check(colorAt(document, 2, QStringLiteral("import")) == theme.color(SuHighlightRole::Keyword),
          QStringLiteral("keywords use the Keyword role"));
    check(colorAt(document, 3, QStringLiteral("MAX_SIZE")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("SCREAMING_SNAKE constants are Builtin"));
    check(colorAt(document, 4, QStringLiteral("def")) == theme.color(SuHighlightRole::Keyword),
          QStringLiteral("def is a keyword"));
    check(colorAt(document, 4, QStringLiteral("add_bonus")) == theme.color(SuHighlightRole::Function),
          QStringLiteral("function definitions use the Function role"));
    check(colorAt(document, 4, QStringLiteral("int")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("builtin types use the Builtin role"));
    check(colorAt(document, 5, QStringLiteral("\"\"\"doc\"\"\"")) == theme.color(SuHighlightRole::String),
          QStringLiteral("string literals use the String role"));
    check(colorAt(document, 7, QStringLiteral("print")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("builtin calls use the Builtin role"));
    check(colorAt(document, 10, QStringLiteral("Holder")) == theme.color(SuHighlightRole::Type),
          QStringLiteral("class definitions use the Type role"));
    check(colorAt(document, 11, QStringLiteral("value")) == theme.color(SuHighlightRole::Function),
          QStringLiteral("method definitions use the Function role"));
    check(colorAt(document, 12, QStringLiteral("self")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("self is a builtin value"));
    check(colorAt(document, 12, QStringLiteral("item")) == theme.color(SuHighlightRole::Field),
          QStringLiteral("attribute access uses the Field role"));
    check(colorAt(document, 15, QStringLiteral("lambda")) == theme.color(SuHighlightRole::Keyword),
          QStringLiteral("lambda is a keyword"));
    check(colorAt(document, 3, QStringLiteral(" ")) == theme.color(SuHighlightRole::Comment),
          QStringLiteral("visible whitespace uses the faded comment colour"));

    // Lexical fallback: triple-quoted strings span blocks and comments inside them stay String.
    QTextDocument fallbackDocument;
    const QString fallbackSource = QStringLiteral("# comment\n"
                                                  "def greet(name):\n"
                                                  "    text = \"\"\"multi\n"
                                                  "line // still string # not comment\"\"\"\n"
                                                  "    return f\"{name}!\"\n"
                                                  "class Mega:\n"
                                                  "    pass\n"
                                                  "MAX = 1\n");
    fallbackDocument.setPlainText(fallbackSource);
    SuPythonHighlighter fallback { &fallbackDocument };
    fallback.setTheme(theme);
    fallback.rehighlight();
    check(colorAt(fallbackDocument, 1, QStringLiteral("# comment")) == theme.color(SuHighlightRole::Comment),
          QStringLiteral("the lexical fallback colors line comments"));
    check(colorAt(fallbackDocument, 2, QStringLiteral("def")) == theme.color(SuHighlightRole::Keyword) &&
              colorAt(fallbackDocument, 2, QStringLiteral("greet")) == theme.color(SuHighlightRole::Function),
          QStringLiteral("the fallback colors def and the function name"));
    check(colorAt(fallbackDocument, 4, QStringLiteral("#")) == theme.color(SuHighlightRole::String),
          QStringLiteral("a comment marker inside a continued triple string stays String"));
    check(colorAt(fallbackDocument, 5, QStringLiteral("return")) == theme.color(SuHighlightRole::Keyword) &&
              colorAt(fallbackDocument, 5, QStringLiteral("f\"")) == theme.color(SuHighlightRole::String),
          QStringLiteral("the fallback resumes after the triple string and colors f-strings"));
    check(colorAt(fallbackDocument, 6, QStringLiteral("Mega")) == theme.color(SuHighlightRole::Type),
          QStringLiteral("the fallback colors class names as Type"));
    check(colorAt(fallbackDocument, 8, QStringLiteral("MAX")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("the fallback colors SCREAMING_SNAKE constants as Builtin"));
    check(fallbackDocument.toPlainText() == fallbackSource, QStringLiteral("highlighting does not change the text"));

    // The generic plain-text editor uses the base highlighter with no syntax roles; visible
    // whitespace still gets the faded comment colour.
    QTextDocument plainDocument;
    plainDocument.setPlainText(QStringLiteral("plain text"));
    SuHighlighter plain { &plainDocument };
    plain.setTheme(theme);
    check(colorAt(plainDocument, 1, QStringLiteral(" ")) == theme.color(SuHighlightRole::Comment),
          QStringLiteral("the base highlighter fades visible whitespace"));

    return failures == 0 ? 0 : 1;
}
