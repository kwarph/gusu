// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Occurrence highlighting: every whole-word occurrence of the identifier under the caret (or
// of a selected identifier) is decorated in the current editor, case-sensitively and without
// matching inside a longer identifier.

#include "SuLanguageTypes.h"
#include "SuColorScheme.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QPlainTextEdit>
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

void settle()
{
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
}

void setCursor(SuTextViewer* viewer, QTextDocument* document, int position)
{
    QTextCursor cursor { document };
    cursor.setPosition(position);
    viewer->setTextCursor(cursor);
    settle();
}

QList<QTextEdit::ExtraSelection> occurrenceSelections(QPlainTextEdit* plain)
{
    QList<QTextEdit::ExtraSelection> selections;
    for (const QTextEdit::ExtraSelection& selection : plain->extraSelections())
    {
        if (selection.cursor.hasSelection())
        {
            selections.append(selection);
        }
    }
    return selections;
}

int occurrenceCount(QPlainTextEdit* plain)
{
    return occurrenceSelections(plain).size();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-occurrences-test"));

    SuTextEditor editor;
    auto* viewer = editor.findChild<SuTextViewer*>();
    auto* plain = viewer ? viewer->findChild<QPlainTextEdit*>() : nullptr;
    check(viewer != nullptr && plain != nullptr, QStringLiteral("the editor has a text viewer"));
    if (!viewer || !plain)
    {
        return 1;
    }

    const QString text = QStringLiteral("int mDocument = 0;\n"
                                        "void f() { mDocument++; int x = mDocument; }\n"
                                        "int mDocumentation = 1;\n"
                                        "int Mdocument = 2;\n");
    QTextCursor cursor { editor.document() };
    cursor.select(QTextCursor::Document);
    cursor.insertText(text);

    const int first = text.indexOf(QStringLiteral("mDocument"));
    check(first >= 0, QStringLiteral("the fixture contains the symbol"));

    // The caret inside the identifier.
    setCursor(viewer, editor.document(), first + 3);
    check(occurrenceCount(plain) == 3,
          QStringLiteral("all whole-word occurrences of the word under the caret are decorated: %1")
              .arg(occurrenceCount(plain)));

    // Instant occurrences use the neutral Mid colour, not the Search Results match colour, and
    // cover exactly the symbol text.
    QColor expectedBackground = SuColorScheme::color(SuColorRole::Occurrence);
    expectedBackground.setAlpha(110);
    check(expectedBackground != plain->palette().color(QPalette::Highlight),
          QStringLiteral("instant occurrences use a different colour than Search Results matches"));
    for (const QTextEdit::ExtraSelection& selection : occurrenceSelections(plain))
    {
        check(selection.cursor.selectedText() == QStringLiteral("mDocument"),
              QStringLiteral("an occurrence selection covers the whole symbol"));
        check(selection.format.background().color() == expectedBackground,
              QStringLiteral("an occurrence uses the neutral occurrence colour"));
    }

    // A selected identifier behaves the same.
    QTextCursor selected { editor.document() };
    selected.setPosition(first);
    selected.setPosition(first + 9, QTextCursor::KeepAnchor);
    viewer->setTextCursor(selected);
    settle();
    check(occurrenceCount(plain) == 3,
          QStringLiteral("selecting an identifier decorates its occurrences: %1").arg(occurrenceCount(plain)));

    // A caret outside a word clears the decorations.
    setCursor(viewer, editor.document(), text.indexOf(QLatin1Char('\n')));
    check(occurrenceCount(plain) == 0,
          QStringLiteral("a caret outside a word clears the occurrences: %1").arg(occurrenceCount(plain)));

    // A partial selection is not a whole identifier and must not match inside one.
    QTextCursor partial { editor.document() };
    partial.setPosition(first + 1);
    partial.setPosition(first + 9, QTextCursor::KeepAnchor);
    viewer->setTextCursor(partial);
    settle();
    check(occurrenceCount(plain) == 0,
          QStringLiteral("a partial word selection matches no whole word: %1").arg(occurrenceCount(plain)));

    // A caret just after a word still belongs to it.
    setCursor(viewer, editor.document(), first + 9);
    check(occurrenceCount(plain) == 3,
          QStringLiteral("the caret at the end of a word uses that word: %1").arg(occurrenceCount(plain)));

    // An edit changes the offsets and the number of occurrences.
    QTextCursor append { editor.document() };
    append.movePosition(QTextCursor::End);
    append.insertText(QStringLiteral("int mDocument = 3;\n"));
    setCursor(viewer, editor.document(), first + 3);
    check(occurrenceCount(plain) == 4,
          QStringLiteral("editing the document refreshes the occurrences: %1").arg(occurrenceCount(plain)));

    // The model is case-sensitive and excludes a longer identifier.
    check(text.contains(QStringLiteral("mDocumentation")) && text.contains(QStringLiteral("Mdocument")),
          QStringLiteral("the fixture has a longer and a differently-cased word"));

    // Semantic mode: the editor draws exactly the language-service ranges, including the
    // read/write distinction, and never falls back to a text scan.
    {
        SuTextEditor semanticEditor;
        auto* semanticViewer = semanticEditor.findChild<SuTextViewer*>();
        auto* semanticPlain = semanticViewer ? semanticViewer->findChild<QPlainTextEdit*>() : nullptr;
        check(semanticViewer && semanticPlain, QStringLiteral("the semantic editor has a text viewer"));
        if (semanticViewer && semanticPlain)
        {
            const QString semanticText = QStringLiteral("mDocument mDocument mDocument");
            QTextCursor setTextCursor { semanticEditor.document() };
            setTextCursor.select(QTextCursor::Document);
            setTextCursor.insertText(semanticText);

            semanticEditor.setOccurrenceMode(SuTextEditor::SuOccurrenceMode::Semantic);
            QList<SuDocumentHighlight> highlights;
            highlights.append(SuDocumentHighlight { { { 0, 0 }, { 0, 9 } }, SuDocumentHighlightKind::Read });
            highlights.append(SuDocumentHighlight { { { 0, 10 }, { 0, 19 } }, SuDocumentHighlightKind::Read });
            highlights.append(SuDocumentHighlight { { { 0, 20 }, { 0, 29 } }, SuDocumentHighlightKind::Write });
            semanticEditor.setSemanticOccurrences(highlights);
            settle();
            check(occurrenceCount(semanticPlain) == 3,
                  QStringLiteral("semantic mode draws every language-service range: %1")
                      .arg(occurrenceCount(semanticPlain)));

            const QList<QTextEdit::ExtraSelection> semanticSelections = occurrenceSelections(semanticPlain);
            check(semanticSelections.size() == 3 &&
                      semanticSelections.at(0).format.background().color().alpha() == 110 &&
                      semanticSelections.at(2).format.background().color().alpha() == 170,
                  QStringLiteral("semantic read and write occurrences use different strengths"));

            // Moving the caret must not add a lexical pass in semantic mode.
            setCursor(semanticViewer, semanticEditor.document(), 3);
            check(occurrenceCount(semanticPlain) == 3,
                  QStringLiteral("semantic mode does not add lexical occurrences: %1")
                      .arg(occurrenceCount(semanticPlain)));

            // Switching back restores the language-agnostic lexical path.
            semanticEditor.setOccurrenceMode(SuTextEditor::SuOccurrenceMode::Lexical);
            settle();
            check(occurrenceCount(semanticPlain) == 3,
                  QStringLiteral("lexical mode scans the text again: %1").arg(occurrenceCount(semanticPlain)));
        }
    }

    // A large document skips the lexical whole-document scan; semantic occurrences remain the
    // language service's job.
    {
        SuTextEditor largeEditor;
        auto* largeViewer = largeEditor.findChild<SuTextViewer*>();
        auto* largePlain = largeViewer ? largeViewer->findChild<QPlainTextEdit*>() : nullptr;
        check(largeViewer && largePlain, QStringLiteral("the large editor has a text viewer"));
        if (largeViewer && largePlain)
        {
            QString largeText = QStringLiteral("int padding = 0;\n").repeated(40000);
            largeText += QStringLiteral("int uniqueIdentifier = 0;\n");
            QTextCursor setTextCursor { largeEditor.document() };
            setTextCursor.select(QTextCursor::Document);
            setTextCursor.insertText(largeText);
            setCursor(largeViewer, largeEditor.document(),
                      largeText.lastIndexOf(QStringLiteral("uniqueIdentifier")) + 3);
            check(occurrenceCount(largePlain) == 0,
                  QStringLiteral("a large document skips the lexical occurrence scan"));
        }
    }

    return failures == 0 ? 0 : 1;
}
