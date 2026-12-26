// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuVimMode: default off, mode transitions, insert entries, basic motions, counts, Normal-mode
// key swallowing, read-only behavior and the live setting.

#include "SuEditorSettings.h"
#include "SuPlainTextViewer.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QLineEdit>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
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
    QCoreApplication::processEvents();
}

void sendChar(SuTextEditor& editor, char character)
{
    sendKey(editor, Qt::Key_A + (character - 'a'), Qt::NoModifier, QString(QChar(character)));
}

QTextCursor cursorOf(SuTextEditor& editor)
{
    auto* viewer = editor.findChild<SuTextViewer*>();
    return viewer ? viewer->textCursor() : QTextCursor {};
}

QLabel* vimLabel(SuTextEditor& editor)
{
    return editor.statusBarWidget() ? editor.statusBarWidget()->findChild<QLabel*>(QStringLiteral("editorVimLabel")) :
                                      nullptr;
}

void submitCommandLine(
    SuTextEditor& editor, int key, Qt::KeyboardModifiers modifiers, const QString& typedPrefix, const QString& text)
{
    sendKey(editor, key, modifiers, typedPrefix);
    auto* line = editor.findChild<QLineEdit*>(QStringLiteral("vimCommandLineEdit"));
    if (!line)
    {
        check(false, QStringLiteral("the command line field exists"));
        return;
    }
    line->setText(text);
    QKeyEvent accept { QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r") };
    QApplication::sendEvent(line, &accept);
    QCoreApplication::processEvents();
}

void submitEx(SuTextEditor& editor, const QString& text)
{
    submitCommandLine(editor, Qt::Key_Colon, Qt::NoModifier, QStringLiteral(":"), text);
}

void submitSearch(SuTextEditor& editor, const QString& text)
{
    submitCommandLine(editor, Qt::Key_Slash, Qt::NoModifier, QStringLiteral("/"), text);
}

void sendRegister(SuTextEditor& editor, const QString& name)
{
    sendKey(editor, Qt::Key_QuoteDbl, Qt::ShiftModifier, QStringLiteral("\""));
    sendKey(editor, name.at(0).toUpper().unicode(), Qt::ShiftModifier, name);
}

void setVimSetting(bool enabled)
{
    SuEditorSettings settings = SuEditorSettings::load();
    settings.vim = enabled;
    SuEditorSettings::save(settings);
    SuEditorSettings::publishChanged();
    QCoreApplication::processEvents();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vim-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/editor"));
        settings.sync();
    }

    // Off by default: the Vim layer does not exist and `i` is ordinary text.
    SuTextEditor plainEditor;
    plainEditor.show();
    plainEditor.focusEditor();
    setText(plainEditor, QStringLiteral("abc"));
    plainEditor.revealPosition(0);
    check(vimLabel(plainEditor) && vimLabel(plainEditor)->isHidden(),
          QStringLiteral("the Vim mode label is hidden while the setting is off"));
    sendChar(plainEditor, 'i');
    check(plainEditor.text() == QStringLiteral("iabc"),
          QStringLiteral("with Vim mode off, i inserts the character: %1").arg(plainEditor.text()));

    setVimSetting(true);

    SuTextEditor editor;
    editor.show();
    editor.focusEditor();
    setText(editor, QStringLiteral("alpha beta\nsecond line\nthird"));
    editor.revealPosition(0);
    QLabel* label = vimLabel(editor);
    check(label && label->text() == QStringLiteral("NORMAL"),
          QStringLiteral("turning the setting on starts the editor in NORMAL"));
    auto* cursorViewer = editor.findChild<SuTextViewer*>();
    check(cursorViewer && cursorViewer->cursorStyle() == SuTextViewer::SuCursorStyle::Block,
          QStringLiteral("NORMAL draws the block cursor"));

    // --- Insert entry and Esc ---------------------------------------------------------------
    sendChar(editor, 'i');
    check(label && label->text() == QStringLiteral("INSERT"),
          QStringLiteral("i enters INSERT and updates the status label"));
    check(cursorViewer && cursorViewer->cursorStyle() == SuTextViewer::SuCursorStyle::Line,
          QStringLiteral("INSERT restores the native thin caret"));
    check(editor.text() == QStringLiteral("alpha beta\nsecond line\nthird"),
          QStringLiteral("i itself does not type a character"));
    sendChar(editor, 'x');
    sendChar(editor, 'y');
    sendChar(editor, 'z');
    check(editor.text().startsWith(QStringLiteral("xyzalpha")),
          QStringLiteral("typing in INSERT uses the normal editor path: %1").arg(editor.text().left(12)));
    sendKey(editor, Qt::Key_Escape);
    check(label && label->text() == QStringLiteral("NORMAL"), QStringLiteral("Esc returns to NORMAL"));
    check(cursorOf(editor).position() == 2, QStringLiteral("Esc leaves the caret on the last inserted character"));

    sendChar(editor, 'i');
    sendKey(editor, Qt::Key_BracketLeft, Qt::ControlModifier, QStringLiteral("["));
    check(label && label->text() == QStringLiteral("NORMAL"), QStringLiteral("Ctrl+[ also leaves INSERT"));
    check(cursorViewer && cursorViewer->cursorStyle() == SuTextViewer::SuCursorStyle::Block,
          QStringLiteral("Ctrl+[ brings the block cursor back"));

    sendKey(editor, Qt::Key_R, Qt::ShiftModifier, QStringLiteral("R"));
    check(label && label->text() == QStringLiteral("REPLACE"), QStringLiteral("R enters REPLACE"));
    check(cursorViewer && cursorViewer->cursorStyle() == SuTextViewer::SuCursorStyle::Line,
          QStringLiteral("REPLACE keeps the native thin caret"));
    sendKey(editor, Qt::Key_Escape);

    sendChar(editor, 'v');
    check(label && label->text() == QStringLiteral("VISUAL"), QStringLiteral("v enters VISUAL"));
    check(cursorViewer && cursorViewer->cursorStyle() == SuTextViewer::SuCursorStyle::Block,
          QStringLiteral("VISUAL draws the block cursor"));
    sendKey(editor, Qt::Key_Escape);

    // The block covers the character under the caret; tabs and wide glyphs use their full cell.
    if (auto* plain = qobject_cast<SuPlainTextViewer*>(cursorViewer))
    {
        setText(editor, QStringLiteral("a中b"));
        editor.revealPosition(0);
        const QRect ascii = plain->cursorCellRect();
        editor.revealPosition(1);
        const QRect wide = plain->cursorCellRect();
        check(ascii.width() > 0 && ascii.height() > 0, QStringLiteral("the block cell has a visible size"));
        check(wide.width() >= ascii.width(), QStringLiteral("a wide glyph covers at least one ASCII cell"));

        setText(editor, QStringLiteral("a\tb"));
        editor.revealPosition(1);
        const QRect tab = plain->cursorCellRect();
        check(tab.width() > ascii.width(), QStringLiteral("a tab covers its expanded cell"));
        setText(editor, QStringLiteral("ab"));
        editor.revealPosition(2);
        const QRect endOfLine = plain->cursorCellRect();
        check(endOfLine.width() > 0, QStringLiteral("the block at the end of a line has a width"));
        setText(editor, QStringLiteral("中"));
        editor.revealPosition(0);
        check(plain->cursorCellRect().width() >= ascii.width(),
              QStringLiteral("a wide glyph at the end of a line keeps its cell width"));
        setText(editor, QStringLiteral("a\t"));
        editor.revealPosition(1);
        check(plain->cursorCellRect().width() > ascii.width(),
              QStringLiteral("a tab at the end of a line keeps its expanded width"));
        setText(editor, QStringLiteral("alpha beta\nsecond line\nthird"));
        editor.revealPosition(0);
    }

    // --- a / A / I / o / O ------------------------------------------------------------------
    setText(editor, QStringLiteral("abc"));
    editor.revealPosition(0);
    sendChar(editor, 'a');
    sendChar(editor, 'X');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("aXbc"), QStringLiteral("a appends after the character under the caret"));

    setText(editor, QStringLiteral("abc"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_A, Qt::ShiftModifier, QStringLiteral("A"));
    sendChar(editor, '!');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("abc!"), QStringLiteral("A appends at the end of the line"));

    setText(editor, QStringLiteral("  abc"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_I, Qt::ShiftModifier, QStringLiteral("I"));
    sendChar(editor, 'X');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("  Xabc"), QStringLiteral("I inserts at the first non-blank"));

    setText(editor, QStringLiteral("int f() {\n    return 0;\n}\n"));
    editor.revealPosition(editor.document()->findBlockByNumber(1).position() + 4);
    sendChar(editor, 'o');
    sendChar(editor, 'x');
    sendKey(editor, Qt::Key_Escape);
    check(
        editor.document()->findBlockByNumber(2).text() == QStringLiteral("    x"),
        QStringLiteral("o opens an auto-indented line below: %1").arg(editor.document()->findBlockByNumber(2).text()));

    setText(editor, QStringLiteral("int f() {\n}\n"));
    editor.revealPosition(editor.document()->findBlockByNumber(1).position());
    sendKey(editor, Qt::Key_O, Qt::ShiftModifier, QStringLiteral("O"));
    sendChar(editor, 'y');
    sendKey(editor, Qt::Key_Escape);
    check(editor.document()->findBlockByNumber(1).text() == QStringLiteral("y") &&
              editor.document()->findBlockByNumber(2).text() == QStringLiteral("}"),
          QStringLiteral("O opens a line above"));

    // --- Motions, counts and text objects' absence ------------------------------------------
    setText(editor, QStringLiteral("alpha beta\nsecond line\nthird"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_3, Qt::NoModifier, QStringLiteral("3"));
    sendChar(editor, 'l');
    check(cursorOf(editor).position() == 3, QStringLiteral("3l moves three characters right"));
    sendChar(editor, 'w');
    check(cursorOf(editor).position() == 6, QStringLiteral("w moves to the next word start"));
    sendKey(editor, Qt::Key_Dollar, Qt::ShiftModifier, QStringLiteral("$"));
    check(cursorOf(editor).position() == 9, QStringLiteral("$ moves to the last character of the line"));
    sendKey(editor, Qt::Key_0, Qt::NoModifier, QStringLiteral("0"));
    check(cursorOf(editor).position() == 0, QStringLiteral("0 moves to column zero"));

    editor.revealPosition(0);
    sendChar(editor, 'j');
    check(cursorOf(editor).blockNumber() == 1, QStringLiteral("j moves down one line"));
    sendKey(editor, Qt::Key_Dollar, Qt::ShiftModifier, QStringLiteral("$"));
    check(cursorOf(editor).positionInBlock() == 10, QStringLiteral("$ works on the next line as well"));
    sendKey(editor, Qt::Key_G, Qt::ShiftModifier, QStringLiteral("G"));
    check(cursorOf(editor).blockNumber() == 2, QStringLiteral("G goes to the last line"));
    sendKey(editor, Qt::Key_G, Qt::NoModifier, QStringLiteral("g"));
    sendKey(editor, Qt::Key_G, Qt::NoModifier, QStringLiteral("g"));
    check(cursorOf(editor).position() == 0, QStringLiteral("gg goes to the first line"));

    sendKey(editor, Qt::Key_2, Qt::NoModifier, QStringLiteral("2"));
    sendKey(editor, Qt::Key_G, Qt::ShiftModifier, QStringLiteral("G"));
    check(cursorOf(editor).blockNumber() == 1, QStringLiteral("2G goes to the second line"));
    sendKey(editor, Qt::Key_2, Qt::NoModifier, QStringLiteral("2"));
    sendChar(editor, 'j');
    check(cursorOf(editor).blockNumber() == 2, QStringLiteral("2j moves two lines down"));

    editor.revealPosition(editor.document()->findBlockByNumber(1).position());
    sendChar(editor, 'b');
    check(cursorOf(editor).position() == 6, QStringLiteral("b moves to the start of the previous word"));
    sendChar(editor, 'e');
    check(cursorOf(editor).position() == 9, QStringLiteral("e moves to the end of the word"));

    // --- Normal mode swallows unimplemented commands instead of typing or editing -----------
    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(0);
    sendChar(editor, 'z');
    sendKey(editor, Qt::Key_Z, Qt::ShiftModifier, QStringLiteral("Z"));
    check(editor.text() == QStringLiteral("alpha beta"),
          QStringLiteral("unimplemented Normal-mode commands leave the text untouched"));
    sendKey(editor, Qt::Key_D, Qt::ControlModifier);
    check(editor.text() == QStringLiteral("alpha beta"),
          QStringLiteral("Ctrl+D in NORMAL mode does not fall through to delete-line"));
    setText(editor, QStringLiteral("one\n"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier);
    check(editor.text() == QStringLiteral("one\none\n"),
          QStringLiteral("Ctrl+Shift+D keeps the editor's duplicate-line command"));

    // --- Operators, text objects, registers and undo ---------------------------------------
    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(0);
    sendChar(editor, 'd');
    sendChar(editor, 'w');
    check(editor.text() == QStringLiteral("beta"), QStringLiteral("dw deletes through the next word start"));

    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(0);
    sendChar(editor, 'd');
    sendChar(editor, 'e');
    check(editor.text() == QStringLiteral(" beta"), QStringLiteral("de deletes the word inclusively"));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_2, Qt::NoModifier, QStringLiteral("2"));
    sendChar(editor, 'd');
    sendChar(editor, 'd');
    check(editor.text() == QStringLiteral("three\n"), QStringLiteral("2dd deletes two whole lines"));

    setText(editor, QStringLiteral("one\ntwo\n"));
    editor.revealPosition(0);
    sendChar(editor, 'y');
    sendChar(editor, 'y');
    check(editor.text() == QStringLiteral("one\ntwo\n"), QStringLiteral("yy leaves the text alone"));
    sendChar(editor, 'p');
    check(editor.text() == QStringLiteral("one\none\ntwo\n"), QStringLiteral("p pastes a linewise yank below"));
    sendKey(editor, Qt::Key_P, Qt::ShiftModifier, QStringLiteral("P"));
    check(editor.text() == QStringLiteral("one\none\none\ntwo\n"), QStringLiteral("P pastes a linewise yank above"));

    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(0);
    sendChar(editor, 'c');
    sendChar(editor, 'w');
    sendChar(editor, 'X');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("X beta"), QStringLiteral("cw changes the word and enters INSERT"));

    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(2);
    sendChar(editor, 'c');
    sendChar(editor, 'i');
    sendChar(editor, 'w');
    sendChar(editor, 'Y');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("Y beta"), QStringLiteral("ciw changes the inner word"));

    setText(editor, QStringLiteral("f(a, b)"));
    editor.revealPosition(4);
    sendChar(editor, 'd');
    sendChar(editor, 'i');
    sendChar(editor, '(');
    check(editor.text() == QStringLiteral("f()"), QStringLiteral("di( deletes the text inside parentheses"));

    setText(editor, QStringLiteral("QString s = \"text\";"));
    editor.revealPosition(editor.text().indexOf(QLatin1Char { 't' }, 15));
    sendChar(editor, 'd');
    sendChar(editor, 'a');
    sendChar(editor, '"');
    check(editor.text() == QStringLiteral("QString s = ;"), QStringLiteral("da\" deletes the quotes and their text"));

    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(0);
    sendChar(editor, 'x');
    check(editor.text() == QStringLiteral("lpha beta"), QStringLiteral("x deletes the character under the caret"));
    sendKey(editor, Qt::Key_2, Qt::NoModifier, QStringLiteral("2"));
    sendChar(editor, 'x');
    check(editor.text() == QStringLiteral("ha beta"), QStringLiteral("2x deletes two characters"));

    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(0);
    sendChar(editor, 's');
    sendChar(editor, 'Z');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("Zlpha beta"), QStringLiteral("s deletes a character and inserts"));

    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(2);
    sendKey(editor, Qt::Key_D, Qt::ShiftModifier, QStringLiteral("D"));
    check(editor.text() == QStringLiteral("al"), QStringLiteral("D deletes to the end of the line"));

    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(2);
    sendKey(editor, Qt::Key_C, Qt::ShiftModifier, QStringLiteral("C"));
    sendChar(editor, 'Z');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("alZ"), QStringLiteral("C changes to the end of the line"));

    setText(editor, QStringLiteral("one\ntwo\n"));
    editor.revealPosition(0);
    sendChar(editor, 'd');
    sendChar(editor, 'd');
    check(editor.text() == QStringLiteral("two\n"), QStringLiteral("dd deletes the line"));
    sendChar(editor, 'u');
    check(editor.text() == QStringLiteral("one\ntwo\n"), QStringLiteral("u undoes the operator"));
    sendKey(editor, Qt::Key_R, Qt::ControlModifier);
    check(editor.text() == QStringLiteral("two\n"), QStringLiteral("Ctrl+R redoes the operator"));

    // --- Visual char/line -------------------------------------------------------------------
    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(0);
    sendChar(editor, 'v');
    check(label && label->text() == QStringLiteral("VISUAL"), QStringLiteral("v enters VISUAL"));
    sendChar(editor, 'l');
    sendChar(editor, 'l');
    check(cursorOf(editor).selectedText() == QStringLiteral("alp"),
          QStringLiteral("visual motions extend the selection"));
    sendChar(editor, 'd');
    check(editor.text() == QStringLiteral("ha beta"), QStringLiteral("d deletes the visual selection"));
    check(label && label->text() == QStringLiteral("NORMAL"), QStringLiteral("a visual operator returns to NORMAL"));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_V, Qt::ShiftModifier, QStringLiteral("V"));
    check(label && label->text() == QStringLiteral("V-LINE"), QStringLiteral("V enters V-LINE"));
    sendChar(editor, 'j');
    check(cursorOf(editor).selectionStart() == 0 && cursorOf(editor).selectionEnd() == 8,
          QStringLiteral("V-LINE j selects two whole lines"));
    sendChar(editor, 'd');
    check(editor.text() == QStringLiteral("three\n"), QStringLiteral("V-LINE d deletes the selected lines"));

    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(2);
    sendChar(editor, 'v');
    sendChar(editor, 'i');
    sendChar(editor, 'w');
    check(cursorOf(editor).selectedText() == QStringLiteral("alpha"), QStringLiteral("viw selects the inner word"));
    sendChar(editor, 'c');
    sendChar(editor, 'X');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("X beta"),
          QStringLiteral("visual c changes the selection and enters INSERT"));

    setText(editor, QStringLiteral("one\ntwo\n"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_V, Qt::ShiftModifier, QStringLiteral("V"));
    sendChar(editor, 'y');
    check(editor.text() == QStringLiteral("one\ntwo\n"), QStringLiteral("visual y leaves the text alone"));
    sendChar(editor, 'p');
    check(editor.text() == QStringLiteral("one\none\ntwo\n"), QStringLiteral("visual line yank pastes below"));

    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(0);
    sendChar(editor, 'v');
    sendChar(editor, 'l');
    sendChar(editor, 'l');
    sendChar(editor, 'o');
    sendChar(editor, 'l');
    check(cursorOf(editor).selectedText() == QStringLiteral("lp"),
          QStringLiteral("o swaps the active end before extending again"));
    sendKey(editor, Qt::Key_Escape);
    check(!cursorOf(editor).hasSelection(), QStringLiteral("Esc clears the visual selection"));
    check(label && label->text() == QStringLiteral("NORMAL"), QStringLiteral("Esc returns from VISUAL to NORMAL"));

    // --- r and repeat `.` -------------------------------------------------------------------
    setText(editor, QStringLiteral("abcdef"));
    editor.revealPosition(0);
    sendChar(editor, 'r');
    sendChar(editor, 'X');
    check(editor.text() == QStringLiteral("Xbcdef"),
          QStringLiteral("r replaces the character under the caret: %1").arg(editor.text()));
    sendKey(editor, Qt::Key_2, Qt::NoModifier, QStringLiteral("2"));
    sendChar(editor, 'r');
    sendChar(editor, 'Z');
    check(editor.text() == QStringLiteral("ZZcdef"),
          QStringLiteral("2r replaces two characters: %1").arg(editor.text()));
    sendChar(editor, 'r');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("ZZcdef"), QStringLiteral("Esc cancels a pending r without editing"));

    setText(editor, QStringLiteral("abcdef"));
    editor.revealPosition(0);
    sendChar(editor, 'x');
    check(editor.text() == QStringLiteral("bcdef"),
          QStringLiteral("the first x deletes a character: %1").arg(editor.text()));
    sendKey(editor, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
    check(editor.text() == QStringLiteral("cdef"), QStringLiteral(". repeats x: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one two three"));
    editor.revealPosition(0);
    sendChar(editor, 'd');
    sendChar(editor, 'w');
    check(editor.text() == QStringLiteral("two three"), QStringLiteral("dw deletes the first word"));
    sendKey(editor, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
    check(editor.text() == QStringLiteral("three"), QStringLiteral(". repeats dw: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    sendChar(editor, 'd');
    sendChar(editor, 'd');
    check(editor.text() == QStringLiteral("two\nthree\n"), QStringLiteral("dd deletes the first line"));
    sendKey(editor, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
    check(editor.text() == QStringLiteral("three\n"), QStringLiteral(". repeats dd: %1").arg(editor.text()));

    setText(editor, QStringLiteral("abc"));
    editor.revealPosition(0);
    sendChar(editor, 'i');
    sendChar(editor, 'X');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("Xabc"), QStringLiteral("insert session inserts X"));
    sendKey(editor, Qt::Key_0, Qt::NoModifier, QStringLiteral("0"));
    sendKey(editor, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
    check(editor.text() == QStringLiteral("XXabc"),
          QStringLiteral(". repeats an insert session: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one two three"));
    editor.revealPosition(0);
    sendChar(editor, 'c');
    sendChar(editor, 'w');
    sendChar(editor, 'X');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("X two three"), QStringLiteral("cw changes the first word"));
    sendChar(editor, 'w');
    sendKey(editor, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
    check(editor.text() == QStringLiteral("X X three"),
          QStringLiteral(". repeats a change operator with its insert text: %1").arg(editor.text()));

    setText(editor, QStringLiteral("abcdef"));
    editor.revealPosition(0);
    sendChar(editor, 'x');
    sendKey(editor, Qt::Key_2, Qt::NoModifier, QStringLiteral("2"));
    sendKey(editor, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
    check(editor.text() == QStringLiteral("def"), QStringLiteral("2. repeats the change twice: %1").arg(editor.text()));

    // --- R replace mode and macros ----------------------------------------------------------
    setText(editor, QStringLiteral("abcdef"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_R, Qt::ShiftModifier, QStringLiteral("R"));
    check(label && label->text() == QStringLiteral("REPLACE"), QStringLiteral("R enters REPLACE"));
    sendKey(editor, Qt::Key_X, Qt::ShiftModifier, QStringLiteral("X"));
    sendKey(editor, Qt::Key_Y, Qt::ShiftModifier, QStringLiteral("Y"));
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("XYcdef"), QStringLiteral("R overwrites characters: %1").arg(editor.text()));
    check(label && label->text() == QStringLiteral("NORMAL"), QStringLiteral("Esc leaves REPLACE"));

    setText(editor, QStringLiteral("abcdef"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_R, Qt::ShiftModifier, QStringLiteral("R"));
    sendChar(editor, '1');
    sendChar(editor, '2');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("12cdef"),
          QStringLiteral("R can overwrite with digits: %1").arg(editor.text()));
    editor.revealPosition(2);
    sendKey(editor, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
    check(editor.text() == QStringLiteral("1212ef"), QStringLiteral(". repeats an R session"));

    setText(editor, QStringLiteral("abcdef"));
    editor.revealPosition(0);
    sendChar(editor, 'q');
    sendChar(editor, 'a');
    check(label && label->text().contains(QStringLiteral("REC @a")),
          QStringLiteral("qa starts recording macro a: %1").arg(label ? label->text() : QString()));
    sendChar(editor, 'x');
    sendChar(editor, 'q');
    check(label && label->text() == QStringLiteral("NORMAL"), QStringLiteral("q stops macro recording"));
    check(editor.text() == QStringLiteral("bcdef"), QStringLiteral("the recorded x ran once: %1").arg(editor.text()));
    sendKey(editor, Qt::Key_At, Qt::ShiftModifier, QStringLiteral("@"));
    sendChar(editor, 'a');
    check(editor.text() == QStringLiteral("cdef"), QStringLiteral("@a replays macro a"));
    sendKey(editor, Qt::Key_2, Qt::NoModifier, QStringLiteral("2"));
    sendKey(editor, Qt::Key_At, Qt::ShiftModifier, QStringLiteral("@"));
    sendChar(editor, 'a');
    check(editor.text() == QStringLiteral("ef"), QStringLiteral("2@a replays macro a twice"));
    sendKey(editor, Qt::Key_At, Qt::ShiftModifier, QStringLiteral("@"));
    sendKey(editor, Qt::Key_At, Qt::ShiftModifier, QStringLiteral("@"));
    check(editor.text() == QStringLiteral("f"), QStringLiteral("@@ repeats the last macro"));

    setText(editor, QStringLiteral("one two three"));
    editor.revealPosition(0);
    sendChar(editor, 'q');
    sendChar(editor, 'd');
    sendChar(editor, 'd');
    sendChar(editor, 'w');
    sendChar(editor, 'q');
    check(editor.text() == QStringLiteral("two three"), QStringLiteral("the dw macro ran once"));
    sendKey(editor, Qt::Key_At, Qt::ShiftModifier, QStringLiteral("@"));
    sendChar(editor, 'd');
    check(editor.text() == QStringLiteral("three"), QStringLiteral("a macro can replay an operator"));

    setText(editor, QStringLiteral("abc"));
    editor.revealPosition(0);
    sendChar(editor, 'q');
    sendChar(editor, 'i');
    sendChar(editor, 'i');
    sendKey(editor, Qt::Key_X, Qt::ShiftModifier, QStringLiteral("X"));
    sendKey(editor, Qt::Key_Escape);
    sendChar(editor, 'q');
    check(editor.text() == QStringLiteral("Xabc"), QStringLiteral("the insert macro ran once"));
    sendKey(editor, Qt::Key_0, Qt::NoModifier, QStringLiteral("0"));
    sendKey(editor, Qt::Key_At, Qt::ShiftModifier, QStringLiteral("@"));
    sendChar(editor, 'i');
    check(editor.text() == QStringLiteral("XXabc"), QStringLiteral("a macro can replay an insert session"));

    setText(editor, QStringLiteral("abcdef"));
    editor.revealPosition(0);
    sendChar(editor, 'q');
    sendChar(editor, 'e');
    sendChar(editor, 'x');
    sendKey(editor, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
    sendChar(editor, 'q');
    check(editor.text() == QStringLiteral("cdef"), QStringLiteral("x then . inside a macro records both commands"));
    sendKey(editor, Qt::Key_At, Qt::ShiftModifier, QStringLiteral("@"));
    sendChar(editor, 'e');
    check(editor.text() == QStringLiteral("ef"), QStringLiteral("a macro containing . replays the dot once"));

    // --- Named registers --------------------------------------------------------------------
    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    sendRegister(editor, QStringLiteral("a"));
    sendChar(editor, 'y');
    sendChar(editor, 'y');
    sendChar(editor, 'j');
    sendRegister(editor, QStringLiteral("a"));
    sendChar(editor, 'p');
    check(editor.text() == QStringLiteral("one\ntwo\none\nthree\n"),
          QStringLiteral("\"ayy and \"ap use a named register: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one\ntwo\n"));
    editor.revealPosition(0);
    sendRegister(editor, QStringLiteral("a"));
    sendChar(editor, 'y');
    sendChar(editor, 'y');
    sendChar(editor, 'j');
    sendRegister(editor, QStringLiteral("A"));
    sendChar(editor, 'y');
    sendChar(editor, 'y');
    sendRegister(editor, QStringLiteral("a"));
    sendChar(editor, 'p');
    check(editor.text() == QStringLiteral("one\ntwo\none\ntwo\n"),
          QStringLiteral("\"Ayy appends whole lines to a named register: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one\ntwo\n"));
    editor.revealPosition(0);
    sendChar(editor, 'y');
    sendChar(editor, 'y');
    sendChar(editor, 'j');
    sendRegister(editor, QStringLiteral("_"));
    sendChar(editor, 'd');
    sendChar(editor, 'd');
    sendChar(editor, 'p');
    check(editor.text() == QStringLiteral("one\none\n"),
          QStringLiteral("\"_dd keeps the unnamed register intact: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one\ntwo\n"));
    editor.revealPosition(0);
    sendChar(editor, 'd');
    sendChar(editor, 'd');
    sendRegister(editor, QStringLiteral("1"));
    sendChar(editor, 'p');
    check(editor.text() == QStringLiteral("two\none\n"),
          QStringLiteral("\"1p reads the newest delete register: %1").arg(editor.text()));

    // --- f/t/F/T and ;/, --------------------------------------------------------------------
    setText(editor, QStringLiteral("a,b,c,d"));
    editor.revealPosition(0);
    sendChar(editor, 'f');
    sendKey(editor, Qt::Key_Comma, Qt::NoModifier, QStringLiteral(","));
    check(cursorOf(editor).position() == 1, QStringLiteral("f, moves to the next comma"));
    sendKey(editor, Qt::Key_Semicolon, Qt::NoModifier, QStringLiteral(";"));
    check(cursorOf(editor).position() == 3, QStringLiteral("; repeats the character search"));
    sendKey(editor, Qt::Key_Comma, Qt::NoModifier, QStringLiteral(","));
    check(cursorOf(editor).position() == 1, QStringLiteral(", reverses the character search"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_2, Qt::NoModifier, QStringLiteral("2"));
    sendChar(editor, 'f');
    sendKey(editor, Qt::Key_Comma, Qt::NoModifier, QStringLiteral(","));
    check(cursorOf(editor).position() == 3, QStringLiteral("2f, finds the second comma"));
    setText(editor, QStringLiteral("ab,cd"));
    editor.revealPosition(0);
    sendChar(editor, 't');
    sendKey(editor, Qt::Key_Comma, Qt::NoModifier, QStringLiteral(","));
    check(cursorOf(editor).position() == 1, QStringLiteral("t, stops before the comma"));
    setText(editor, QStringLiteral("a,b,c"));
    editor.revealPosition(4);
    sendKey(editor, Qt::Key_F, Qt::ShiftModifier, QStringLiteral("F"));
    sendKey(editor, Qt::Key_Comma, Qt::NoModifier, QStringLiteral(","));
    check(cursorOf(editor).position() == 3, QStringLiteral("F, searches backwards"));

    setText(editor, QStringLiteral("a,b,c"));
    editor.revealPosition(0);
    sendChar(editor, 'd');
    sendChar(editor, 'f');
    sendKey(editor, Qt::Key_Comma, Qt::NoModifier, QStringLiteral(","));
    check(editor.text() == QStringLiteral("b,c"), QStringLiteral("df, deletes through the found character"));

    setText(editor, QStringLiteral("a,b"));
    editor.revealPosition(0);
    sendChar(editor, 'd');
    sendChar(editor, 't');
    sendKey(editor, Qt::Key_Comma, Qt::NoModifier, QStringLiteral(","));
    check(editor.text() == QStringLiteral(",b"), QStringLiteral("dt, deletes up to the found character"));

    // --- % / indentation / J / folds ---------------------------------------------------------
    setText(editor, QStringLiteral("a(b)c"));
    editor.revealPosition(1);
    sendKey(editor, Qt::Key_Percent, Qt::ShiftModifier, QStringLiteral("%"));
    check(cursorOf(editor).position() == 3, QStringLiteral("% jumps to the matching bracket"));
    sendKey(editor, Qt::Key_Percent, Qt::ShiftModifier, QStringLiteral("%"));
    check(cursorOf(editor).position() == 1, QStringLiteral("% jumps back to the opening bracket"));
    editor.revealPosition(1);
    sendChar(editor, 'd');
    sendKey(editor, Qt::Key_Percent, Qt::ShiftModifier, QStringLiteral("%"));
    check(editor.text() == QStringLiteral("ac"), QStringLiteral("d% deletes through the matching bracket"));

    setText(editor, QStringLiteral("a b(c)"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_Percent, Qt::ShiftModifier, QStringLiteral("%"));
    check(cursorOf(editor).position() == 5, QStringLiteral("% finds the next bracket on the line"));

    setText(editor, QStringLiteral("one\ntwo\nthree"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_Greater, Qt::ShiftModifier, QStringLiteral(">"));
    sendKey(editor, Qt::Key_Greater, Qt::ShiftModifier, QStringLiteral(">"));
    {
        const QStringList lines = editor.text().split(QLatin1Char { '\n' });
        check(lines.size() == 3 && lines.at(0).trimmed() == QStringLiteral("one") &&
                  lines.at(0) != QStringLiteral("one") && lines.at(1) == QStringLiteral("two"),
              QStringLiteral(">> indents the current line"));
    }
    sendKey(editor, Qt::Key_Less, Qt::ShiftModifier, QStringLiteral("<"));
    sendKey(editor, Qt::Key_Less, Qt::ShiftModifier, QStringLiteral("<"));
    check(editor.text() == QStringLiteral("one\ntwo\nthree"), QStringLiteral("<< outdents the current line"));

    editor.revealPosition(0);
    sendKey(editor, Qt::Key_2, Qt::NoModifier, QStringLiteral("2"));
    sendKey(editor, Qt::Key_Greater, Qt::ShiftModifier, QStringLiteral(">"));
    sendKey(editor, Qt::Key_Greater, Qt::ShiftModifier, QStringLiteral(">"));
    {
        const QStringList lines = editor.text().split(QLatin1Char { '\n' });
        check(lines.size() == 3 && lines.at(0) != QStringLiteral("one") && lines.at(1) != QStringLiteral("two") &&
                  lines.at(2) == QStringLiteral("three"),
              QStringLiteral("2>> indents two lines"));
    }

    setText(editor, QStringLiteral("one\ntwo\nthree"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_V, Qt::ShiftModifier, QStringLiteral("V"));
    sendChar(editor, 'j');
    sendKey(editor, Qt::Key_Greater, Qt::ShiftModifier, QStringLiteral(">"));
    {
        const QStringList lines = editor.text().split(QLatin1Char { '\n' });
        check(lines.size() == 3 && lines.at(0) != QStringLiteral("one") && lines.at(1) != QStringLiteral("two") &&
                  lines.at(2) == QStringLiteral("three"),
              QStringLiteral("Vj> indents the selected lines"));
    }

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_J, Qt::ShiftModifier, QStringLiteral("J"));
    check(editor.text() == QStringLiteral("one two\nthree\n"), QStringLiteral("J joins the next line"));

    setText(editor, QStringLiteral("one\ntwo\nthree\nfour\n"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_3, Qt::NoModifier, QStringLiteral("3"));
    sendKey(editor, Qt::Key_J, Qt::ShiftModifier, QStringLiteral("J"));
    check(editor.text() == QStringLiteral("one two three\nfour\n"), QStringLiteral("3J joins three lines"));

    setText(editor, QStringLiteral("one\ntwo\n"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_Greater, Qt::ShiftModifier, QStringLiteral(">"));
    sendKey(editor, Qt::Key_Greater, Qt::ShiftModifier, QStringLiteral(">"));
    sendChar(editor, 'j');
    sendKey(editor, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
    {
        const QStringList lines = editor.text().split(QLatin1Char { '\n' });
        check(lines.size() == 3 && lines.at(0) != QStringLiteral("one") && lines.at(1) != QStringLiteral("two"),
              QStringLiteral(". repeats >> on the next line"));
    }

    setText(editor, QStringLiteral("one\ntwo\n"));
    editor.revealPosition(0);
    sendChar(editor, 'z');
    sendChar(editor, 'a');
    sendChar(editor, 'z');
    sendKey(editor, Qt::Key_R, Qt::ShiftModifier, QStringLiteral("R"));
    sendChar(editor, 'z');
    sendKey(editor, Qt::Key_M, Qt::ShiftModifier, QStringLiteral("M"));
    check(editor.text() == QStringLiteral("one\ntwo\n"), QStringLiteral("za/zR/zM do not modify the text"));
    check(label && label->text() == QStringLiteral("NORMAL"), QStringLiteral("fold commands stay in NORMAL"));

    // --- Visual block -----------------------------------------------------------------------
    setText(editor, QStringLiteral("abcd\nefgh\nijkl"));
    editor.revealPosition(1);
    sendKey(editor, Qt::Key_V, Qt::ControlModifier, QString());
    check(label && label->text() == QStringLiteral("V-BLOCK"), QStringLiteral("Ctrl+V enters V-BLOCK"));
    sendChar(editor, 'j');
    sendChar(editor, 'd');
    check(editor.text() == QStringLiteral("acd\negh\nijkl"),
          QStringLiteral("block d deletes one column from each line"));
    check(label && label->text() == QStringLiteral("NORMAL"), QStringLiteral("block d returns to NORMAL"));

    setText(editor, QStringLiteral("abcd\nefgh"));
    editor.revealPosition(1);
    sendKey(editor, Qt::Key_V, Qt::ControlModifier, QString());
    sendChar(editor, 'j');
    sendKey(editor, Qt::Key_I, Qt::ShiftModifier, QStringLiteral("I"));
    sendKey(editor, Qt::Key_X, Qt::ShiftModifier, QStringLiteral("X"));
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("aXbcd\neXfgh"),
          QStringLiteral("block I inserts on every line: %1").arg(editor.text()));

    setText(editor, QStringLiteral("abcd\nefgh"));
    editor.revealPosition(1);
    sendKey(editor, Qt::Key_V, Qt::ControlModifier, QString());
    sendChar(editor, 'j');
    sendKey(editor, Qt::Key_A, Qt::ShiftModifier, QStringLiteral("A"));
    sendKey(editor, Qt::Key_X, Qt::ShiftModifier, QStringLiteral("X"));
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("abXcd\nefXgh"),
          QStringLiteral("block A appends after every line's block: %1").arg(editor.text()));

    setText(editor, QStringLiteral("abcd\nefgh"));
    editor.revealPosition(1);
    sendKey(editor, Qt::Key_V, Qt::ControlModifier, QString());
    sendChar(editor, 'j');
    sendChar(editor, 'c');
    sendKey(editor, Qt::Key_X, Qt::ShiftModifier, QStringLiteral("X"));
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("aXcd\neXgh"), QStringLiteral("block c changes every line's block"));

    setText(editor, QStringLiteral("abcd\nefgh"));
    editor.revealPosition(1);
    sendKey(editor, Qt::Key_V, Qt::ControlModifier, QString());
    sendChar(editor, 'j');
    sendChar(editor, 'y');
    check(editor.text() == QStringLiteral("abcd\nefgh"),
          QStringLiteral("block y leaves the text alone: %1").arg(editor.text()));
    sendChar(editor, 'p');
    check(editor.text() == QStringLiteral("abb\nfcd\nefgh"),
          QStringLiteral("block yank is in the unnamed register: %1").arg(editor.text()));

    // --- Insert-session undo grouping -------------------------------------------------------
    setText(editor, QStringLiteral("abc"));
    editor.revealPosition(0);
    sendChar(editor, 'i');
    sendChar(editor, 'X');
    sendChar(editor, 'Y');
    sendChar(editor, 'Z');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("XYZabc"), QStringLiteral("the insert session inserted three characters"));
    sendChar(editor, 'u');
    check(editor.text() == QStringLiteral("abc"), QStringLiteral("u undoes the whole insert session"));
    sendKey(editor, Qt::Key_R, Qt::ControlModifier);
    check(editor.text() == QStringLiteral("XYZabc"), QStringLiteral("Ctrl+R redoes the whole insert session"));
    sendChar(editor, 'u');
    check(editor.text() == QStringLiteral("abc"), QStringLiteral("u undoes the insert session again"));

    setText(editor, QStringLiteral("one\ntwo\nthree"));
    editor.revealPosition(editor.document()->findBlockByNumber(1).position());
    sendChar(editor, 'd');
    sendChar(editor, 'd');
    sendChar(editor, 'u');
    check(editor.text() == QStringLiteral("one\ntwo\nthree") && cursorOf(editor).blockNumber() == 1,
          QStringLiteral("u after dd restores the deleted line and its cursor: block %1")
              .arg(cursorOf(editor).blockNumber()));

    setText(editor, QStringLiteral("foo bar"));
    editor.revealPosition(0);
    sendChar(editor, 'c');
    sendChar(editor, 'w');
    sendChar(editor, 'X');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("X bar"), QStringLiteral("cw changed the word"));
    sendChar(editor, 'u');
    check(editor.text() == QStringLiteral("foo bar"), QStringLiteral("u undoes cw's delete and insert together"));

    setText(editor, QStringLiteral("abc"));
    editor.revealPosition(0);
    sendChar(editor, 'o');
    sendChar(editor, 'X');
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("abc\nX"), QStringLiteral("o opened a line and inserted X"));
    sendChar(editor, 'u');
    check(editor.text() == QStringLiteral("abc"), QStringLiteral("u undoes the opened line and insert"));

    setText(editor, QStringLiteral("abc"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_R, Qt::ShiftModifier, QStringLiteral("R"));
    sendKey(editor, Qt::Key_X, Qt::ShiftModifier, QStringLiteral("X"));
    sendKey(editor, Qt::Key_Y, Qt::ShiftModifier, QStringLiteral("Y"));
    sendKey(editor, Qt::Key_Escape);
    check(editor.text() == QStringLiteral("XYc"), QStringLiteral("R overwrote two characters"));
    sendChar(editor, 'u');
    check(editor.text() == QStringLiteral("abc"),
          QStringLiteral("u undoes the whole R session: %1").arg(editor.text()));

    // --- Visual marks and gv ----------------------------------------------------------------
    setText(editor, QStringLiteral("alpha beta"));
    editor.revealPosition(0);
    sendChar(editor, 'v');
    sendChar(editor, 'l');
    sendChar(editor, 'l');
    sendKey(editor, Qt::Key_Escape);
    editor.revealPosition(0);
    sendChar(editor, 'g');
    sendKey(editor, Qt::Key_V, Qt::ShiftModifier, QStringLiteral("V"));
    check(cursorOf(editor).selectedText() == QStringLiteral("alp") && label &&
              label->text() == QStringLiteral("VISUAL"),
          QStringLiteral("gv reselects the last characterwise visual area"));
    sendKey(editor, Qt::Key_Escape);

    setText(editor, QStringLiteral("one\ntwo\nthree"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_V, Qt::ShiftModifier, QStringLiteral("V"));
    sendChar(editor, 'j');
    sendKey(editor, Qt::Key_Escape);
    editor.revealPosition(0);
    sendChar(editor, 'g');
    sendKey(editor, Qt::Key_V, Qt::ShiftModifier, QStringLiteral("V"));
    check(label && label->text() == QStringLiteral("V-LINE") && cursorOf(editor).selectionStart() == 0 &&
              cursorOf(editor).selectionEnd() == 8,
          QStringLiteral("gv reselects the last linewise visual area"));
    sendKey(editor, Qt::Key_Escape);

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_V, Qt::ShiftModifier, QStringLiteral("V"));
    sendChar(editor, 'j');
    sendKey(editor, Qt::Key_Escape);
    editor.revealPosition(editor.document()->findBlockByNumber(2).position());
    submitEx(editor, QStringLiteral("'<,'>s/o/O/g"));
    check(editor.text() == QStringLiteral("One\ntwO\nthree\n"),
          QStringLiteral("'<,'> addresses the last visual range: %1").arg(editor.text()));

    // --- Scrolling --------------------------------------------------------------------------
    {
        QString many;
        for (int line = 0; line < 200; ++line)
        {
            many += QStringLiteral("line %1\n").arg(line);
        }
        setText(editor, many);
        editor.revealPosition(0);
        sendKey(editor, Qt::Key_D, Qt::ControlModifier);
        check(cursorOf(editor).blockNumber() > 0, QStringLiteral("Ctrl+D moves the cursor down"));
        const int afterDown = cursorOf(editor).blockNumber();
        sendKey(editor, Qt::Key_U, Qt::ControlModifier);
        check(cursorOf(editor).blockNumber() < afterDown, QStringLiteral("Ctrl+U moves the cursor up"));
        sendKey(editor, Qt::Key_D, Qt::ControlModifier);
        const int beforePage = cursorOf(editor).blockNumber();
        sendKey(editor, Qt::Key_B, Qt::ControlModifier);
        check(cursorOf(editor).blockNumber() < beforePage,
              QStringLiteral("Ctrl+B pages up: %1 -> %2").arg(beforePage).arg(cursorOf(editor).blockNumber()));

        auto* viewer = editor.findChild<SuTextViewer*>();
        auto* edit = viewer ? qobject_cast<QPlainTextEdit*>(viewer->inputWidget()) : nullptr;
        check(edit != nullptr, QStringLiteral("the editor input widget is available"));
        if (edit)
        {
            QScrollBar* bar = edit->verticalScrollBar();
            editor.revealPosition(0);
            const int beforeScroll = bar->value();
            sendKey(editor, Qt::Key_E, Qt::ControlModifier);
            check(bar->value() > beforeScroll, QStringLiteral("Ctrl+E scrolls one line down"));
            const int afterE = bar->value();
            sendKey(editor, Qt::Key_Y, Qt::ControlModifier);
            check(bar->value() < afterE, QStringLiteral("Ctrl+Y scrolls one line up"));

            editor.revealPosition(editor.document()->findBlockByNumber(100).position());
            QCoreApplication::processEvents();
            sendChar(editor, 'z');
            sendChar(editor, 'z');
            const int centered = bar->value();
            sendChar(editor, 'z');
            sendKey(editor, Qt::Key_T, Qt::ShiftModifier, QStringLiteral("T"));
            const int top = bar->value();
            sendChar(editor, 'z');
            sendKey(editor, Qt::Key_B, Qt::ShiftModifier, QStringLiteral("B"));
            const int bottom = bar->value();
            check(top < centered && centered < bottom, QStringLiteral("zz/zt/zb position the cursor"));
        }
        check(label && label->text() == QStringLiteral("NORMAL"), QStringLiteral("scroll commands stay in NORMAL"));

        editor.revealPosition(editor.document()->findBlockByNumber(100).position());
        QCoreApplication::processEvents();
        sendKey(editor, Qt::Key_H, Qt::ShiftModifier, QStringLiteral("H"));
        const int viewportTop = cursorOf(editor).blockNumber();
        sendKey(editor, Qt::Key_L, Qt::ShiftModifier, QStringLiteral("L"));
        const int viewportBottom = cursorOf(editor).blockNumber();
        sendKey(editor, Qt::Key_M, Qt::ShiftModifier, QStringLiteral("M"));
        const int viewportMiddle = cursorOf(editor).blockNumber();
        check(viewportTop < viewportMiddle && viewportMiddle < viewportBottom,
              QStringLiteral("H/M/L jump to the visible top/middle/bottom"));
    }

    // --- Search and the command line --------------------------------------------------------
    setText(editor, QStringLiteral("foo bar foo"));
    editor.revealPosition(0);
    submitSearch(editor, QStringLiteral("foo"));
    check(cursorOf(editor).selectedText() == QStringLiteral("foo"), QStringLiteral("/ searches for a literal pattern"));
    sendChar(editor, 'n');
    check(cursorOf(editor).selectionStart() == 8, QStringLiteral("n finds the next match"));
    sendKey(editor, Qt::Key_N, Qt::ShiftModifier, QStringLiteral("N"));
    check(cursorOf(editor).selectionStart() == 0, QStringLiteral("N finds the previous match"));
    submitEx(editor, QStringLiteral("noh"));
    check(!cursorOf(editor).hasSelection(), QStringLiteral(":noh clears the search selection"));

    setText(editor, QStringLiteral("foo bar foo"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_Asterisk, Qt::ShiftModifier, QStringLiteral("*"));
    check(cursorOf(editor).selectionStart() == 8, QStringLiteral("* searches the word under the cursor"));
    sendChar(editor, 'n');
    check(cursorOf(editor).selectionStart() == 0, QStringLiteral("n continues the * search with wrapping"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_NumberSign, Qt::ShiftModifier, QStringLiteral("#"));
    check(cursorOf(editor).selectionStart() == 8, QStringLiteral("# searches the previous occurrence"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_2, Qt::NoModifier, QStringLiteral("2"));
    sendKey(editor, Qt::Key_Asterisk, Qt::ShiftModifier, QStringLiteral("*"));
    check(cursorOf(editor).selectionStart() == 0, QStringLiteral("2* finds the second occurrence"));

    setText(editor, QStringLiteral("foo foobar foo"));
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_Asterisk, Qt::ShiftModifier, QStringLiteral("*"));
    check(cursorOf(editor).selectionStart() == 11, QStringLiteral("* uses whole-word matches"));
    editor.revealPosition(0);
    sendChar(editor, 'g');
    sendKey(editor, Qt::Key_Asterisk, Qt::ShiftModifier, QStringLiteral("*"));
    check(cursorOf(editor).selectionStart() == 4, QStringLiteral("g* searches without whole-word boundaries"));
    editor.revealPosition(0);
    sendChar(editor, 'g');
    sendKey(editor, Qt::Key_NumberSign, Qt::ShiftModifier, QStringLiteral("#"));
    check(cursorOf(editor).selectionStart() == 11,
          QStringLiteral("g# searches backwards without boundaries: %1").arg(cursorOf(editor).selectionStart()));

    setVimSetting(false);
    setVimSetting(true);
    setText(editor, QStringLiteral("one\ntwo\nthree"));
    editor.revealPosition(editor.document()->findBlockByNumber(1).position() + 1);
    sendChar(editor, 'm');
    sendChar(editor, 'a');
    editor.revealPosition(0);
    sendKey(editor, Qt::Key_Apostrophe, Qt::NoModifier, QStringLiteral("'"));
    sendChar(editor, 'a');
    check(cursorOf(editor).blockNumber() == 1 && cursorOf(editor).positionInBlock() == 0,
          QStringLiteral("'a jumps to the marked line"));
    sendKey(editor, Qt::Key_Apostrophe, Qt::NoModifier, QStringLiteral("'"));
    sendKey(editor, Qt::Key_Apostrophe, Qt::NoModifier, QStringLiteral("'"));
    check(cursorOf(editor).blockNumber() == 0,
          QStringLiteral("'' jumps to the previous jump: block %1").arg(cursorOf(editor).blockNumber()));
    sendKey(editor, Qt::Key_QuoteLeft, Qt::NoModifier, QStringLiteral("`"));
    sendChar(editor, 'a');
    check(cursorOf(editor).position() == editor.document()->findBlockByNumber(1).position() + 1,
          QStringLiteral("`a jumps to the exact mark position: %1 vs %2")
              .arg(cursorOf(editor).position())
              .arg(editor.document()->findBlockByNumber(1).position() + 1));
    sendChar(editor, 'm');
    sendKey(editor, Qt::Key_Escape);
    check(cursorOf(editor).blockNumber() == 1,
          QStringLiteral("Esc cancels a pending mark set: block %1").arg(cursorOf(editor).blockNumber()));

    editor.revealPosition(0);
    sendKey(editor, Qt::Key_Apostrophe, Qt::NoModifier, QStringLiteral("'"));
    sendChar(editor, 'a');
    check(cursorOf(editor).blockNumber() == 1, QStringLiteral("the first mark jump is recorded"));
    sendKey(editor, Qt::Key_O, Qt::ControlModifier);
    check(cursorOf(editor).blockNumber() == 0, QStringLiteral("Ctrl+O jumps back to the origin"));
    sendKey(editor, Qt::Key_I, Qt::ControlModifier);
    check(cursorOf(editor).blockNumber() == 1,
          QStringLiteral("Ctrl+I jumps forward again: block %1").arg(cursorOf(editor).blockNumber()));

    setText(editor, QStringLiteral("one two\nthree two\n"));
    editor.revealPosition(0);
    submitEx(editor, QStringLiteral("s/two/TWO/"));
    check(editor.document()->firstBlock().text() == QStringLiteral("one TWO"),
          QStringLiteral(":s substitutes on the current line"));
    submitEx(editor, QStringLiteral("%s/two/TWO/g"));
    check(editor.document()->findBlockByNumber(1).text() == QStringLiteral("three TWO"),
          QStringLiteral(":%s substitutes the whole document"));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    submitEx(editor, QStringLiteral("1,2s/o/O/g"));
    check(editor.text() == QStringLiteral("One\ntwO\nthree\n"),
          QStringLiteral(":1,2s applies a range with g: %1").arg(editor.text()));

    setText(editor, QStringLiteral("abc123\n"));
    editor.revealPosition(0);
    submitEx(editor, QStringLiteral("s/([a-z]+)([0-9]+)/\\2-\\1/"));
    check(editor.text() == QStringLiteral("123-abc\n"),
          QStringLiteral(":s supports a regular expression and captures: %1").arg(editor.text()));

    setText(editor, QStringLiteral("abc\n"));
    editor.revealPosition(0);
    submitEx(editor, QStringLiteral("s/ABC/xyz/i"));
    check(editor.text() == QStringLiteral("xyz\n"), QStringLiteral(":s supports the i flag"));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    submitEx(editor, QStringLiteral("t$"));
    check(editor.text() == QStringLiteral("one\ntwo\nthree\none\n"),
          QStringLiteral(":t$ copies the current line after the last line: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    submitEx(editor, QStringLiteral("m$"));
    check(editor.text() == QStringLiteral("two\nthree\none\n"),
          QStringLiteral(":m$ moves the current line after the last line: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    submitEx(editor, QStringLiteral("2,3d"));
    check(editor.text() == QStringLiteral("one\n"), QStringLiteral(":2,3d deletes a line range"));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(0);
    submitEx(editor, QStringLiteral("1,2t0"));
    check(editor.text() == QStringLiteral("one\ntwo\none\ntwo\nthree\n"),
          QStringLiteral(":1,2t0 copies a range to the top: %1").arg(editor.text()));

    setText(editor, QStringLiteral("keep\nfoo one\nbar\nfoo two\nkeep\n"));
    submitEx(editor, QStringLiteral("g/foo/d"));
    check(editor.text() == QStringLiteral("keep\nbar\nkeep\n"),
          QStringLiteral(":g/foo/d deletes matching lines: %1").arg(editor.text()));

    setText(editor, QStringLiteral("keep\nfoo one\nbar\nfoo two\n"));
    submitEx(editor, QStringLiteral("v/foo/d"));
    check(editor.text() == QStringLiteral("foo one\nfoo two\n"),
          QStringLiteral(":v/foo/d deletes non-matching lines: %1").arg(editor.text()));

    setText(editor, QStringLiteral("foo one\nkeep\nfoo two\n"));
    submitEx(editor, QStringLiteral("g/foo/s/foo/FOO/g"));
    check(editor.text() == QStringLiteral("FOO one\nkeep\nFOO two\n"),
          QStringLiteral(":g/foo/s substitutes only matching lines: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one\nfoo\nkeep\nfoo\n"));
    submitEx(editor, QStringLiteral("2,3g/foo/s/foo/X/"));
    check(editor.text() == QStringLiteral("one\nX\nkeep\nfoo\n"),
          QStringLiteral(":g respects the ex range: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    submitEx(editor, QStringLiteral("%normal A;"));
    check(editor.text() == QStringLiteral("one;\ntwo;\nthree;\n"),
          QStringLiteral(":normal A; appends to every line: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    submitEx(editor, QStringLiteral("2,3normal I//"));
    check(editor.text() == QStringLiteral("one\n//two\n//three\n"),
          QStringLiteral(":normal I inserts on the selected lines: %1").arg(editor.text()));

    setText(editor, QStringLiteral("one\ntwo\nthree\n"));
    editor.revealPosition(editor.document()->findBlockByNumber(1).position());
    submitEx(editor, QStringLiteral("normal dd"));
    check(editor.text() == QStringLiteral("one\nthree\n"), QStringLiteral(":normal dd deletes the current line"));

    setText(editor, QStringLiteral("one\ntwo\n"));
    editor.revealPosition(0);
    submitEx(editor, QStringLiteral("normal x"));
    check(editor.text() == QStringLiteral("ne\ntwo\n"),
          QStringLiteral(":normal x deletes the first non-blank: %1").arg(editor.text()));

    QTemporaryDir saveDirectory;
    check(saveDirectory.isValid(), QStringLiteral("the :saveas fixture directory exists"));
    const QString savePath = saveDirectory.path() + QStringLiteral("/saved.txt");
    setText(editor, QStringLiteral("saved text\n"));
    submitEx(editor, QStringLiteral("saveas %1").arg(savePath));
    check(editor.filePath() == savePath, QStringLiteral(":saveas updates the editor path"));
    {
        QFile file { savePath };
        check(file.open(QIODevice::ReadOnly), QStringLiteral("the :saveas target is readable"));
        check(file.readAll() == QByteArray { "saved text\n" }, QStringLiteral(":saveas writes the buffer"));
    }

    setText(editor, QStringLiteral("one\ntwo\n"));
    submitEx(editor, QStringLiteral("2"));
    check(cursorOf(editor).blockNumber() == 1, QStringLiteral(":2 jumps to the second line"));

    QTemporaryDir editDirectory;
    check(editDirectory.isValid(), QStringLiteral("the :e fixture directory exists"));
    const QString editPath = editDirectory.path() + QStringLiteral("/loaded.txt");
    {
        QFile file { editPath };
        check(file.open(QIODevice::WriteOnly | QIODevice::Truncate), QStringLiteral("the :e fixture is written"));
        file.write("loaded\n");
    }
    setText(editor, QStringLiteral("dirty\n"));
    submitEx(editor, QStringLiteral("e %1").arg(editPath));
    check(editor.text() == QStringLiteral("dirty\n"), QStringLiteral(":e refuses to discard a modified buffer"));
    submitEx(editor, QStringLiteral("e! %1").arg(editPath));
    check(editor.text() == QStringLiteral("loaded\n") && editor.filePath() == editPath,
          QStringLiteral(":e! opens the requested file"));

    submitEx(editor, QStringLiteral("2"));
    sendKey(editor, Qt::Key_Colon, Qt::NoModifier, QStringLiteral(":"));
    auto* historyLine = editor.findChild<QLineEdit*>(QStringLiteral("vimCommandLineEdit"));
    check(historyLine != nullptr, QStringLiteral("the command line is available for history"));
    if (historyLine)
    {
        const auto sendLineKey = [&](int key, const QString& text = QString())
        {
            QKeyEvent event { QEvent::KeyPress, key, Qt::NoModifier, text };
            QApplication::sendEvent(historyLine, &event);
            QCoreApplication::processEvents();
        };
        sendLineKey(Qt::Key_Up);
        check(historyLine->text() == QStringLiteral("2"), QStringLiteral("Up recalls the previous ex command"));
        sendLineKey(Qt::Key_Down);
        check(historyLine->text().isEmpty(), QStringLiteral("Down returns to the empty command"));
        sendLineKey(Qt::Key_Escape);
    }
    submitSearch(editor, QStringLiteral("loaded"));
    sendKey(editor, Qt::Key_Slash, Qt::NoModifier, QStringLiteral("/"));
    if (historyLine)
    {
        QKeyEvent up { QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier };
        QApplication::sendEvent(historyLine, &up);
        QCoreApplication::processEvents();
        check(historyLine->text() == QStringLiteral("loaded"),
              QStringLiteral("search history is separate from ex history"));
        QKeyEvent escape { QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier };
        QApplication::sendEvent(historyLine, &escape);
        QCoreApplication::processEvents();
    }

    {
        QSettings settings;
        check(settings.value(QStringLiteral("gusu/vim/exHistory")).toStringList().contains(QStringLiteral("2")),
              QStringLiteral("ex history is persisted in QSettings"));
        check(
            settings.value(QStringLiteral("gusu/vim/searchHistory")).toStringList().contains(QStringLiteral("loaded")),
            QStringLiteral("search history is persisted in QSettings"));
    }

    QTemporaryDir completionDirectory;
    check(completionDirectory.isValid(), QStringLiteral("the completion fixture directory exists"));
    const QString completionPath = completionDirectory.path();
    {
        QFile alpha { completionPath + QStringLiteral("/alpha.txt") };
        QFile alpine { completionPath + QStringLiteral("/alpine.txt") };
        QDir().mkpath(completionPath + QStringLiteral("/subdir"));
        alpha.open(QIODevice::WriteOnly);
        alpine.open(QIODevice::WriteOnly);
    }
    sendKey(editor, Qt::Key_Colon, Qt::NoModifier, QStringLiteral(":"));
    auto* completionLine = editor.findChild<QLineEdit*>(QStringLiteral("vimCommandLineEdit"));
    check(completionLine != nullptr, QStringLiteral("the command line is available for completion"));
    if (completionLine)
    {
        completionLine->setText(QStringLiteral("e %1/al").arg(completionPath));
        QKeyEvent tab { QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier, QStringLiteral("\t") };
        QApplication::sendEvent(completionLine, &tab);
        QCoreApplication::processEvents();
        check(completionLine->text() == QStringLiteral("e %1/alp").arg(completionPath),
              QStringLiteral("Tab completes the common prefix: %1").arg(completionLine->text()));
        completionLine->setText(QStringLiteral("e %1/su").arg(completionPath));
        QApplication::sendEvent(completionLine, &tab);
        QCoreApplication::processEvents();
        check(completionLine->text() == QStringLiteral("e %1/subdir/").arg(completionPath),
              QStringLiteral("Tab appends a slash for a directory: %1").arg(completionLine->text()));
        QKeyEvent escape { QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier };
        QApplication::sendEvent(completionLine, &escape);
        QCoreApplication::processEvents();
    }

    QTemporaryDir commandDirectory;
    check(commandDirectory.isValid(), QStringLiteral("the command-line fixture directory exists"));
    const QString commandPath = commandDirectory.path() + QStringLiteral("/vim-commands.cpp");
    {
        QFile file { commandPath };
        check(file.open(QIODevice::WriteOnly | QIODevice::Truncate),
              QStringLiteral("the command-line fixture is written"));
        file.write("disk\n");
    }
    editor.openPath(commandPath);
    check(label && label->text() == QStringLiteral("NORMAL"), QStringLiteral("opening a file resets to NORMAL"));
    setText(editor, QStringLiteral("changed\n"));
    submitEx(editor, QStringLiteral("w"));
    {
        QFile file { commandPath };
        check(file.open(QIODevice::ReadOnly), QStringLiteral("the saved file is readable"));
        check(file.readAll() == QByteArray { "changed\n" }, QStringLiteral(":w saves the buffer"));
    }
    setText(editor, QStringLiteral("dirty\n"));
    submitEx(editor, QStringLiteral("e"));
    auto* message = editor.findChild<QLabel*>(QStringLiteral("vimMessageLabel"));
    check(message && message->text().contains(QStringLiteral("E37")),
          QStringLiteral(":e refuses to discard a modified buffer"));
    check(editor.text() == QStringLiteral("dirty\n"), QStringLiteral("the dirty buffer survives the refused :e"));
    submitEx(editor, QStringLiteral("e!"));
    check(editor.text() == QStringLiteral("changed\n"), QStringLiteral(":e! reloads from disk"));

    // --- Live setting switch ----------------------------------------------------------------
    setVimSetting(false);
    check(label && label->isHidden(), QStringLiteral("turning the setting off hides the mode label"));
    setText(editor, QStringLiteral("abc"));
    editor.revealPosition(0);
    sendChar(editor, 'i');
    check(editor.text() == QStringLiteral("iabc"),
          QStringLiteral("after turning the setting off, typing works normally again"));

    // --- Read-only snapshots: motions work, insert entries do not ---------------------------
    setVimSetting(true);
    SuTextEditor snapshot;
    snapshot.show();
    snapshot.focusEditor();
    check(snapshot.openSnapshot(QStringLiteral("/tmp/gusu-vim-snapshot.cpp"), QStringLiteral("abc"),
                                QStringLiteral("read only")),
          QStringLiteral("the read-only snapshot opens"));
    auto* snapshotLabel = vimLabel(snapshot);
    check(snapshotLabel && snapshotLabel->text() == QStringLiteral("NORMAL"),
          QStringLiteral("a snapshot editor also starts in NORMAL"));
    snapshot.revealPosition(0);
    sendChar(snapshot, 'l');
    check(cursorOf(snapshot).position() == 1, QStringLiteral("motions work on a read-only document"));
    sendChar(snapshot, 'i');
    sendChar(snapshot, 'x');
    check(snapshot.text() == QStringLiteral("abc"), QStringLiteral("insert entries do not edit a read-only snapshot"));
    check(snapshotLabel && snapshotLabel->text() == QStringLiteral("NORMAL"),
          QStringLiteral("a refused insert entry stays in NORMAL"));

    SuEditorSettings::save(SuEditorSettings::defaults());
    return failures == 0 ? 0 : 1;
}
