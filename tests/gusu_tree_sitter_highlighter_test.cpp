// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuTreeSitterHighlighter: session-driven query captures, UTF-16 positions, theme switching and
// undo updates.

#include "SuDocumentSyntax.h"
#include "SuEditorTheme.h"
#include "SuTreeSitterHighlighter.h"
#include "SuTreeSitterLanguage.h"

#include <QApplication>
#include <QDebug>
#include <QStringList>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QFile>
#include <QTextStream>

struct TSLanguage;
extern "C" const TSLanguage* tree_sitter_cpp(void);

namespace
{
int failures = 0;

QStringList* capturedWarnings { nullptr };

void captureWarning(QtMsgType type, const QMessageLogContext&, const QString& message)
{
    if (capturedWarnings && type == QtWarningMsg)
    {
        capturedWarnings->append(message);
    }
}

SuTreeSitterLanguage cppLanguage(const QByteArray& highlights)
{
    SuTreeSitterLanguage language;
    language.id = QStringLiteral("cpp");
    language.grammarFn = &tree_sitter_cpp;
    language.queries.insert(QStringLiteral("highlights"), highlights);
    language.captureRoles.insert(QStringLiteral("variable.builtin"), SuHighlightRole::Builtin);
    return language;
}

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

void layout(QTextDocument& document)
{
    document.adjustSize();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-tree-sitter-highlighter-test"));

    QTextDocument document;
    const QString source = QStringLiteral("// note\n# include <vector>\n"
                                          "struct MyType { int value; int get() const { return this->value; } };\n"
                                          "namespace demo { }\n"
                                          "int main() { MyType x; return doThing(42, \"text\"); }\n");
    document.setPlainText(source);

    QFile queryFile { QStringLiteral(GUSU_CPP_HIGHLIGHTS) };
    check(queryFile.open(QIODevice::ReadOnly) && queryFile.size() > 0,
          QStringLiteral("the curated highlights query loads"));
    const QByteArray highlights = queryFile.readAll();

    SuDocumentSyntax syntax { &document, cppLanguage(highlights) };
    check(syntax.isAvailable(), QStringLiteral("the document syntax session is available"));
    SuTreeSitterHighlighter highlighter { &document, &syntax };
    check(highlighter.isAvailable(), QStringLiteral("the tree-sitter highlighter is available"));
    const SuEditorTheme lightTheme = SuEditorTheme::light();
    highlighter.setTheme(lightTheme);
    highlighter.rehighlight();
    layout(document);

    const QTextBlock commentBlock = document.firstBlock();
    const QTextBlock preprocessorBlock = commentBlock.next();
    const QTextBlock typeBlock = preprocessorBlock.next();
    const QTextBlock namespaceBlock = typeBlock.next();
    const QTextBlock codeBlock = namespaceBlock.next();

    check(colorAt(commentBlock, 0) == lightTheme.color(SuHighlightRole::Comment),
          QStringLiteral("a comment capture becomes the comment role"));
    check(colorAt(preprocessorBlock, 0) == lightTheme.color(SuHighlightRole::Preprocessor),
          QStringLiteral("a preprocessor capture becomes the preprocessor role"));
    const int myType = typeBlock.text().indexOf(QStringLiteral("MyType"));
    check(colorAt(typeBlock, myType) == lightTheme.color(SuHighlightRole::Type),
          QStringLiteral("a user-defined type_identifier carries the type role"));
    const int thisKeyword = typeBlock.text().indexOf(QStringLiteral("this"));
    check(colorAt(typeBlock, thisKeyword) == lightTheme.color(SuHighlightRole::Builtin),
          QStringLiteral("a variable.builtin capture becomes the builtin role"));
    const int namespaceName = namespaceBlock.text().indexOf(QStringLiteral("demo"));
    check(colorAt(namespaceBlock, namespaceName) == lightTheme.color(SuHighlightRole::Namespace),
          QStringLiteral("a namespace capture becomes the namespace role"));
    const int function = codeBlock.text().indexOf(QStringLiteral("doThing"));
    const int number = codeBlock.text().indexOf(QStringLiteral("42"));
    const int string = codeBlock.text().indexOf(QStringLiteral("\"text\""));
    const int keyword = codeBlock.text().indexOf(QStringLiteral("return"));
    check(colorAt(codeBlock, function) == lightTheme.color(SuHighlightRole::Function),
          QStringLiteral("a call target carries the function role"));
    check(colorAt(codeBlock, number) == lightTheme.color(SuHighlightRole::Number),
          QStringLiteral("a number literal carries the number role"));
    check(colorAt(codeBlock, string) == lightTheme.color(SuHighlightRole::String),
          QStringLiteral("a string literal carries the string role"));
    check(colorAt(codeBlock, keyword) == lightTheme.color(SuHighlightRole::Keyword),
          QStringLiteral("a keyword carries the keyword role"));
    check(document.toPlainText() == source, QStringLiteral("highlighting does not change the text"));
    check(!document.isUndoAvailable(), QStringLiteral("highlighting does not enter the undo stack"));

    const SuEditorTheme darkTheme = SuEditorTheme::dark();
    highlighter.setTheme(darkTheme);
    layout(document);
    check(colorAt(typeBlock, myType) == darkTheme.color(SuHighlightRole::Type),
          QStringLiteral("a theme switch rehighlights with the dark type color"));

    QTextCursor cursor { &document };
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(QStringLiteral("int added = 1;\n"));
    layout(document);
    const QTextBlock addedBlock = document.lastBlock().previous();
    const QColor addedColor = colorAt(addedBlock, addedBlock.text().indexOf(QStringLiteral("added")));
    check(!addedColor.isValid() || addedColor == darkTheme.color(SuHighlightRole::Normal),
          QStringLiteral("an unclassified identifier keeps normal text"));
    check(colorAt(addedBlock, 0) == darkTheme.color(SuHighlightRole::Type),
          QStringLiteral("an edit updates the syntax tree and keeps highlighting"));
    check(syntax.generation() > 0, QStringLiteral("the session generation advances on an edit"));
    check(document.isUndoAvailable(), QStringLiteral("the edit itself is undoable"));

    document.undo();
    layout(document);
    check(document.toPlainText() == source, QStringLiteral("undo restores the original text"));
    check(colorAt(codeBlock, function) == darkTheme.color(SuHighlightRole::Function),
          QStringLiteral("undo restores the original highlighting"));

    // The engine is data-driven: the same grammar with a different query yields different roles.
    SuTreeSitterLanguage stringsForComments = cppLanguage(QByteArrayLiteral("(comment) @string"));
    QTextDocument secondDocument;
    secondDocument.setPlainText(QStringLiteral("// note\nint value = 0;\n"));
    SuDocumentSyntax secondSyntax { &secondDocument, stringsForComments };
    SuTreeSitterHighlighter secondHighlighter { &secondDocument, &secondSyntax };
    secondHighlighter.setTheme(lightTheme);
    secondHighlighter.rehighlight();
    layout(secondDocument);
    check(colorAt(secondDocument.firstBlock(), 0) == lightTheme.color(SuHighlightRole::String),
          QStringLiteral("a different query drives the same engine without code changes"));

    // The editor tears its syntax session down before the document that owns the highlighter.
    // The highlighter must tolerate the session already being gone; otherwise Qt logs
    // "QObject::disconnect: Unexpected nullptr parameter" on every C++ editor close.
    QStringList warnings;
    capturedWarnings = &warnings;
    QtMessageHandler previousHandler = qInstallMessageHandler(captureWarning);
    {
        auto* closingDocument = new QTextDocument;
        closingDocument->setPlainText(QStringLiteral("int value = 0;\n"));
        auto* closingSyntax = new SuDocumentSyntax { closingDocument, cppLanguage(highlights) };
        auto* closingHighlighter = new SuTreeSitterHighlighter { closingDocument, closingSyntax };
        Q_UNUSED(closingHighlighter)
        delete closingSyntax;
        delete closingDocument;
    }
    qInstallMessageHandler(previousHandler);
    capturedWarnings = nullptr;

    bool warnedAboutNullptr = false;
    for (const QString& warning : warnings)
    {
        warnedAboutNullptr = warnedAboutNullptr || warning.contains(QStringLiteral("Unexpected nullptr parameter"));
    }
    check(!warnedAboutNullptr,
          QStringLiteral("destroying the document after its syntax session does not disconnect a null session"));

    return failures == 0 ? 0 : 1;
}
