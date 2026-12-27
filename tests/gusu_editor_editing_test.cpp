// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Editor input helpers: line delete/duplicate/move, comment toggle, indentation, auto-indent
// and bracket/quote pairing.

#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QFile>
#include <QMenu>
#include <QTimer>
#include <QKeyEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTemporaryDir>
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

void setText(SuTextEditor& editor, const QString& text)
{
    QTextCursor cursor { editor.document() };
    cursor.select(QTextCursor::Document);
    cursor.insertText(text);
}

void sendKey(SuTextEditor& editor, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier, const QString& text = {})
{
    auto* viewer = editor.findChild<SuTextViewer*>();
    if (!viewer)
    {
        return;
    }
    QKeyEvent event { QEvent::KeyPress, key, modifiers, text };
    QApplication::sendEvent(viewer->inputWidget(), &event);
}

QTextCursor cursorAtLine(SuTextEditor& editor, int line)
{
    QTextCursor cursor { editor.document()->findBlockByNumber(line) };
    cursor.movePosition(QTextCursor::StartOfBlock);
    return cursor;
}

QTextCursor selectLines(SuTextEditor& editor, int first, int last)
{
    QTextBlock firstBlock = editor.document()->findBlockByNumber(first);
    QTextBlock lastBlock = editor.document()->findBlockByNumber(last);
    QTextCursor cursor { firstBlock };
    cursor.setPosition(firstBlock.position());
    cursor.setPosition(lastBlock.position() + lastBlock.length() - 1, QTextCursor::KeepAnchor);
    return cursor;
}
QStringList contextMenuTexts(SuTextViewer* viewer)
{
    QStringList texts;
    if (!viewer || !viewer->viewportWidget())
    {
        return texts;
    }

    QTimer::singleShot(50, [&texts]()
    {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!menu)
        {
            texts.append(QStringLiteral("<no menu>"));
            return;
        }
        for (QAction* action : menu->actions())
        {
            if (!action->isSeparator())
            {
                texts.append(action->text());
            }
        }
        menu->close();
    });

    const QPoint global = viewer->viewportWidget()->mapToGlobal(QPoint(2, 2));
    QContextMenuEvent event { QContextMenuEvent::Mouse, QPoint(2, 2), global };
    QApplication::sendEvent(viewer->viewportWidget(), &event);
    return texts;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-editor-editing-test"));

    SuTextEditor editor;
    auto* viewer = editor.findChild<SuTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the editor has a viewer"));
    if (!viewer)
    {
        return 1;
    }

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(cursorAtLine(editor, 1).position());
    sendKey(editor, Qt::Key_D, Qt::ControlModifier);
    check(editor.text() == QStringLiteral("one\nthree\n"), QStringLiteral("Ctrl+D deletes the current line"));
    editor.document()->undo();
    check(editor.text() == QStringLiteral("one\ntwo\nthree\n"), QStringLiteral("line deletion is one undo step"));

    editor.revealPosition(cursorAtLine(editor, 0).position());
    sendKey(editor, Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier);
    check(editor.text() == QStringLiteral("one\none\ntwo\nthree\n"),
          QStringLiteral("Ctrl+Shift+D duplicates the current line"));
    editor.document()->undo();

    editor.revealPosition(cursorAtLine(editor, 0).position());
    sendKey(editor, Qt::Key_Slash, Qt::ControlModifier, QStringLiteral("/"));
    check(editor.text() == QStringLiteral("// one\ntwo\nthree\n"), QStringLiteral("Ctrl+/ comments the line"));
    sendKey(editor, Qt::Key_Slash, Qt::ControlModifier, QStringLiteral("/"));
    check(editor.text() == QStringLiteral("one\ntwo\nthree\n"), QStringLiteral("Ctrl+/ toggles the comment off"));

    // End-of-line comments: the token goes after the code, not before it.
    editor.revealPosition(cursorAtLine(editor, 1).position());
    const auto triggerMenuAction = [&editor](const QString& text)
    {
        QMenu* menu = editor.createContextMenu();
        QAction* found = nullptr;
        for (QAction* action : menu->actions())
        {
            if (action->text() == text)
            {
                found = action;
                break;
            }
        }
        if (found)
        {
            found->trigger();
        }
        delete menu;
        return found != nullptr;
    };
    check(triggerMenuAction(QStringLiteral("Toggle End-of-Line Comment")),
          QStringLiteral("the context menu offers the end-of-line comment action"));
    check(editor.text() == QStringLiteral("one\ntwo //\nthree\n"), QStringLiteral("the end-of-line toggle appends //"));
    editor.revealPosition(cursorAtLine(editor, 1).position());
    check(triggerMenuAction(QStringLiteral("Toggle End-of-Line Comment")),
          QStringLiteral("the end-of-line action runs again"));
    check(editor.text() == QStringLiteral("one\ntwo\nthree\n"),
          QStringLiteral("the end-of-line toggle removes the token again"));
    editor.revealPosition(cursorAtLine(editor, 0).position());
    check(triggerMenuAction(QStringLiteral("Toggle Co&mment")),
          QStringLiteral("the context menu offers the comment action"));
    check(editor.text() == QStringLiteral("// one\ntwo\nthree\n"),
          QStringLiteral("the context-menu comment action comments the line"));
    sendKey(editor, Qt::Key_Slash, Qt::ControlModifier, QStringLiteral("/"));

    // Block comments: Add wraps the selection or current line; Remove strips the enclosing pair.
    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    viewer->setTextCursor(selectLines(editor, 0, 1));
    sendKey(editor, Qt::Key_Slash, Qt::ControlModifier | Qt::ShiftModifier, QStringLiteral("/"));
    check(editor.text() == QStringLiteral("/*one\ntwo*/\nthree\n"),
          QStringLiteral("Ctrl+Shift+/ wraps the selection in a block comment"));
    sendKey(editor, Qt::Key_Slash, Qt::ControlModifier | Qt::ShiftModifier, QStringLiteral("/"));
    check(editor.text() == QStringLiteral("/*one\ntwo*/\nthree\n"),
          QStringLiteral("Add Block Comment does not nest an existing block comment"));
    sendKey(editor, Qt::Key_Backslash, Qt::ControlModifier | Qt::ShiftModifier, QStringLiteral("\\"));
    check(editor.text() == QStringLiteral("one\ntwo\nthree\n"),
          QStringLiteral("Ctrl+Shift+\\ removes the surrounding block comment"));

    setText(editor, QStringLiteral("    one\n    two\n"));
    editor.revealPosition(cursorAtLine(editor, 0).position() + 5);
    sendKey(editor, Qt::Key_Slash, Qt::ControlModifier | Qt::ShiftModifier, QStringLiteral("/"));
    check(editor.text() == QStringLiteral("    /*one*/\n    two\n"),
          QStringLiteral("Add Block Comment wraps the current line's content"));
    editor.document()->undo();
    check(editor.text() == QStringLiteral("    one\n    two\n"),
          QStringLiteral("Add Block Comment is one undo step"));
    editor.document()->redo();
    check(editor.text() == QStringLiteral("    /*one*/\n    two\n"),
          QStringLiteral("Add Block Comment redoes the wrapped line"));
    sendKey(editor, Qt::Key_Backslash, Qt::ControlModifier | Qt::ShiftModifier, QStringLiteral("\\"));
    check(editor.text() == QStringLiteral("    one\n    two\n"),
          QStringLiteral("Remove Block Comment finds the block containing the caret"));
    sendKey(editor, Qt::Key_Backslash, Qt::ControlModifier | Qt::ShiftModifier, QStringLiteral("\\"));
    check(editor.text() == QStringLiteral("    one\n    two\n"),
          QStringLiteral("Remove Block Comment is a no-op outside a block comment"));

    // Typing /* completes the closing */; Enter inside the comment adds aligned stars and moves
    // the auto-inserted closing delimiter to its own line.
    setText(editor, QString());
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_Slash, Qt::NoModifier, QStringLiteral("/"));
    sendKey(editor, Qt::Key_Asterisk, Qt::NoModifier, QStringLiteral("*"));
    check(editor.text() == QStringLiteral("/**/") && viewer->textCursor().position() == 2,
          QStringLiteral("typing /* auto-completes */ and leaves the caret between them"));
    setText(editor, QStringLiteral("\""));
    editor.revealPosition(1);
    sendKey(editor, Qt::Key_Slash, Qt::NoModifier, QStringLiteral("/"));
    sendKey(editor, Qt::Key_Asterisk, Qt::NoModifier, QStringLiteral("*"));
    check(editor.text() == QStringLiteral("\"/*"),
          QStringLiteral("/* inside a string does not auto-complete */"));
    setText(editor, QStringLiteral("// "));
    editor.revealPosition(3);
    sendKey(editor, Qt::Key_Slash, Qt::NoModifier, QStringLiteral("/"));
    sendKey(editor, Qt::Key_Asterisk, Qt::NoModifier, QStringLiteral("*"));
    check(editor.text() == QStringLiteral("// /*"),
          QStringLiteral("/* inside a line comment does not auto-complete */"));
    setText(editor, QString());
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_Slash, Qt::NoModifier, QStringLiteral("/"));
    sendKey(editor, Qt::Key_Asterisk, Qt::NoModifier, QStringLiteral("*"));
    sendKey(editor, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    check(editor.text() == QStringLiteral("/*\n * \n */"),
          QStringLiteral("Enter inside a block comment adds an aligned star and a closing line: %1")
              .arg(editor.text().toHtmlEscaped()));

    setText(editor, QStringLiteral("    /**/"));
    editor.revealPosition(6);
    sendKey(editor, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    check(editor.text() == QStringLiteral("    /*\n     * \n     */"),
          QStringLiteral("Enter aligns the added star with the previous line's star: %1")
              .arg(editor.text().toHtmlEscaped()));

    setText(editor, QStringLiteral("    /*\n     * foo"));
    editor.revealPosition(editor.text().size());
    sendKey(editor, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    check(editor.text() == QStringLiteral("    /*\n     * foo\n     * "),
          QStringLiteral("Enter in a continuation line keeps the star alignment: %1")
              .arg(editor.text().toHtmlEscaped()));

    // Enter inside a string literal splits it into two adjacent C/C++ literals aligned with the
    // first quote; the concatenation keeps the original string value.
    setText(editor, QStringLiteral("const char* s = \"hello world\";"));
    editor.revealPosition(editor.text().indexOf(QStringLiteral("world")));
    sendKey(editor, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    check(editor.text() == QStringLiteral("const char* s = \"hello \"\n                \"world\";"),
          QStringLiteral("Enter in a string literal splits it into adjacent literals: %1")
              .arg(editor.text().toHtmlEscaped()));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(cursorAtLine(editor, 0).position());
    sendKey(editor, Qt::Key_Up, Qt::AltModifier);
    check(editor.text() == QStringLiteral("one\ntwo\nthree\n"), QStringLiteral("Alt+Up on the first line is a no-op"));
    sendKey(editor, Qt::Key_Down, Qt::AltModifier);
    check(editor.text() == QStringLiteral("two\none\nthree\n"), QStringLiteral("Alt+Down moves the line down"));
    sendKey(editor, Qt::Key_Up, Qt::AltModifier);
    check(editor.text() == QStringLiteral("one\ntwo\nthree\n"), QStringLiteral("Alt+Up moves the line back up"));

    editor.revealPosition(cursorAtLine(editor, 0).position());
    viewer->setTextCursor(selectLines(editor, 0, 1));
    sendKey(editor, Qt::Key_Tab);
    check(editor.text() == QStringLiteral("    one\n    two\nthree\n"),
          QStringLiteral("Tab indents every selected line"));
    sendKey(editor, Qt::Key_Backtab, Qt::ShiftModifier);
    check(editor.text() == QStringLiteral("one\ntwo\nthree\n"),
          QStringLiteral("Shift+Tab outdents every selected line"));

    setText(editor, QStringLiteral("int main() {"));
    editor.revealPosition(editor.text().size());
    sendKey(editor, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    check(editor.text() == QStringLiteral("int main() {\n    "),
          QStringLiteral("Enter keeps the indentation and adds one level after an opening brace"));

    setText(editor, QString());
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_BraceLeft, Qt::NoModifier, QStringLiteral("{"));
    check(editor.text() == QStringLiteral("{}") && viewer->textCursor().position() == 1,
          QStringLiteral("typing an opening brace inserts the pair with the cursor inside"));

    // Enter inside the auto-inserted pair must give the closing brace its own indented line,
    // and further Enters must not walk it to column 0.
    sendKey(editor, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    check(editor.text() == QStringLiteral("{\n    \n}"),
          QStringLiteral("Enter splits an auto-paired brace into three lines: %1").arg(editor.text().toHtmlEscaped()));
    sendKey(editor, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    check(editor.text() == QStringLiteral("{\n    \n    \n}"),
          QStringLiteral("a second Enter keeps the closing brace on its indented line: %1")
              .arg(editor.text().toHtmlEscaped()));

    setText(editor, QStringLiteral("    int main() "));
    editor.revealPosition(editor.text().size());
    sendKey(editor, Qt::Key_BraceLeft, Qt::NoModifier, QStringLiteral("{"));
    sendKey(editor, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    check(editor.text() == QStringLiteral("    int main() {\n        \n    }"),
          QStringLiteral("the paired closing brace keeps the enclosing indent: %1").arg(editor.text().toHtmlEscaped()));

    // Access specifiers and switch labels indent their bodies one level.
    setText(editor, QStringLiteral("class X {\n    public:"));
    editor.revealPosition(editor.text().size());
    sendKey(editor, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    check(editor.text() == QStringLiteral("class X {\n    public:\n        "),
          QStringLiteral("Enter after public: indents the member position: %1").arg(editor.text().toHtmlEscaped()));

    setText(editor, QStringLiteral("    switch (x) {\n        case 1:"));
    editor.revealPosition(editor.text().size());
    sendKey(editor, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    check(editor.text() == QStringLiteral("    switch (x) {\n        case 1:\n            "),
          QStringLiteral("Enter after a case label indents the statement: %1").arg(editor.text().toHtmlEscaped()));

    // Matching brackets/quotes: the pair under or just before the caret is highlighted.
    setText(editor, QStringLiteral("int f() { return arr[0]; }"));
    const QString bracketText = editor.text();
    editor.revealPosition(bracketText.indexOf(QLatin1Char { '{' }) + 1);
    QList<SuTextDecoration> pair = viewer->decorations(QStringLiteral("pairMatch"));
    check(pair.size() == 2 && pair.at(0).start == bracketText.indexOf(QLatin1Char { '{' }) &&
              pair.at(1).start == bracketText.indexOf(QLatin1Char { '}' }),
          QStringLiteral("the caret after { highlights the matching }"));
    // The pair fill is deliberately softer than a selection; it still needs enough alpha to be
    // visible on both themes (the current value is 128).
    check(pair.size() == 2 && pair.at(0).background.alpha() >= 120,
          QStringLiteral("the matching pair fill is opaque enough to stand out"));

    editor.revealPosition(bracketText.indexOf(QLatin1Char { '(' }) + 1);
    pair = viewer->decorations(QStringLiteral("pairMatch"));
    QList<int> starts;
    for (const SuTextDecoration& decoration : pair)
    {
        starts.append(decoration.start);
    }
    std::sort(starts.begin(), starts.end());
    check(starts == QList<int> { static_cast<int>(bracketText.indexOf(QLatin1Char { '(' })),
                                 static_cast<int>(bracketText.indexOf(QLatin1Char { ')' })) },
          QStringLiteral("parentheses match as well"));

    setText(editor, QStringLiteral("QString s = \"hello\";"));
    const QString quoteText = editor.text();
    editor.revealPosition(quoteText.indexOf(QLatin1Char { '"' }) + 1);
    pair = viewer->decorations(QStringLiteral("pairMatch"));
    check(pair.size() == 2 && pair.at(0).start == quoteText.indexOf(QLatin1Char { '"' }) &&
              pair.at(1).start == quoteText.lastIndexOf(QLatin1Char { '"' }),
          QStringLiteral("a quoted string highlights both quotes"));

    setText(editor, QStringLiteral("int f("));
    editor.revealPosition(editor.text().size());
    pair = viewer->decorations(QStringLiteral("pairMatch"));
    check(pair.size() == 1 && pair.first().background.alpha() >= 150,
          QStringLiteral("an unmatched bracket is highlighted alone and visibly"));

    setText(editor, QStringLiteral("int f() { return 0; }"));
    viewer->setTextCursor(selectLines(editor, 0, 0));
    check(viewer->decorations(QStringLiteral("pairMatch")).isEmpty(),
          QStringLiteral("a selection clears the pair highlight"));

    // Home lands on the first non-whitespace character and toggles to column 0.
    setText(editor, QStringLiteral("    indented line\n"));
    editor.revealPosition(editor.text().size() - 1);
    sendKey(editor, Qt::Key_Home);
    check(viewer->textCursor().position() == 4,
          QStringLiteral("Home goes to the first non-whitespace character: %1").arg(viewer->textCursor().position()));
    sendKey(editor, Qt::Key_Home);
    check(viewer->textCursor().position() == 0,
          QStringLiteral("a second Home goes to column 0: %1").arg(viewer->textCursor().position()));
    sendKey(editor, Qt::Key_Home);
    check(viewer->textCursor().position() == 4,
          QStringLiteral("Home toggles back to the first non-whitespace character"));

    setText(editor, QStringLiteral("word"));
    viewer->setTextCursor(selectLines(editor, 0, 0));
    sendKey(editor, Qt::Key_ParenLeft, Qt::NoModifier, QStringLiteral("("));
    check(editor.text() == QStringLiteral("(word)"), QStringLiteral("typing a pair wraps the selection"));

    // Alt+Left/Right are window commands now (the cross-file history lives in SuCppWindow);
    // the editor itself publishes where it navigated to, covered by gusu_selection_topic_test.
    const QStringList menu = contextMenuTexts(viewer);
    check(menu.contains(QStringLiteral("&Undo")) && menu.contains(QStringLiteral("Cu&t")) &&
              menu.contains(QStringLiteral("&Find...")),
          QStringLiteral("the editor context menu contains the edit and find actions"));
    check(menu.contains(QStringLiteral("Toggle Co&mment")) &&
              menu.contains(QStringLiteral("Toggle End-of-Line Comment")),
          QStringLiteral("the editor context menu contains both comment actions"));
    check(menu.contains(QStringLiteral("Add Block Co&mment")) &&
              menu.contains(QStringLiteral("Remove Block Co&mment")),
          QStringLiteral("the editor context menu contains the block comment actions"));

    // --- Undo keeps the caret at the edit -------------------------------------------------
    {
        QStringList lines;
        for (int i = 1; i <= 120; ++i)
        {
            lines.append(QStringLiteral("line %1").arg(i));
        }
        setText(editor, lines.join(QLatin1Char('\n')));
        QTextCursor at = cursorAtLine(editor, 99);
        at.movePosition(QTextCursor::EndOfBlock);
        viewer->setTextCursor(at);
        const int beforeLine = editor.currentBlock();
        sendKey(editor, Qt::Key_X, Qt::NoModifier, QStringLiteral("x"));
        const int afterType = editor.currentBlock();
        viewer->undo();
        check(afterType == beforeLine, QStringLiteral("typing keeps the caret on the edited line"));
        check(editor.currentBlock() == beforeLine, QStringLiteral("undo keeps the caret on the edited line"));
    }

    // --- Undo returns the caret to the edited line, not the file start --------------------
    {
        QStringList lines;
        for (int i = 0; i < 120; ++i)
        {
            lines.append(QStringLiteral("line %1").arg(i));
        }
        setText(editor, lines.join(QLatin1Char('\n')));
        const auto triggerAction = [&editor](const QString& text)
        {
            QMenu* menu = editor.createContextMenu();
            QAction* found = nullptr;
            for (QAction* action : menu->actions())
            {
                if (action->text() == text)
                {
                    found = action;
                    break;
                }
            }
            if (found)
            {
                found->trigger();
            }
            delete menu;
            return found != nullptr;
        };

        // Prefix comment.
        QTextCursor at = cursorAtLine(editor, 99);
        at.movePosition(QTextCursor::EndOfBlock);
        viewer->setTextCursor(at);
        sendKey(editor, Qt::Key_Slash, Qt::ControlModifier, QStringLiteral("/"));
        check(editor.text().contains(QStringLiteral("// line 99")), QStringLiteral("the comment toggle applies"));
        viewer->undo();
        check(editor.currentBlock() == 99, QStringLiteral("undoing a comment toggle keeps the caret at the line"));

        // End-of-line comment.
        at = cursorAtLine(editor, 99);
        at.movePosition(QTextCursor::EndOfBlock);
        viewer->setTextCursor(at);
        check(triggerAction(QStringLiteral("Toggle End-of-Line Comment")),
              QStringLiteral("the end-of-line action runs"));
        viewer->undo();
        check(editor.currentBlock() == 99, QStringLiteral("undoing an end-of-line comment keeps the caret"));

        // Indentation group.
        viewer->setTextCursor(selectLines(editor, 98, 100));
        sendKey(editor, Qt::Key_Tab);
        viewer->undo();
        check(editor.currentBlock() == 100, QStringLiteral("undoing an indentation group keeps the caret"));

        // A document edit group (Replace All / sync): the group is anchored on the first edit.
        SuTextEdit edit;
        edit.range = { { 99, 0 }, { 99, 4 } };
        edit.expected = QStringLiteral("line");
        edit.replacement = QStringLiteral("LINE");
        check(editor.applyTextEdits({ edit }) == 1, QStringLiteral("the edit group applies"));
        viewer->undo();
        check(editor.currentBlock() == 99, QStringLiteral("undoing an edit group keeps the caret near the edit"));
    }

    // --- A reload keeps the caret ---------------------------------------------------------
    {
        QTemporaryDir directory;
        const QString path = directory.path() + QStringLiteral("/reload.cpp");
        const auto writeLines = [&path](const QString& extra)
        {
            QFile file { path };
            if (!file.open(QIODevice::WriteOnly))
            {
                return false;
            }
            QStringList lines;
            for (int i = 0; i < 120; ++i)
            {
                lines.append(QStringLiteral("line %1").arg(i));
            }
            file.write(lines.join(QLatin1Char('\n')).toUtf8());
            file.write(extra.toUtf8());
            return true;
        };
        check(writeLines({}), QStringLiteral("the reload fixture is written"));
        SuTextEditor reloadEditor;
        reloadEditor.openPath(path);
        auto* reloadViewer = reloadEditor.findChild<SuTextViewer*>();
        check(reloadViewer != nullptr, QStringLiteral("the reload fixture opens"));
        if (reloadViewer)
        {
            QTextCursor at = cursorAtLine(reloadEditor, 99);
            at.movePosition(QTextCursor::EndOfBlock);
            reloadViewer->setTextCursor(at);

            check(writeLines(QStringLiteral("\nint extra;\n")), QStringLiteral("the file changes on disk"));
            check(reloadEditor.reloadDocument(), QStringLiteral("the changed file reloads"));
            check(reloadEditor.text().contains(QStringLiteral("int extra")),
                  QStringLiteral("the reload picks up the new content"));
            check(reloadEditor.currentBlock() == 99,
                  QStringLiteral("a reload keeps the caret instead of jumping to the start"));

            // The same text on disk must not rebuild the buffer: the undo history stays.
            QTextCursor again = cursorAtLine(reloadEditor, 99);
            again.movePosition(QTextCursor::EndOfBlock);
            reloadViewer->setTextCursor(again);
            QTextCursor edit { reloadViewer->textCursor() };
            edit.insertText(QStringLiteral("x"));
            check(reloadEditor.saveDocument(), QStringLiteral("the edited buffer saves"));
            check(reloadViewer->isUndoAvailable(), QStringLiteral("the edit is undoable before the reload"));
            check(reloadEditor.reloadDocument(), QStringLiteral("the unchanged file still reloads"));
            check(reloadViewer->isUndoAvailable(), QStringLiteral("an identical reload keeps the undo history"));
            check(reloadEditor.currentBlock() == 99, QStringLiteral("an identical reload keeps the caret"));
        }
    }

    return failures == 0 ? 0 : 1;
}
